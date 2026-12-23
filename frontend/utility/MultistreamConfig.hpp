#pragma once

#include <json11.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

inline constexpr uint32_t MultistreamMaxAudioTracks = 6;
inline constexpr uint32_t MultistreamMaxDimension = 8192;
inline constexpr uint32_t MultistreamMaxFpsDenominator = 8;
inline constexpr uint32_t MultistreamMaxDelaySec = 3600;

enum class MultistreamEncoderMode {
	Independent,
	SharedMainStream,
};

enum class MultistreamScaleFilter {
	Bilinear,
	Bicubic,
	Lanczos,
	Area,
};

enum class MultistreamDelayMode {
	InheritObs,
	Disabled,
	Custom,
};

enum class MultistreamReconnectMode {
	InheritObs,
	Disabled,
	Custom,
};

struct MultistreamDestinationConfig {
	std::string id;
	std::string name;
	std::string serverUrl;
	std::string streamKey;
	bool enabled = true;
	bool startWithMainStream = false;
	MultistreamEncoderMode encoderMode = MultistreamEncoderMode::Independent;
	std::string encoderId = "obs_x264";
	uint32_t bitrateKbps = 6000;
	uint32_t audioBitrateKbps = 160;
	uint32_t audioTrack = 1;
	uint32_t width = 0;
	uint32_t height = 0;
	uint32_t fpsDenominator = 1;
	MultistreamScaleFilter scaleFilter = MultistreamScaleFilter::Bicubic;
	MultistreamDelayMode delayMode = MultistreamDelayMode::InheritObs;
	uint32_t delaySec = 0;
	MultistreamReconnectMode reconnectMode = MultistreamReconnectMode::InheritObs;
	uint32_t maxRetries = 10;
	uint32_t retryDelaySec = 2;
};

struct MultistreamReconnectSettings {
	uint32_t maxRetries = 0;
	uint32_t retryDelaySec = 2;
};

namespace multistream_config_detail {

inline bool IsSpacelessIdChar(char ch)
{
	const unsigned char c = static_cast<unsigned char>(ch);
	return std::isalnum(c) || ch == '-' || ch == '_';
}

inline bool StartsWithCaseInsensitive(const std::string &text, const char *prefix)
{
	const std::string expected(prefix);
	if (text.size() <= expected.size()) {
		return false;
	}
	for (size_t i = 0; i < expected.size(); i++) {
		if (std::tolower(static_cast<unsigned char>(text[i])) != expected[i]) {
			return false;
		}
	}
	return true;
}

inline bool HasWhitespace(const std::string &text)
{
	return std::any_of(text.begin(), text.end(),
			   [](char ch) { return std::isspace(static_cast<unsigned char>(ch)) != 0; });
}

inline bool IsValidRtmpUrl(const std::string &url)
{
	if (HasWhitespace(url)) {
		return false;
	}
	return StartsWithCaseInsensitive(url, "rtmp://") || StartsWithCaseInsensitive(url, "rtmps://");
}

inline const char *EncoderModeName(MultistreamEncoderMode mode)
{
	return mode == MultistreamEncoderMode::SharedMainStream ? "shared-main-stream" : "independent";
}

inline bool EncoderModeFromName(const std::string &name, MultistreamEncoderMode &mode)
{
	if (name == "independent") {
		mode = MultistreamEncoderMode::Independent;
		return true;
	}
	if (name == "shared-main-stream") {
		mode = MultistreamEncoderMode::SharedMainStream;
		return true;
	}
	return false;
}

inline const char *ScaleFilterName(MultistreamScaleFilter filter)
{
	switch (filter) {
	case MultistreamScaleFilter::Bilinear:
		return "bilinear";
	case MultistreamScaleFilter::Lanczos:
		return "lanczos";
	case MultistreamScaleFilter::Area:
		return "area";
	case MultistreamScaleFilter::Bicubic:
		break;
	}
	return "bicubic";
}

inline bool ScaleFilterFromName(const std::string &name, MultistreamScaleFilter &filter)
{
	if (name == "bilinear") {
		filter = MultistreamScaleFilter::Bilinear;
		return true;
	}
	if (name == "bicubic") {
		filter = MultistreamScaleFilter::Bicubic;
		return true;
	}
	if (name == "lanczos") {
		filter = MultistreamScaleFilter::Lanczos;
		return true;
	}
	if (name == "area") {
		filter = MultistreamScaleFilter::Area;
		return true;
	}
	return false;
}

inline const char *DelayModeName(MultistreamDelayMode mode)
{
	switch (mode) {
	case MultistreamDelayMode::Disabled:
		return "disabled";
	case MultistreamDelayMode::Custom:
		return "custom";
	case MultistreamDelayMode::InheritObs:
		break;
	}
	return "inherit";
}

inline bool DelayModeFromName(const std::string &name, MultistreamDelayMode &mode)
{
	if (name == "inherit") {
		mode = MultistreamDelayMode::InheritObs;
		return true;
	}
	if (name == "disabled") {
		mode = MultistreamDelayMode::Disabled;
		return true;
	}
	if (name == "custom") {
		mode = MultistreamDelayMode::Custom;
		return true;
	}
	return false;
}

inline const char *ReconnectModeName(MultistreamReconnectMode mode)
{
	switch (mode) {
	case MultistreamReconnectMode::Disabled:
		return "disabled";
	case MultistreamReconnectMode::Custom:
		return "custom";
	case MultistreamReconnectMode::InheritObs:
		break;
	}
	return "inherit";
}

inline bool ReconnectModeFromName(const std::string &name, MultistreamReconnectMode &mode)
{
	if (name == "inherit") {
		mode = MultistreamReconnectMode::InheritObs;
		return true;
	}
	if (name == "disabled") {
		mode = MultistreamReconnectMode::Disabled;
		return true;
	}
	if (name == "custom") {
		mode = MultistreamReconnectMode::Custom;
		return true;
	}
	return false;
}

inline uint32_t UIntField(const json11::Json::object &object, const char *name, uint32_t fallback)
{
	const auto it = object.find(name);
	if (it == object.end() || !it->second.is_number()) {
		return fallback;
	}
	const double value = it->second.number_value();
	if (value < 0.0 || value > 4294967295.0 || value != static_cast<double>(static_cast<uint32_t>(value))) {
		return fallback;
	}
	return static_cast<uint32_t>(value);
}

inline bool BoolField(const json11::Json::object &object, const char *name, bool fallback)
{
	const auto it = object.find(name);
	return it != object.end() && it->second.is_bool() ? it->second.bool_value() : fallback;
}

inline std::string StringField(const json11::Json::object &object, const char *name, const std::string &fallback)
{
	const auto it = object.find(name);
	return it != object.end() && it->second.is_string() ? it->second.string_value() : fallback;
}

inline void AddValidationErrorIf(std::vector<std::string> &errors, bool invalid, const char *message)
{
	if (invalid) {
		errors.emplace_back(message);
	}
}

inline void ValidateRequiredFields(const MultistreamDestinationConfig &cfg, std::vector<std::string> &errors)
{
	AddValidationErrorIf(errors,
			     cfg.id.empty() || cfg.id.size() > 64 ||
				     !std::all_of(cfg.id.begin(), cfg.id.end(), IsSpacelessIdChar),
			     "destination id must be 1-64 letters, digits, hyphens or underscores");
	AddValidationErrorIf(errors, cfg.name.empty(), "destination name is empty");
	AddValidationErrorIf(errors, !IsValidRtmpUrl(cfg.serverUrl),
			     "server URL must be a non-empty rtmp:// or rtmps:// URL");
	AddValidationErrorIf(errors, cfg.streamKey.empty(), "stream key is empty");
}

inline void ValidateMediaSettings(const MultistreamDestinationConfig &cfg, std::vector<std::string> &errors)
{
	AddValidationErrorIf(errors, cfg.bitrateKbps < 100 || cfg.bitrateKbps > 200000,
			     "video bitrate must be between 100 and 200000 kbps");
	AddValidationErrorIf(errors, cfg.audioBitrateKbps < 32 || cfg.audioBitrateKbps > 1024,
			     "audio bitrate must be between 32 and 1024 kbps");
	AddValidationErrorIf(errors, cfg.audioTrack < 1 || cfg.audioTrack > MultistreamMaxAudioTracks,
			     "audio track is outside the supported mix range");
	AddValidationErrorIf(errors, cfg.fpsDenominator < 1 || cfg.fpsDenominator > MultistreamMaxFpsDenominator,
			     "frame rate divisor must be between 1 and 8");
	AddValidationErrorIf(errors, cfg.encoderMode == MultistreamEncoderMode::Independent && cfg.encoderId.empty(),
			     "independent encoder id is empty");
}

inline void ValidateDimensions(const MultistreamDestinationConfig &cfg, std::vector<std::string> &errors)
{
	if ((cfg.width == 0) != (cfg.height == 0)) {
		errors.emplace_back("custom width and height must be set together");
		return;
	}
	if (cfg.width == 0) {
		return;
	}
	AddValidationErrorIf(errors,
			     cfg.width % 2 != 0 || cfg.height % 2 != 0 || cfg.width < 16 || cfg.height < 16 ||
				     cfg.width > MultistreamMaxDimension || cfg.height > MultistreamMaxDimension,
			     "custom dimensions must be even values between 16 and 8192");
}

inline void ValidateTimingSettings(const MultistreamDestinationConfig &cfg, std::vector<std::string> &errors)
{
	AddValidationErrorIf(errors,
			     cfg.delayMode == MultistreamDelayMode::Custom &&
				     (cfg.delaySec == 0 || cfg.delaySec > MultistreamMaxDelaySec),
			     "custom stream delay must be between 1 and 3600 seconds");
	if (cfg.reconnectMode != MultistreamReconnectMode::Custom) {
		return;
	}
	AddValidationErrorIf(errors, cfg.maxRetries == 0 || cfg.maxRetries > 100,
			     "custom reconnect retry count must be between 1 and 100");
	AddValidationErrorIf(errors, cfg.retryDelaySec == 0 || cfg.retryDelaySec > 60,
			     "custom reconnect delay must be between 1 and 60 seconds");
}

} // namespace multistream_config_detail

inline std::vector<std::string> ValidateMultistreamDestination(const MultistreamDestinationConfig &cfg)
{
	std::vector<std::string> errors;
	multistream_config_detail::ValidateRequiredFields(cfg, errors);
	multistream_config_detail::ValidateMediaSettings(cfg, errors);
	multistream_config_detail::ValidateDimensions(cfg, errors);
	multistream_config_detail::ValidateTimingSettings(cfg, errors);
	return errors;
}

inline std::vector<std::string>
ValidateMultistreamDestinations(const std::vector<MultistreamDestinationConfig> &configs)
{
	std::vector<std::string> errors;
	std::set<std::string> ids;
	for (const MultistreamDestinationConfig &cfg : configs) {
		std::vector<std::string> local = ValidateMultistreamDestination(cfg);
		errors.insert(errors.end(), local.begin(), local.end());
		if (!cfg.id.empty() && !ids.insert(cfg.id).second) {
			errors.emplace_back("duplicate destination id: " + cfg.id);
		}
	}
	return errors;
}

inline bool IsValidMultistreamDestination(const MultistreamDestinationConfig &cfg)
{
	return ValidateMultistreamDestination(cfg).empty();
}

inline json11::Json MultistreamDestinationToJson(const MultistreamDestinationConfig &cfg)
{
	using namespace multistream_config_detail;
	return json11::Json::object{
		{"id", cfg.id},
		{"name", cfg.name},
		{"serverUrl", cfg.serverUrl},
		{"streamKey", cfg.streamKey},
		{"enabled", cfg.enabled},
		{"startWithMainStream", cfg.startWithMainStream},
		{"encoderMode", EncoderModeName(cfg.encoderMode)},
		{"encoderId", cfg.encoderId},
		{"bitrateKbps", static_cast<double>(cfg.bitrateKbps)},
		{"audioBitrateKbps", static_cast<double>(cfg.audioBitrateKbps)},
		{"audioTrack", static_cast<double>(cfg.audioTrack)},
		{"width", static_cast<double>(cfg.width)},
		{"height", static_cast<double>(cfg.height)},
		{"fpsDenominator", static_cast<double>(cfg.fpsDenominator)},
		{"scaleFilter", ScaleFilterName(cfg.scaleFilter)},
		{"delayMode", DelayModeName(cfg.delayMode)},
		{"delaySec", static_cast<double>(cfg.delaySec)},
		{"reconnectMode", ReconnectModeName(cfg.reconnectMode)},
		{"maxRetries", static_cast<double>(cfg.maxRetries)},
		{"retryDelaySec", static_cast<double>(cfg.retryDelaySec)},
	};
}

inline bool MultistreamDestinationFromJson(const json11::Json &json, MultistreamDestinationConfig &cfg,
					   std::string *error)
{
	using namespace multistream_config_detail;
	if (!json.is_object()) {
		if (error) {
			*error = "destination entry is not an object";
		}
		return false;
	}

	const json11::Json::object &object = json.object_items();
	cfg.id = StringField(object, "id", cfg.id);
	cfg.name = StringField(object, "name", cfg.name);
	cfg.serverUrl = StringField(object, "serverUrl", cfg.serverUrl);
	cfg.streamKey = StringField(object, "streamKey", cfg.streamKey);
	cfg.enabled = BoolField(object, "enabled", cfg.enabled);
	cfg.startWithMainStream = BoolField(object, "startWithMainStream", cfg.startWithMainStream);
	cfg.encoderId = StringField(object, "encoderId", cfg.encoderId);
	cfg.bitrateKbps = UIntField(object, "bitrateKbps", cfg.bitrateKbps);
	cfg.audioBitrateKbps = UIntField(object, "audioBitrateKbps", cfg.audioBitrateKbps);
	cfg.audioTrack = UIntField(object, "audioTrack", cfg.audioTrack);
	cfg.width = UIntField(object, "width", cfg.width);
	cfg.height = UIntField(object, "height", cfg.height);
	cfg.fpsDenominator = UIntField(object, "fpsDenominator", cfg.fpsDenominator);
	cfg.delaySec = UIntField(object, "delaySec", cfg.delaySec);
	cfg.maxRetries = UIntField(object, "maxRetries", cfg.maxRetries);
	cfg.retryDelaySec = UIntField(object, "retryDelaySec", cfg.retryDelaySec);

	const std::string encoderMode = StringField(object, "encoderMode", EncoderModeName(cfg.encoderMode));
	if (!EncoderModeFromName(encoderMode, cfg.encoderMode)) {
		if (error) {
			*error = "unknown encoderMode: " + encoderMode;
		}
		return false;
	}
	const std::string scaleFilter = StringField(object, "scaleFilter", ScaleFilterName(cfg.scaleFilter));
	if (!ScaleFilterFromName(scaleFilter, cfg.scaleFilter)) {
		if (error) {
			*error = "unknown scaleFilter: " + scaleFilter;
		}
		return false;
	}
	const std::string delayMode = StringField(object, "delayMode", DelayModeName(cfg.delayMode));
	if (!DelayModeFromName(delayMode, cfg.delayMode)) {
		if (error) {
			*error = "unknown delayMode: " + delayMode;
		}
		return false;
	}
	const std::string reconnectMode = StringField(object, "reconnectMode", ReconnectModeName(cfg.reconnectMode));
	if (!ReconnectModeFromName(reconnectMode, cfg.reconnectMode)) {
		if (error) {
			*error = "unknown reconnectMode: " + reconnectMode;
		}
		return false;
	}
	return true;
}

inline std::string SerializeMultistreamDestinations(const std::vector<MultistreamDestinationConfig> &configs)
{
	json11::Json::array items;
	items.reserve(configs.size());
	for (const MultistreamDestinationConfig &cfg : configs) {
		items.push_back(MultistreamDestinationToJson(cfg));
	}
	return json11::Json(json11::Json::object{{"version", 1}, {"destinations", items}}).dump();
}

namespace multistream_config_detail {

inline bool ConfigError(std::string *error, const std::string &message)
{
	if (error) {
		*error = message;
	}
	return false;
}

inline bool ParseRoot(const std::string &text, json11::Json &root, std::string *error)
{
	std::string parseError;
	root = json11::Json::parse(text, parseError);
	if (!parseError.empty()) {
		return ConfigError(error, parseError);
	}
	if (!root.is_object()) {
		return ConfigError(error, "root is not an object");
	}
	return true;
}

inline bool ValidateRootVersion(const json11::Json::object &object, std::string *error)
{
	const auto version = object.find("version");
	if (version == object.end() || !version->second.is_number() || version->second.int_value() != 1) {
		return ConfigError(error, "unsupported multistream config version");
	}
	return true;
}

inline bool FindDestinationsArray(const json11::Json::object &object, const json11::Json **destinations,
				  std::string *error)
{
	const auto it = object.find("destinations");
	if (it == object.end() || !it->second.is_array()) {
		return ConfigError(error, "destinations is missing or not an array");
	}
	*destinations = &it->second;
	return true;
}

inline bool ParseDestinationArray(const json11::Json &destinations, std::vector<MultistreamDestinationConfig> &configs,
				  std::string *error)
{
	for (const json11::Json &item : destinations.array_items()) {
		MultistreamDestinationConfig cfg;
		std::string itemError;
		if (!MultistreamDestinationFromJson(item, cfg, &itemError)) {
			configs.clear();
			return ConfigError(error, itemError);
		}
		configs.push_back(std::move(cfg));
	}
	return true;
}

} // namespace multistream_config_detail

inline bool DeserializeMultistreamDestinations(const std::string &text,
					       std::vector<MultistreamDestinationConfig> &configs, std::string *error)
{
	using namespace multistream_config_detail;

	configs.clear();
	if (error) {
		error->clear();
	}
	if (text.empty()) {
		return true;
	}

	json11::Json root;
	if (!ParseRoot(text, root, error)) {
		return false;
	}
	const json11::Json::object &object = root.object_items();
	if (!ValidateRootVersion(object, error)) {
		return false;
	}
	const json11::Json *destinations = nullptr;
	if (!FindDestinationsArray(object, &destinations, error)) {
		return false;
	}
	return ParseDestinationArray(*destinations, configs, error);
}

inline std::string MultistreamOutputObjectName(const std::string &id)
{
	return "multistream_output_" + id;
}

inline std::string MultistreamServiceObjectName(const std::string &id)
{
	return "multistream_service_" + id;
}

inline std::string MultistreamVideoEncoderName(const std::string &id)
{
	return "multistream_video_" + id;
}

inline std::string MultistreamAudioEncoderName(const std::string &id)
{
	return "multistream_audio_" + id;
}

inline uint32_t ResolveMultistreamDelaySeconds(const MultistreamDestinationConfig &cfg, bool obsDelayEnabled,
					       uint32_t obsDelaySec)
{
	switch (cfg.delayMode) {
	case MultistreamDelayMode::Disabled:
		return 0;
	case MultistreamDelayMode::Custom:
		return cfg.delaySec;
	case MultistreamDelayMode::InheritObs:
		break;
	}
	return obsDelayEnabled ? obsDelaySec : 0;
}

inline MultistreamReconnectSettings ResolveMultistreamReconnect(const MultistreamDestinationConfig &cfg,
								bool obsReconnectEnabled, uint32_t obsMaxRetries,
								uint32_t obsRetryDelaySec)
{
	switch (cfg.reconnectMode) {
	case MultistreamReconnectMode::Disabled:
		return {0, obsRetryDelaySec};
	case MultistreamReconnectMode::Custom:
		return {cfg.maxRetries, cfg.retryDelaySec};
	case MultistreamReconnectMode::InheritObs:
		break;
	}
	return {obsReconnectEnabled ? obsMaxRetries : 0, obsRetryDelaySec};
}

inline bool MultistreamUsesScaledEncoder(const MultistreamDestinationConfig &cfg)
{
	return cfg.encoderMode == MultistreamEncoderMode::Independent && cfg.width != 0 && cfg.height != 0;
}
