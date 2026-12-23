#pragma once

#include <utility/MultistreamConfig.hpp>

#include <obs-frontend-api.h>
#include <obs.hpp>
#include <util/config-file.h>
#include <util/platform.h>
#include <util/util.hpp>

#include <QMetaObject>
#include <QObject>

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct MultistreamDestinationStatus {
	MultistreamDestinationConfig config;
	bool outputCreated = false;
	bool startRequested = false;
	bool active = false;
	bool reconnecting = false;
	bool startedByMain = false;
	std::string lastError;
	std::string outputName;
	uint64_t totalBytes = 0;
	int totalFrames = 0;
	int droppedFrames = 0;
};

class MultistreamOutputManager {
	struct Runtime {
		std::string id;
		OBSOutputAutoRelease output;
		OBSServiceAutoRelease service;
		OBSEncoder videoEncoder;
		OBSEncoder audioEncoder;
		OBSSignal startSignal;
		OBSSignal stopSignal;
		bool startRequested = false;
		bool startedByMain = false;
		std::string lastError;
	};

	QObject *mainWindow = nullptr;
	config_t *profileConfig = nullptr;
	std::function<void()> activateOutputs;
	std::function<void()> deactivateOutputs;
	std::shared_ptr<bool> alive = std::make_shared<bool>(true);
	std::vector<MultistreamDestinationConfig> destinations;
	std::unordered_map<std::string, std::unique_ptr<Runtime>> runtimes;

	static enum obs_scale_type ScaleType(MultistreamScaleFilter filter)
	{
		switch (filter) {
		case MultistreamScaleFilter::Bilinear:
			return OBS_SCALE_BILINEAR;
		case MultistreamScaleFilter::Lanczos:
			return OBS_SCALE_LANCZOS;
		case MultistreamScaleFilter::Area:
			return OBS_SCALE_AREA;
		case MultistreamScaleFilter::Bicubic:
			break;
		}
		return OBS_SCALE_BICUBIC;
	}

	static std::string JoinValidationErrors(const std::vector<std::string> &errors)
	{
		std::string joined;
		for (const std::string &error : errors) {
			if (!joined.empty()) {
				joined += "; ";
			}
			joined += error;
		}
		return joined;
	}

	void NotifyOutputActivity()
	{
		if (AnyActive()) {
			if (activateOutputs) {
				activateOutputs();
			}
		} else if (deactivateOutputs) {
			deactivateOutputs();
		}
	}

	MultistreamDestinationConfig *FindDestination(const std::string &id)
	{
		for (MultistreamDestinationConfig &cfg : destinations) {
			if (cfg.id == id) {
				return &cfg;
			}
		}
		return nullptr;
	}

	const MultistreamDestinationConfig *FindDestination(const std::string &id) const
	{
		for (const MultistreamDestinationConfig &cfg : destinations) {
			if (cfg.id == id) {
				return &cfg;
			}
		}
		return nullptr;
	}

	Runtime *FindRuntime(const std::string &id) const
	{
		const auto it = runtimes.find(id);
		return it != runtimes.end() ? it->second.get() : nullptr;
	}

	Runtime *FindRuntimeByOutput(obs_output_t *output) const
	{
		if (!output) {
			return nullptr;
		}
		for (const auto &[id, runtime] : runtimes) {
			if (runtime->output == output) {
				return runtime.get();
			}
		}
		return nullptr;
	}

	Runtime *EnsureRuntime(const std::string &id)
	{
		if (Runtime *existing = FindRuntime(id)) {
			return existing;
		}

		auto runtime = std::make_unique<Runtime>();
		runtime->id = id;
		const std::string outputName = MultistreamOutputObjectName(id);
		runtime->output = obs_output_create("rtmp_output", outputName.c_str(), nullptr, nullptr);
		if (!runtime->output) {
			return nullptr;
		}

		signal_handler_t *signalHandler = obs_output_get_signal_handler(runtime->output);
		runtime->startSignal.Connect(signalHandler, "start", MultistreamOutputStarted, this);
		runtime->stopSignal.Connect(signalHandler, "stop", MultistreamOutputStopped, this);

		Runtime *result = runtime.get();
		runtimes.emplace(id, std::move(runtime));
		return result;
	}

	static bool CreateIndependentVideoEncoder(Runtime *runtime, const MultistreamDestinationConfig &cfg,
						  std::string *error)
	{
		OBSDataAutoRelease settings = obs_data_create();
		obs_data_set_int(settings, "bitrate", static_cast<long long>(cfg.bitrateKbps));
		obs_data_set_string(settings, "rate_control", "CBR");
		obs_data_set_int(settings, "keyint_sec", 2);

		OBSOutputAutoRelease mainStream = obs_frontend_get_streaming_output();
		OBSEncoderAutoRelease reference = mainStream ? obs_output_get_video_encoder(mainStream) : nullptr;
		if (reference && obs_encoder_get_id(reference) && cfg.encoderId == obs_encoder_get_id(reference)) {
			OBSDataAutoRelease referenceSettings = obs_encoder_get_settings(reference);
			if (referenceSettings) {
				obs_data_apply(settings, referenceSettings);
				obs_data_set_int(settings, "bitrate", static_cast<long long>(cfg.bitrateKbps));
			}
		}

		OBSEncoderAutoRelease created = obs_video_encoder_create(
			cfg.encoderId.c_str(), MultistreamVideoEncoderName(cfg.id).c_str(), settings, nullptr);
		if (!created) {
			if (error) {
				*error = "video encoder '" + cfg.encoderId + "' is unavailable";
			}
			return false;
		}

		obs_encoder_set_video(created, obs_get_video());
		if (MultistreamUsesScaledEncoder(cfg)) {
			obs_encoder_set_gpu_scale_type(created, ScaleType(cfg.scaleFilter));
			obs_encoder_set_scaled_size(created, cfg.width, cfg.height);
		}
		if (cfg.fpsDenominator > 1 && !obs_encoder_set_frame_rate_divisor(created, cfg.fpsDenominator)) {
			if (error) {
				*error = "video encoder '" + cfg.encoderId +
					 "' does not accept the configured frame rate divisor";
			}
			return false;
		}

		runtime->videoEncoder = created.Get();
		return true;
	}

	static bool CreateIndependentAudioEncoder(Runtime *runtime, const MultistreamDestinationConfig &cfg,
						  std::string *error)
	{
		OBSDataAutoRelease settings = obs_data_create();
		obs_data_set_int(settings, "bitrate", static_cast<long long>(cfg.audioBitrateKbps));
		const size_t mixerIndex = static_cast<size_t>(cfg.audioTrack - 1);
		OBSEncoderAutoRelease created = obs_audio_encoder_create(
			"ffmpeg_aac", MultistreamAudioEncoderName(cfg.id).c_str(), settings, mixerIndex, nullptr);
		if (!created) {
			if (error) {
				*error = "could not create the AAC audio encoder";
			}
			return false;
		}
		obs_encoder_set_audio(created, obs_get_audio());
		runtime->audioEncoder = created.Get();
		return true;
	}

	bool ResolveSharedEncoders(Runtime *runtime, const MultistreamDestinationConfig &cfg, std::string *error) const
	{
		OBSOutputAutoRelease mainStream = obs_frontend_get_streaming_output();
		if (!mainStream || !obs_output_active(mainStream)) {
			if (error) {
				*error = "shared encoder mode requires the main OBS stream to be active";
			}
			return false;
		}

		OBSEncoderAutoRelease video = obs_output_get_video_encoder(mainStream);
		if (!video) {
			if (error) {
				*error = "the active main stream has no video encoder to share";
			}
			return false;
		}

		const size_t mixerIndex = static_cast<size_t>(cfg.audioTrack - 1);
		OBSEncoder matchingAudio;
		for (size_t index = 0; index < MultistreamMaxAudioTracks; index++) {
			OBSEncoderAutoRelease audio = obs_output_get_audio_encoder(mainStream, index);
			if (audio && obs_encoder_get_mixer_index(audio) == mixerIndex) {
				matchingAudio = audio.Get();
				break;
			}
		}
		if (!matchingAudio) {
			if (error) {
				*error =
					"the active main stream has no shared audio encoder on the selected mixer track";
			}
			return false;
		}

		runtime->videoEncoder = video.Get();
		runtime->audioEncoder = matchingAudio;
		return true;
	}

	OBSServiceAutoRelease CreateService(const MultistreamDestinationConfig &cfg, std::string *error) const
	{
		OBSDataAutoRelease serviceSettings = obs_data_create();
		obs_data_set_string(serviceSettings, "server", cfg.serverUrl.c_str());
		obs_data_set_string(serviceSettings, "key", cfg.streamKey.c_str());
		OBSServiceAutoRelease service = obs_service_create(
			"rtmp_custom", MultistreamServiceObjectName(cfg.id).c_str(), serviceSettings, nullptr);
		if (!service && error) {
			*error = "could not create the custom RTMP service";
		}
		return service;
	}

	bool ConfigureEncoders(Runtime *runtime, const MultistreamDestinationConfig &cfg, std::string *error)
	{
		runtime->videoEncoder = nullptr;
		runtime->audioEncoder = nullptr;
		const bool encodersReady = cfg.encoderMode == MultistreamEncoderMode::SharedMainStream
						   ? ResolveSharedEncoders(runtime, cfg, error)
						   : CreateIndependentVideoEncoder(runtime, cfg, error) &&
							     CreateIndependentAudioEncoder(runtime, cfg, error);
		if (encodersReady && runtime->videoEncoder && runtime->audioEncoder) {
			return true;
		}
		if (error && error->empty()) {
			*error = "could not configure the output encoders";
		}
		return false;
	}

	void ApplyProfileOutputSettings(Runtime *runtime) const
	{
		OBSDataAutoRelease outputSettings = obs_data_create();
		if (profileConfig) {
			const char *bindIP = config_get_string(profileConfig, "Output", "BindIP");
			const char *ipFamily = config_get_string(profileConfig, "Output", "IPFamily");
			obs_data_set_string(outputSettings, "bind_ip", bindIP ? bindIP : "");
			obs_data_set_string(outputSettings, "ip_family", ipFamily ? ipFamily : "");
			obs_data_set_bool(outputSettings, "dyn_bitrate",
					  config_get_bool(profileConfig, "Output", "DynamicBitrate"));
		}
		obs_output_update(runtime->output, outputSettings);
	}

	void ApplyDelaySettings(Runtime *runtime, const MultistreamDestinationConfig &cfg) const
	{
		const bool obsDelayEnabled = profileConfig && config_get_bool(profileConfig, "Output", "DelayEnable");
		const uint32_t obsDelaySec =
			profileConfig ? static_cast<uint32_t>(config_get_uint(profileConfig, "Output", "DelaySec")) : 0;
		const bool preserveDelay = profileConfig && config_get_bool(profileConfig, "Output", "DelayPreserve");
		obs_output_set_delay(runtime->output, ResolveMultistreamDelaySeconds(cfg, obsDelayEnabled, obsDelaySec),
				     preserveDelay ? OBS_OUTPUT_DELAY_PRESERVE : 0u);
	}

	void ApplyReconnectSettings(Runtime *runtime, const MultistreamDestinationConfig &cfg) const
	{
		const bool obsReconnect = profileConfig && config_get_bool(profileConfig, "Output", "Reconnect");
		const uint32_t obsMaxRetries =
			profileConfig ? static_cast<uint32_t>(config_get_uint(profileConfig, "Output", "MaxRetries"))
				      : 0;
		const uint32_t obsRetryDelay =
			profileConfig ? static_cast<uint32_t>(config_get_uint(profileConfig, "Output", "RetryDelay"))
				      : 2;
		const MultistreamReconnectSettings reconnect =
			ResolveMultistreamReconnect(cfg, obsReconnect, obsMaxRetries, obsRetryDelay);
		obs_output_set_reconnect_settings(runtime->output, static_cast<int>(reconnect.maxRetries),
						  static_cast<int>(reconnect.retryDelaySec));
	}

	bool ConfigureOutput(Runtime *runtime, const MultistreamDestinationConfig &cfg, std::string *error)
	{
		if (!runtime || !runtime->output) {
			if (error) {
				*error = "could not create the RTMP output object";
			}
			return false;
		}
		if (obs_output_active(runtime->output)) {
			if (error) {
				*error = "destination is already active";
			}
			return false;
		}

		OBSServiceAutoRelease service = CreateService(cfg, error);
		if (!service || !ConfigureEncoders(runtime, cfg, error)) {
			return false;
		}

		obs_output_set_service(runtime->output, service);
		runtime->service = std::move(service);
		obs_output_set_video_encoder(runtime->output, runtime->videoEncoder);
		obs_output_set_audio_encoder(runtime->output, runtime->audioEncoder, 0);
		ApplyProfileOutputSettings(runtime);
		ApplyDelaySettings(runtime, cfg);
		ApplyReconnectSettings(runtime, cfg);
		return true;
	}

	static void MultistreamOutputStarted(void *data, calldata_t *params)
	{
		auto *manager = static_cast<MultistreamOutputManager *>(data);
		obs_output_t *output = static_cast<obs_output_t *>(calldata_ptr(params, "output"));
		if (!manager || !manager->mainWindow || !output) {
			return;
		}

		OBSWeakOutput weak = OBSGetWeakRef(output);
		QObject *target = manager->mainWindow;
		std::shared_ptr<bool> alive = manager->alive;
		QMetaObject::invokeMethod(
			target,
			[manager, weak, alive]() {
				if (!*alive) {
					return;
				}
				OBSOutput strong = OBSGetStrongRef(weak);
				if (strong) {
					manager->HandleOutputStarted(strong);
				}
			},
			Qt::QueuedConnection);
	}

	static void MultistreamOutputStopped(void *data, calldata_t *params)
	{
		auto *manager = static_cast<MultistreamOutputManager *>(data);
		obs_output_t *output = static_cast<obs_output_t *>(calldata_ptr(params, "output"));
		const int code = static_cast<int>(calldata_int(params, "code"));
		const char *lastError = calldata_string(params, "last_error");
		if (!manager || !manager->mainWindow || !output) {
			return;
		}

		OBSWeakOutput weak = OBSGetWeakRef(output);
		QObject *target = manager->mainWindow;
		std::shared_ptr<bool> alive = manager->alive;
		const std::string errorText = lastError ? lastError : "";
		QMetaObject::invokeMethod(
			target,
			[manager, weak, alive, code, errorText]() {
				if (!*alive) {
					return;
				}
				OBSOutput strong = OBSGetStrongRef(weak);
				if (strong) {
					manager->HandleOutputStopped(strong, code, errorText);
				}
			},
			Qt::QueuedConnection);
	}

public:
	explicit MultistreamOutputManager(QObject *mainWindow_) : mainWindow(mainWindow_) {}

	void SetActivityCallbacks(std::function<void()> activate, std::function<void()> deactivate)
	{
		activateOutputs = std::move(activate);
		deactivateOutputs = std::move(deactivate);
	}

	~MultistreamOutputManager()
	{
		*alive = false;
		activateOutputs = nullptr;
		deactivateOutputs = nullptr;
		Shutdown(true);
	}

	void Load(config_t *config)
	{
		Shutdown(true);
		profileConfig = config;
		destinations.clear();
		const char *text = config ? config_get_string(config, "Multistream", "DestinationsJson") : nullptr;
		std::string error;
		if (!DeserializeMultistreamDestinations(text ? text : "", destinations, &error)) {
			blog(LOG_WARNING, "Multistream destinations could not be loaded: %s", error.c_str());
			destinations.clear();
		}
	}

	void Save() const
	{
		if (!profileConfig) {
			return;
		}
		const std::string serialized = SerializeMultistreamDestinations(destinations);
		config_set_string(profileConfig, "Multistream", "DestinationsJson", serialized.c_str());
		config_save_safe(profileConfig, "tmp", nullptr);
	}

	const std::vector<MultistreamDestinationConfig> &Destinations() const noexcept { return destinations; }

	bool AddDestination(MultistreamDestinationConfig cfg, std::string *error)
	{
		if (cfg.id.empty()) {
			BPtr<char> uuid = os_generate_uuid();
			cfg.id = uuid.Get() ? uuid.Get() : "";
		}
		if (FindDestination(cfg.id)) {
			if (error) {
				*error = "destination id already exists";
			}
			return false;
		}
		const std::vector<std::string> errors = ValidateMultistreamDestination(cfg);
		if (!errors.empty()) {
			if (error) {
				*error = JoinValidationErrors(errors);
			}
			return false;
		}
		destinations.push_back(std::move(cfg));
		Save();
		return true;
	}

	bool UpdateDestination(const MultistreamDestinationConfig &cfg, std::string *error)
	{
		MultistreamDestinationConfig *existing = FindDestination(cfg.id);
		if (!existing) {
			if (error) {
				*error = "destination no longer exists";
			}
			return false;
		}
		Runtime *runtime = FindRuntime(cfg.id);
		if (runtime && (runtime->startRequested || (runtime->output && obs_output_active(runtime->output)))) {
			if (error) {
				*error = "stop the destination before editing it";
			}
			return false;
		}
		const std::vector<std::string> errors = ValidateMultistreamDestination(cfg);
		if (!errors.empty()) {
			if (error) {
				*error = JoinValidationErrors(errors);
			}
			return false;
		}
		*existing = cfg;
		Save();
		return true;
	}

	bool RemoveDestination(const std::string &id, std::string *error)
	{
		Runtime *runtime = FindRuntime(id);
		if (runtime && (runtime->startRequested || (runtime->output && obs_output_active(runtime->output)))) {
			if (error) {
				*error = "stop the destination before removing it";
			}
			return false;
		}
		runtimes.erase(id);
		destinations.erase(
			std::remove_if(destinations.begin(), destinations.end(),
				       [&](const MultistreamDestinationConfig &cfg) { return cfg.id == id; }),
			destinations.end());
		Save();
		return true;
	}

	bool ValidateStartableDestination(const MultistreamDestinationConfig *cfg, std::string *error) const
	{
		if (!cfg) {
			if (error) {
				*error = "destination no longer exists";
			}
			return false;
		}
		if (!cfg->enabled) {
			if (error) {
				*error = "destination is disabled";
			}
			return false;
		}
		const std::vector<std::string> errors = ValidateMultistreamDestination(*cfg);
		if (!errors.empty()) {
			if (error) {
				*error = JoinValidationErrors(errors);
			}
			return false;
		}
		return true;
	}

	Runtime *PrepareRuntimeForStart(const std::string &id, std::string *error)
	{
		Runtime *runtime = EnsureRuntime(id);
		if (!runtime) {
			if (error) {
				*error = "could not create the RTMP output object";
			}
			return nullptr;
		}
		if (runtime->startRequested || obs_output_active(runtime->output)) {
			if (error) {
				*error = "destination is already active or starting";
			}
			return nullptr;
		}
		return runtime;
	}

	bool FinishFailedOutputStart(Runtime *runtime, const MultistreamDestinationConfig &cfg, std::string *error)
	{
		runtime->startRequested = false;
		runtime->startedByMain = false;
		const char *obsError = obs_output_get_last_error(runtime->output);
		const std::string reason = obsError && *obsError ? obsError : "RTMP output failed to start";
		runtime->lastError = reason;
		if (error) {
			*error = reason;
		}
		blog(LOG_WARNING, "Multistream destination '%s' failed to start: %s", cfg.name.c_str(), reason.c_str());
		return false;
	}

	bool StartDestination(const std::string &id, std::string *error, bool linkedToMain = false)
	{
		const MultistreamDestinationConfig *cfg = FindDestination(id);
		if (!ValidateStartableDestination(cfg, error)) {
			return false;
		}
		Runtime *runtime = PrepareRuntimeForStart(id, error);
		if (!runtime) {
			return false;
		}

		const MultistreamDestinationConfig startConfig = *cfg;
		if (!ConfigureOutput(runtime, startConfig, error)) {
			runtime->lastError = error ? *error : "configuration failed";
			return false;
		}

		runtime->lastError.clear();
		runtime->startRequested = true;
		runtime->startedByMain = linkedToMain;
		if (!obs_output_start(runtime->output)) {
			return FinishFailedOutputStart(runtime, startConfig, error);
		}

		blog(LOG_INFO, "Multistream destination '%s' starting -> %s", startConfig.name.c_str(),
		     startConfig.serverUrl.c_str());
		NotifyOutputActivity();
		return true;
	}

	void StopDestination(const std::string &id, bool force = false)
	{
		Runtime *runtime = FindRuntime(id);
		if (!runtime || !runtime->output) {
			return;
		}
		if (force || !obs_output_active(runtime->output)) {
			obs_output_force_stop(runtime->output);
			runtime->startRequested = false;
			runtime->startedByMain = false;
		} else {
			obs_output_stop(runtime->output);
		}
		NotifyOutputActivity();
	}

	size_t StartEnabledDestinations(std::vector<std::string> *errors = nullptr, bool linkedToMain = false)
	{
		std::vector<std::string> ids;
		for (const MultistreamDestinationConfig &cfg : destinations) {
			if (cfg.enabled && (!linkedToMain || cfg.startWithMainStream)) {
				ids.push_back(cfg.id);
			}
		}

		size_t started = 0;
		for (const std::string &id : ids) {
			std::string error;
			if (StartDestination(id, &error, linkedToMain)) {
				started++;
			} else if (errors) {
				const MultistreamDestinationConfig *cfg = FindDestination(id);
				errors->push_back((cfg ? cfg->name : id) + ": " + error);
			}
		}
		return started;
	}

	void StopAll(bool force = false)
	{
		std::vector<std::string> ids;
		ids.reserve(runtimes.size());
		for (const auto &[id, runtime] : runtimes) {
			(void)runtime;
			ids.push_back(id);
		}
		for (const std::string &id : ids) {
			StopDestination(id, force);
		}
	}

	void OnMainStreamingStarted()
	{
		std::vector<std::string> errors;
		StartEnabledDestinations(&errors, true);
		for (const std::string &error : errors) {
			blog(LOG_WARNING, "Multistream linked start failed: %s", error.c_str());
		}
	}

	void OnMainStreamingStopped()
	{
		std::vector<std::string> ids;
		for (const auto &[id, runtime] : runtimes) {
			const MultistreamDestinationConfig *cfg = FindDestination(id);
			if (runtime->startedByMain || (cfg && cfg->startWithMainStream)) {
				ids.push_back(id);
			}
		}
		for (const std::string &id : ids) {
			StopDestination(id, false);
		}
	}

	void Shutdown(bool force)
	{
		for (auto &[id, runtime] : runtimes) {
			(void)id;
			if (runtime->output) {
				if (force || !obs_output_active(runtime->output)) {
					obs_output_force_stop(runtime->output);
				} else {
					obs_output_stop(runtime->output);
				}
			}
		}
		runtimes.clear();
		NotifyOutputActivity();
	}

	bool AnyActive() const
	{
		for (const auto &[id, runtime] : runtimes) {
			(void)id;
			if ((runtime->output && obs_output_active(runtime->output)) || runtime->startRequested) {
				return true;
			}
		}
		return false;
	}

	std::vector<MultistreamDestinationStatus> StatusSnapshot() const
	{
		std::vector<MultistreamDestinationStatus> result;
		result.reserve(destinations.size());
		for (const MultistreamDestinationConfig &cfg : destinations) {
			MultistreamDestinationStatus status;
			status.config = cfg;
			status.outputName = MultistreamOutputObjectName(cfg.id);
			if (Runtime *runtime = FindRuntime(cfg.id)) {
				status.outputCreated = runtime->output != nullptr;
				status.startRequested = runtime->startRequested;
				if (runtime->output) {
					status.active = obs_output_active(runtime->output);
					status.reconnecting = obs_output_reconnecting(runtime->output);
					status.totalBytes = obs_output_get_total_bytes(runtime->output);
					status.totalFrames = obs_output_get_total_frames(runtime->output);
					status.droppedFrames = obs_output_get_frames_dropped(runtime->output);
				}
				status.startedByMain = runtime->startedByMain;
				status.lastError = runtime->lastError;
			}
			result.push_back(std::move(status));
		}
		return result;
	}

	void HandleOutputStarted(obs_output_t *output)
	{
		Runtime *runtime = FindRuntimeByOutput(output);
		if (!runtime) {
			return;
		}
		runtime->startRequested = false;
		runtime->lastError.clear();
	}

	void HandleOutputStopped(obs_output_t *output, int code, const std::string &lastError)
	{
		Runtime *runtime = FindRuntimeByOutput(output);
		if (!runtime) {
			return;
		}
		runtime->startRequested = false;
		runtime->startedByMain = false;
		if (code != OBS_OUTPUT_SUCCESS) {
			runtime->lastError = lastError.empty() ? "stream stopped with code " + std::to_string(code)
							       : lastError;
			blog(LOG_WARNING, "Multistream destination '%s' stopped with code %d: %s", runtime->id.c_str(),
			     code, runtime->lastError.c_str());
		} else {
			runtime->lastError.clear();
		}
		NotifyOutputActivity();
	}
};
