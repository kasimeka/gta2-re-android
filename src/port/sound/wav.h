// WAV files as the stream voices play them: the header is parsed and each read unit decoded by pure functions over
// bytes the caller read (sound/audio.cpp does the reading).
#pragma once
#include "sound/audio.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace PortAudio::Wav
{
// Header bytes parsed at most: a WAV's fmt chunk and its data chunk's header must lie within them.
inline constexpr uint32_t kMaxHeaderBytes = 4096;
// Bytes read at a time: one IMA ADPCM block, or a run of PCM frames.
inline constexpr uint32_t kMaxUnitBytes = 4096;
// What one unit decodes to, at most: an IMA ADPCM mono block of kMaxUnitBytes.
inline constexpr size_t kMaxUnitSamples = 8192;

enum class Encoding : uint8_t
{
    Pcm8, // unsigned
    Pcm16,
    ImaAdpcm,
};

// Whether a WAV holds every data byte its header declares, or the file ends first (the bytes present play).
enum class Extent : uint8_t
{
    AsDeclared,
    Truncated,
};

struct Info
{
    Encoding encoding;
    Layout layout;
    uint32_t rateHz; // > 0
    Bytes dataOffset;
    Frames length; // > 0
    // A read unit: one IMA ADPCM block or a run of PCM frames, decoded whole; the last one may be short.
    Frames unitFrames;
    Bytes unitBytes; // <= kMaxUnitBytes
    Extent dataExtent;
};

enum class Error : uint8_t
{
    NotRiffWave,
    TooManyChunks,
    HeaderTooLong, // a chunk the parser needs starts past kMaxHeaderBytes
    ChunkPastEnd,  // fmt, or a chunk before data (a data chunk past the end is cut to the file)
    NoFmt,
    ShortFmt,
    NoData,
    Channels, // neither mono nor stereo
    NoRate,
    Encoding, // neither 8- or 16-bit PCM nor IMA ADPCM
    BlockAlign,
    Empty,
};

const char* Describe(Error error);

// `header` is the file's start: all of it, or its first kMaxHeaderBytes.
std::expected<Info, Error> Parse(std::span<const uint8_t> header, Bytes fileSize);

struct Unit
{
    Bytes offset; // in the file
    Bytes size;
    Frames first;
    Frames length;
};

// The read unit holding a frame below info.length.
Unit UnitAt(const Info& info, Frames frame);

// Decodes one read unit (info's, read whole) into out, interleaved 16-bit; returns the samples written.
size_t Decode(const Info& info, std::span<const uint8_t> unit, std::span<int16_t, kMaxUnitSamples> out);

// Unsigned 8-bit PCM as signed 16-bit.
constexpr int16_t Pcm16Of(uint8_t pcm8)
{
    return static_cast<int16_t>((pcm8 - 128) * 256);
}
static_assert(Pcm16Of(0) == -32768 && Pcm16Of(128) == 0 && Pcm16Of(255) == 32512);
} // namespace PortAudio::Wav
