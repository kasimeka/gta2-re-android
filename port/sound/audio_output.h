#pragma once
// The platform's audio output (on Android, AAudio in port/android/sound): a stream of the layout's channels at the
// device's own rate, whose thread pulls mixed frames from PortAudio::MixOutput. Game thread, except MixOutput.
#include <cstdint>
#include <optional>
#include <span>

#include "sound/sound.h"

namespace PortAudio
{
// The output's thread: fills out (frames of the open layout's channels, interleaved) from the voices; no allocation,
// no waiting.
void MixOutput(std::span<int16_t> out, int32_t frames);
} // namespace PortAudio

namespace AudioOutput
{
// Opens and starts a stream; its rate in Hz, or none when there is no output.
std::optional<int32_t> Open(PortAudio::OutputLayout layout);
// Stops and closes the stream, if one is open.
void Close();
void Pause();
// Starts the stream again, or opens a new one when the old one was lost (a device change); its rate, or none.
std::optional<int32_t> Resume(PortAudio::OutputLayout layout);
bool IsOpen();
} // namespace AudioOutput
