#pragma once

#include <cstdint>
#include <string>
#include <vector>

inline constexpr uint32_t MultistreamMaxAudioTracks = 6;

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

inline std::vector<std::string> ValidateMultistreamDestination(const MultistreamDestinationConfig &)
{
	return {"not implemented"};
}

inline std::vector<std::string> ValidateMultistreamDestinations(const std::vector<MultistreamDestinationConfig> &)
{
	return {"not implemented"};
}

inline bool IsValidMultistreamDestination(const MultistreamDestinationConfig &cfg)
{
	return ValidateMultistreamDestination(cfg).empty();
}

inline std::string SerializeMultistreamDestinations(const std::vector<MultistreamDestinationConfig> &)
{
	return {};
}

inline bool DeserializeMultistreamDestinations(const std::string &, std::vector<MultistreamDestinationConfig> &,
					       std::string *)
{
	return false;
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

inline uint32_t ResolveMultistreamDelaySeconds(const MultistreamDestinationConfig &, bool, uint32_t)
{
	return 0;
}

inline MultistreamReconnectSettings ResolveMultistreamReconnect(const MultistreamDestinationConfig &, bool, uint32_t,
								uint32_t retryDelaySec)
{
	return {0, retryDelaySec};
}

inline bool MultistreamUsesScaledEncoder(const MultistreamDestinationConfig &)
{
	return false;
}
