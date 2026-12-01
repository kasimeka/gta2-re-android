// AudioOutput (sound/audio_output.h) on AAudio.
#include "sound/audio_output.h"

#include <aaudio/AAudio.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "common/log.h"
#include "sound/sound.h"

namespace
{
AAudioStream* gStream = nullptr;
// The channels of the open stream, for the callback.
size_t gChannels = 2;

auto Callback(AAudioStream* /*unused*/, void* /*unused*/, void* audioData, int32_t numFrames)
    -> aaudio_data_callback_result_t
{
    PortAudio::MixOutput(std::span(static_cast<int16_t*>(audioData), static_cast<size_t>(numFrames) * gChannels),
                         numFrames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void CloseStream()
{
    AAudioStream_close(gStream);
    gStream = nullptr;
}
} // namespace

namespace AudioOutput
{
auto Open(PortAudio::OutputLayout layout) -> std::optional<int32_t>
{
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || (builder == nullptr))
    {
        return std::nullopt;
    }
    gChannels = PortAudio::ChannelsOf(layout);
    const auto channels = static_cast<int32_t>(gChannels);
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    // Six channels are taken as 5.1; the game usage lets the system spatialize them for headphones.
    AAudioStreamBuilder_setChannelCount(builder, channels);
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_SONIFICATION);
    // The device's own rate (none requested) and normal buffers: callbacks every 10-20 ms rather than every couple,
    // still well inside one 33 ms game step.
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
    AAudioStreamBuilder_setDataCallback(builder, Callback, nullptr);

    const aaudio_result_t res = AAudioStreamBuilder_openStream(builder, &gStream);
    AAudioStreamBuilder_delete(builder);
    if (res != AAUDIO_OK || gStream == nullptr)
    {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): the log is printf-style
        PortLog::Print(PortLog::Level::Error, "GTA2_AUDIO", "AAudio openStream failed: %d", res);
        gStream = nullptr;
        return std::nullopt;
    }
    const int32_t rate = AAudioStream_getSampleRate(gStream);
    AAudioStream_requestStart(gStream);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): the log is printf-style
    PortLog::Print(PortLog::Level::Info, "GTA2_AUDIO", "AAudio mixer started at %d Hz, %d channels, %d frames a burst",
                   rate, channels, AAudioStream_getFramesPerBurst(gStream));
    return rate;
}

void Close()
{
    if (gStream != nullptr)
    {
        AAudioStream_requestStop(gStream);
        CloseStream();
    }
}

void Pause()
{
    if (gStream != nullptr)
    {
        AAudioStream_requestPause(gStream);
    }
}

auto Resume(PortAudio::OutputLayout layout) -> std::optional<int32_t>
{
    if (gStream != nullptr)
    {
        const aaudio_stream_state_t state = AAudioStream_getState(gStream);
        const bool lost = state == AAUDIO_STREAM_STATE_DISCONNECTED || state == AAUDIO_STREAM_STATE_CLOSED ||
                          state == AAUDIO_STREAM_STATE_CLOSING || state == AAUDIO_STREAM_STATE_UNKNOWN;
        if (!lost && AAudioStream_requestStart(gStream) == AAUDIO_OK)
        {
            return AAudioStream_getSampleRate(gStream);
        }
        CloseStream();
    }
    return Open(layout);
}

auto IsOpen() -> bool
{
    return gStream != nullptr;
}
} // namespace AudioOutput
