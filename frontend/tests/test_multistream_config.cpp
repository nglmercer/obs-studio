#include "../utility/MultistreamConfig.hpp"

#include <cassert>
#include <string>
#include <vector>

static MultistreamDestinationConfig ValidDestination()
{
	MultistreamDestinationConfig cfg;
	cfg.id = "dest-main";
	cfg.name = "Twitch backup";
	cfg.serverUrl = "rtmp://ingest.example.invalid/live";
	cfg.streamKey = "secret key/with spaces";
	return cfg;
}

int main()
{
	MultistreamDestinationConfig valid = ValidDestination();
	assert(ValidateMultistreamDestination(valid).empty());
	assert(IsValidMultistreamDestination(valid));

	valid.serverUrl = "RTMPS://ingest.example.invalid/live";
	assert(ValidateMultistreamDestination(valid).empty());
	valid.serverUrl = "srt://ingest.example.invalid/live";
	assert(!ValidateMultistreamDestination(valid).empty());
	valid.serverUrl = "rtmp://";
	assert(!ValidateMultistreamDestination(valid).empty());
	valid.serverUrl = "";
	assert(!ValidateMultistreamDestination(valid).empty());
	valid = ValidDestination();

	valid.name.clear();
	assert(!ValidateMultistreamDestination(valid).empty());
	valid = ValidDestination();
	valid.streamKey.clear();
	assert(!ValidateMultistreamDestination(valid).empty());
	valid = ValidDestination();

	valid.width = 1280;
	valid.height = 0;
	assert(!ValidateMultistreamDestination(valid).empty());
	valid.height = 720;
	assert(ValidateMultistreamDestination(valid).empty());
	valid.width = 1279;
	assert(!ValidateMultistreamDestination(valid).empty());
	valid = ValidDestination();

	valid.audioTrack = 0;
	assert(!ValidateMultistreamDestination(valid).empty());
	valid.audioTrack = MultistreamMaxAudioTracks + 1;
	assert(!ValidateMultistreamDestination(valid).empty());
	valid = ValidDestination();

	valid.delayMode = MultistreamDelayMode::Custom;
	valid.delaySec = 0;
	assert(!ValidateMultistreamDestination(valid).empty());
	valid.delaySec = 30;
	assert(ValidateMultistreamDestination(valid).empty());
	valid = ValidDestination();

	valid.reconnectMode = MultistreamReconnectMode::Custom;
	valid.maxRetries = 0;
	assert(!ValidateMultistreamDestination(valid).empty());
	valid.maxRetries = 20;
	valid.retryDelaySec = 0;
	assert(!ValidateMultistreamDestination(valid).empty());
	valid.retryDelaySec = 3;
	assert(ValidateMultistreamDestination(valid).empty());
	valid = ValidDestination();

	std::vector<MultistreamDestinationConfig> destinations{valid, valid};
	assert(!ValidateMultistreamDestinations(destinations).empty());
	destinations[1].id = "dest-second";
	assert(ValidateMultistreamDestinations(destinations).empty());

	destinations[1].name = "Second \"quoted\" destination";
	destinations[1].streamKey = "line1\nline2\\key";
	destinations[1].serverUrl = "rtmps://example.invalid/app?token=a%20b";
	destinations[1].encoderMode = MultistreamEncoderMode::SharedMainStream;
	destinations[1].bitrateKbps = 4500;
	destinations[1].audioBitrateKbps = 192;
	destinations[1].audioTrack = 2;
	destinations[1].width = 1280;
	destinations[1].height = 720;
	destinations[1].fpsDenominator = 2;
	destinations[1].scaleFilter = MultistreamScaleFilter::Lanczos;
	destinations[1].delayMode = MultistreamDelayMode::Custom;
	destinations[1].delaySec = 20;
	destinations[1].reconnectMode = MultistreamReconnectMode::Custom;
	destinations[1].maxRetries = 12;
	destinations[1].retryDelaySec = 5;
	destinations[1].startWithMainStream = true;
	destinations[1].enabled = false;

	const std::string serialized = SerializeMultistreamDestinations(destinations);
	std::vector<MultistreamDestinationConfig> roundtrip;
	std::string error;
	assert(DeserializeMultistreamDestinations(serialized, roundtrip, &error));
	assert(error.empty());
	assert(roundtrip.size() == 2);
	assert(roundtrip[1].id == "dest-second");
	assert(roundtrip[1].name == destinations[1].name);
	assert(roundtrip[1].streamKey == destinations[1].streamKey);
	assert(roundtrip[1].serverUrl == destinations[1].serverUrl);
	assert(roundtrip[1].encoderMode == MultistreamEncoderMode::SharedMainStream);
	assert(roundtrip[1].bitrateKbps == 4500);
	assert(roundtrip[1].audioBitrateKbps == 192);
	assert(roundtrip[1].audioTrack == 2);
	assert(roundtrip[1].width == 1280);
	assert(roundtrip[1].height == 720);
	assert(roundtrip[1].fpsDenominator == 2);
	assert(roundtrip[1].scaleFilter == MultistreamScaleFilter::Lanczos);
	assert(roundtrip[1].delayMode == MultistreamDelayMode::Custom);
	assert(roundtrip[1].delaySec == 20);
	assert(roundtrip[1].reconnectMode == MultistreamReconnectMode::Custom);
	assert(roundtrip[1].maxRetries == 12);
	assert(roundtrip[1].retryDelaySec == 5);
	assert(roundtrip[1].startWithMainStream);
	assert(!roundtrip[1].enabled);

	std::vector<MultistreamDestinationConfig> empty;
	assert(DeserializeMultistreamDestinations("", empty, &error));
	assert(empty.empty());
	assert(!DeserializeMultistreamDestinations("{not json", empty, &error));
	assert(!DeserializeMultistreamDestinations("{\"version\":999,\"destinations\":[]}", empty, &error));

	assert(MultistreamOutputObjectName("dest-main") == "multistream_output_dest-main");
	assert(MultistreamServiceObjectName("dest-main") == "multistream_service_dest-main");
	assert(MultistreamVideoEncoderName("dest-main") == "multistream_video_dest-main");
	assert(MultistreamAudioEncoderName("dest-main") == "multistream_audio_dest-main");

	MultistreamDestinationConfig delay;
	delay.delayMode = MultistreamDelayMode::InheritObs;
	delay.delaySec = 42;
	assert(ResolveMultistreamDelaySeconds(delay, true, 7) == 7);
	delay.delayMode = MultistreamDelayMode::Disabled;
	assert(ResolveMultistreamDelaySeconds(delay, true, 7) == 0);
	delay.delayMode = MultistreamDelayMode::Custom;
	delay.delaySec = 19;
	assert(ResolveMultistreamDelaySeconds(delay, false, 7) == 19);

	MultistreamDestinationConfig reconnect;
	reconnect.reconnectMode = MultistreamReconnectMode::InheritObs;
	reconnect.maxRetries = 33;
	reconnect.retryDelaySec = 9;
	MultistreamReconnectSettings inherited = ResolveMultistreamReconnect(reconnect, true, 11, 4);
	assert(inherited.maxRetries == 11);
	assert(inherited.retryDelaySec == 4);
	inherited = ResolveMultistreamReconnect(reconnect, false, 11, 4);
	assert(inherited.maxRetries == 0);
	assert(inherited.retryDelaySec == 4);
	reconnect.reconnectMode = MultistreamReconnectMode::Disabled;
	MultistreamReconnectSettings disabled = ResolveMultistreamReconnect(reconnect, true, 11, 4);
	assert(disabled.maxRetries == 0);
	assert(disabled.retryDelaySec == 4);
	reconnect.reconnectMode = MultistreamReconnectMode::Custom;
	MultistreamReconnectSettings custom = ResolveMultistreamReconnect(reconnect, false, 11, 4);
	assert(custom.maxRetries == 33);
	assert(custom.retryDelaySec == 9);

	MultistreamDestinationConfig scale;
	assert(!MultistreamUsesScaledEncoder(scale));
	scale.encoderMode = MultistreamEncoderMode::SharedMainStream;
	scale.width = 1280;
	scale.height = 720;
	assert(!MultistreamUsesScaledEncoder(scale));
	scale.encoderMode = MultistreamEncoderMode::Independent;
	assert(MultistreamUsesScaledEncoder(scale));

	return 0;
}
