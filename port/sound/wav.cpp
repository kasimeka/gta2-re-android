#include "sound/wav.h"
#include "common/gta2_assert.h"
#include "sound/audio.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace PortAudio::Wav
{
namespace
{
// Chunks walked in a header before giving up on finding fmt and data.
constexpr int kMaxChunks = 64;

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): RIFF/WAVE and IMA ADPCM layouts and
// test data
constexpr auto U16At(std::span<const uint8_t> bytes, size_t offset) -> uint32_t
{
    return bytes[offset] | uint32_t{bytes[offset + 1]} << 8;
}

constexpr auto U32At(std::span<const uint8_t> bytes, size_t offset) -> uint32_t
{
    return U16At(bytes, offset) | U16At(bytes, offset + 2) << 16;
}

constexpr auto TagAt(std::span<const uint8_t> bytes, size_t offset, std::string_view tag) -> bool
{
    return std::ranges::equal(bytes.subspan(offset, tag.size()), tag, {}, {},
                              [](char character) { return static_cast<uint8_t>(character); });
}

struct Fmt
{
    uint32_t audioFormat;
    uint32_t channels;
    uint32_t rateHz;
    uint32_t blockAlign;
    uint32_t bitsPerSample;
};

constexpr auto FmtAt(std::span<const uint8_t> body) -> Fmt
{
    return {.audioFormat = U16At(body, 0),
            .channels = U16At(body, 2),
            .rateHz = U32At(body, 4),
            .blockAlign = U16At(body, 12),
            .bitsPerSample = U16At(body, 14)};
}

struct DataChunk
{
    Bytes offset;
    Bytes size; // present in the file
    Extent extent;
};

constexpr auto ImaBlockFrames(uint32_t blockAlign, Layout layout) -> uint32_t
{
    switch (layout)
    {
    case Layout::Mono:
        return 1 + ((blockAlign - 4) * 2); // a header frame, then two per byte
    case Layout::Stereo:
        return 1 + ((blockAlign - 8) / 8 * 8); // a header frame, then eight per 8-byte group (4 left, 4 right)
    }
    std::unreachable();
}
static_assert(ImaBlockFrames(kMaxUnitBytes, Layout::Mono) <= kMaxUnitSamples);
static_assert(size_t{ImaBlockFrames(kMaxUnitBytes, Layout::Stereo)} * 2 <= kMaxUnitSamples);

constexpr auto InfoOf(const Fmt& fmt, DataChunk data) -> std::expected<Info, Error>
{
    if (fmt.channels != 1 && fmt.channels != 2)
    {
        return std::unexpected(Error::Channels);
    }
    if (fmt.rateHz == 0)
    {
        return std::unexpected(Error::NoRate);
    }
    const Layout layout = fmt.channels == 1 ? Layout::Mono : Layout::Stereo;
    const auto info = [&](Encoding encoding, Frames length, Frames unitFrames,
                          Bytes unitBytes) -> std::expected<Info, Error> {
        if (length == Frames{0})
        {
            return std::unexpected(Error::Empty);
        }
        return Info{.encoding = encoding,
                    .layout = layout,
                    .rateHz = fmt.rateHz,
                    .dataOffset = data.offset,
                    .length = length,
                    .unitFrames = unitFrames,
                    .unitBytes = unitBytes,
                    .dataExtent = data.extent};
    };
    if (fmt.audioFormat == 1 && (fmt.bitsPerSample == 8 || fmt.bitsPerSample == 16))
    {
        const Bits bits = fmt.bitsPerSample == 8 ? Bits::Eight : Bits::Sixteen;
        const uint32_t bytesPerFrame = BytesPerFrame(bits, layout);
        const Frames unitFrames = FramesIn(Bytes{kMaxUnitBytes}, bytesPerFrame);
        return info(bits == Bits::Eight ? Encoding::Pcm8 : Encoding::Pcm16, FramesIn(data.size, bytesPerFrame),
                    unitFrames, BytesOf(unitFrames, bytesPerFrame));
    }
    if (fmt.audioFormat == 0x11)
    {
        if (fmt.blockAlign < 4 * fmt.channels || fmt.blockAlign > kMaxUnitBytes)
        {
            return std::unexpected(Error::BlockAlign);
        }
        const uint32_t blockFrames = ImaBlockFrames(fmt.blockAlign, layout);
        return info(Encoding::ImaAdpcm, Frames{data.size.n / fmt.blockAlign * blockFrames}, Frames{blockFrames},
                    Bytes{fmt.blockAlign});
    }
    return std::unexpected(Error::Encoding);
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity): one walk over the chunks with each check in file order
constexpr auto ParseHeader(std::span<const uint8_t> header, Bytes fileSize) -> std::expected<Info, Error>
{
    if (header.size() < 12 || !TagAt(header, 0, "RIFF") || !TagAt(header, 8, "WAVE"))
    {
        return std::unexpected(Error::NotRiffWave);
    }
    std::optional<Fmt> fmt;
    std::optional<DataChunk> data;
    uint64_t offset = 12;
    for (int chunk = 0; !fmt || !data; ++chunk)
    {
        if (chunk == kMaxChunks)
        {
            return std::unexpected(Error::TooManyChunks);
        }
        if (offset + 8 > fileSize.n)
        {
            return std::unexpected(fmt ? Error::NoData : Error::NoFmt);
        }
        if (offset + 8 > header.size())
        {
            return std::unexpected(Error::HeaderTooLong);
        }
        const uint32_t size = U32At(header, offset + 4);
        const uint64_t body = offset + 8;
        // body <= fileSize, a uint32_t.
        const auto present = static_cast<uint32_t>(std::min<uint64_t>(size, fileSize.n - body));
        const bool truncated = present < size;
        if (TagAt(header, offset, "fmt "))
        {
            if (truncated)
            {
                return std::unexpected(Error::ChunkPastEnd);
            }
            if (size < 16)
            {
                return std::unexpected(Error::ShortFmt);
            }
            if (body + 16 > header.size())
            {
                return std::unexpected(Error::HeaderTooLong);
            }
            fmt = FmtAt(header.subspan(body, 16));
        }
        else if (TagAt(header, offset, "data"))
        {
            // Many tools write a data size past the file's end: the bytes present play.
            data = DataChunk{.offset = Bytes{static_cast<uint32_t>(body)},
                             .size = Bytes{present},
                             .extent = truncated ? Extent::Truncated : Extent::AsDeclared};
        }
        else if (truncated && !data)
        {
            return std::unexpected(Error::ChunkPastEnd);
        }
        // A chunk past the end ends the walk at the next check.
        offset = body + size + (size & 1);
    }
    return InfoOf(*fmt, *data);
}

struct TestHeader
{
    uint32_t audioFormat;
    uint32_t channels;
    uint32_t bits;
    uint32_t blockAlign;
    uint32_t dataBytes;
};

// A canonical 44-byte header (RIFF, fmt, data), followed in the file by dataBytes.
constexpr auto HeaderFor(const TestHeader& t) -> std::array<uint8_t, 44>
{
    std::array<uint8_t, 44> h{};
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): test helper, every call names its fields
    const auto put = [&h](size_t offset, uint32_t v, size_t n) {
        for (size_t i = 0; i < n; ++i)
        {
            h[offset + i] = static_cast<uint8_t>(v >> (8 * i));
        }
    };
    const auto tag = [&h](size_t offset, std::string_view name) {
        std::ranges::transform(name, std::span(h).subspan(offset).begin(),
                               [](char character) { return static_cast<uint8_t>(character); });
    };
    tag(0, "RIFF");
    put(4, 36 + t.dataBytes, 4);
    tag(8, "WAVE");
    tag(12, "fmt ");
    put(16, 16, 4);
    put(20, t.audioFormat, 2);
    put(22, t.channels, 2);
    put(24, 22050, 4);
    put(32, t.blockAlign, 2);
    put(34, t.bits, 2);
    tag(36, "data");
    put(40, t.dataBytes, 4);
    return h;
}

constexpr auto ParseTest(const TestHeader& t, uint32_t fileBytes) -> std::expected<Info, Error>
{
    const std::array<uint8_t, 44> h = HeaderFor(t);
    return ParseHeader(h, Bytes{fileBytes});
}

// RIFF WAVE, then a LIST chunk declaring 1000 bytes and a 4-byte data chunk, in either order; the file ends there.
constexpr std::array<uint8_t, 32> kJunkThenData = {'R', 'I', 'F', 'F', 24,  0,    0, 0, 'W', 'A', 'V',
                                                   'E', 'L', 'I', 'S', 'T', 0xE8, 3, 0, 0,   'd', 'a',
                                                   't', 'a', 4,   0,   0,   0,    1, 2, 3,   4};
constexpr std::array<uint8_t, 32> kDataThenJunk = {'R', 'I', 'F', 'F', 24,  0,   0,    0, 'W', 'A', 'V',
                                                   'E', 'd', 'a', 't', 'a', 4,   0,    0, 0,   1,   2,
                                                   3,   4,   'L', 'I', 'S', 'T', 0xE8, 3, 0,   0};

constexpr auto ParseChunks(std::span<const uint8_t> file) -> std::expected<Info, Error>
{
    return ParseHeader(file, Bytes{static_cast<uint32_t>(file.size())});
}

static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 1044)
                  ->length == Frames{500});
static_assert(ParseTest({.audioFormat = 1, .channels = 2, .bits = 8, .blockAlign = 2, .dataBytes = 1001}, 1044 + 1)
                  ->length == Frames{500});
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 1044)
                  ->dataOffset == Bytes{44});
static_assert(ParseTest({.audioFormat = 0x11, .channels = 2, .bits = 4, .blockAlign = 2048, .dataBytes = 4096},
                        44 + 4096)
                  ->length == Frames{2 * 2041});
static_assert(ParseTest({.audioFormat = 1, .channels = 6, .bits = 16, .blockAlign = 12, .dataBytes = 1200}, 1244)
                  .error() == Error::Channels);
static_assert(ParseTest({.audioFormat = 1, .channels = 0, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 1044)
                  .error() == Error::Channels);
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 1044)
                  ->dataExtent == Extent::AsDeclared);
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 1000)
                  ->length == Frames{478});
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 1000)
                  ->dataExtent == Extent::Truncated);
static_assert(ParseTest({.audioFormat = 0x11, .channels = 2, .bits = 4, .blockAlign = 2048, .dataBytes = 4096},
                        44 + 3000)
                  ->length == Frames{2041});
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 44)
                  .error() == Error::Empty);
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 30)
                  .error() == Error::ChunkPastEnd);
static_assert(ParseChunks(kJunkThenData).error() == Error::ChunkPastEnd);
static_assert(ParseChunks(kDataThenJunk).error() == Error::NoFmt);
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 24, .blockAlign = 3, .dataBytes = 999}, 1043)
                  .error() == Error::Encoding);
static_assert(ParseTest({.audioFormat = 0x11, .channels = 1, .bits = 4, .blockAlign = 8192, .dataBytes = 8192},
                        44 + 8192)
                  .error() == Error::BlockAlign);
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 0}, 44).error() ==
              Error::Empty);
static_assert(ParseTest({.audioFormat = 1, .channels = 1, .bits = 16, .blockAlign = 2, .dataBytes = 1000}, 36)
                  .error() == Error::NoData);

constexpr std::array<int, 16> kImaIndexTable = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
constexpr std::array<int, 89> kImaStepTable = {
    7,    8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,   28,
    31,   34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,  118,
    130,  143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,  494,
    544,  598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878, 2066,
    2272, 2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

struct ImaChannel
{
    int predictor;
    int stepIdx; // 0..88
};

inline auto ImaStep(uint8_t nibble, ImaChannel& channel) -> int16_t
{
    const int step = kImaStepTable[static_cast<size_t>(channel.stepIdx)];
    int diff = step >> 3;
    if ((nibble & 1) != 0)
    {
        diff += step >> 2;
    }
    if ((nibble & 2) != 0)
    {
        diff += step >> 1;
    }
    if ((nibble & 4) != 0)
    {
        diff += step;
    }
    channel.predictor =
        std::clamp((nibble & 8) != 0 ? channel.predictor - diff : channel.predictor + diff, -32768, 32767);
    channel.stepIdx = std::clamp(channel.stepIdx + kImaIndexTable[nibble & 0xF], 0, 88);
    return static_cast<int16_t>(channel.predictor);
}

// Decodes one IMA ADPCM block (at least 4 bytes per channel) into out, interleaved; returns the samples written.
auto DecodeImaBlock(std::span<const uint8_t> block, Layout layout, std::span<int16_t, kMaxUnitSamples> out) -> size_t
{
    const size_t channels = ChannelsOf(layout);
    std::array<ImaChannel, 2> state{};
    size_t n = 0;
    for (size_t channel = 0; channel < channels; ++channel)
    {
        const auto predictor = static_cast<int16_t>(U16At(block, channel * 4));
        state[channel] = {.predictor = predictor, .stepIdx = std::clamp<int>(block[(channel * 4) + 2], 0, 88)};
        out[n++] = predictor;
    }
    const std::span<const uint8_t> body = block.subspan(channels * 4);
    switch (layout)
    {
    case Layout::Mono:
        for (const uint8_t byte : body)
        {
            out[n++] = ImaStep(byte & 0xF, state[0]);
            out[n++] = ImaStep(byte >> 4, state[0]);
        }
        break;
    case Layout::Stereo:
        for (size_t group = 0; group + 8 <= body.size(); group += 8)
        {
            // Four bytes of left nibbles, then four of right: eight frames.
            for (size_t i = 0; i < 4; ++i)
            {
                const uint8_t left = body[group + i];
                const uint8_t right = body[group + 4 + i];
                out[n + (i * 4)] = ImaStep(left & 0xF, state[0]);
                out[n + (i * 4) + 2] = ImaStep(left >> 4, state[0]);
                out[n + (i * 4) + 1] = ImaStep(right & 0xF, state[1]);
                out[n + (i * 4) + 3] = ImaStep(right >> 4, state[1]);
            }
            n += 16;
        }
        break;
    }
    return n;
}
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)
} // namespace

auto Describe(Error error) -> const char*
{
    switch (error)
    {
    case Error::NotRiffWave:
        return "not a RIFF WAVE file";
    case Error::TooManyChunks:
        return "no fmt and data among its first chunks";
    case Error::HeaderTooLong:
        return "fmt or data chunk past the header bytes read";
    case Error::ChunkPastEnd:
        return "a chunk runs past the end of the file";
    case Error::NoFmt:
        return "no fmt chunk";
    case Error::ShortFmt:
        return "fmt chunk shorter than 16 bytes";
    case Error::NoData:
        return "no data chunk";
    case Error::Channels:
        return "neither mono nor stereo";
    case Error::NoRate:
        return "sample rate 0";
    case Error::Encoding:
        return "neither 8- or 16-bit PCM nor IMA ADPCM";
    case Error::BlockAlign:
        return "IMA ADPCM block size out of range";
    case Error::Empty:
        return "no whole frame of data";
    }
    std::unreachable();
}

auto Parse(std::span<const uint8_t> header, Bytes fileSize) -> std::expected<Info, Error>
{
    return ParseHeader(header, fileSize);
}

auto UnitAt(const Info& info, Frames frame) -> Unit
{
    GTA2_ASSERT(frame < info.length, "frame %u past a WAV of %u frames", frame.n, info.length.n);
    const uint32_t index = frame.n / info.unitFrames.n;
    const Frames first{index * info.unitFrames.n};
    const Frames length = std::min(info.unitFrames, Frames{info.length.n - first.n});
    const Bytes size =
        info.encoding == Encoding::ImaAdpcm ? info.unitBytes : BytesOf(length, info.unitBytes.n / info.unitFrames.n);
    return {.offset = Bytes{info.dataOffset.n + (index * info.unitBytes.n)},
            .size = size,
            .first = first,
            .length = length};
}

auto Decode(const Info& info, std::span<const uint8_t> unit, std::span<int16_t, kMaxUnitSamples> out) -> size_t
{
    GTA2_ASSERT(unit.size() <= kMaxUnitBytes, "WAV unit of %zu bytes past kMaxUnitBytes", unit.size());
    switch (info.encoding)
    {
    case Encoding::Pcm8:
        std::ranges::transform(unit, out.begin(), Pcm16Of);
        return unit.size();
    case Encoding::Pcm16:
        std::memcpy(out.data(), unit.data(), unit.size() & ~size_t{1});
        return unit.size() / 2;
    case Encoding::ImaAdpcm:
        GTA2_ASSERT(unit.size() == info.unitBytes.n, "IMA ADPCM unit of %zu bytes, blocks are %u", unit.size(),
                    info.unitBytes.n);
        return DecodeImaBlock(unit, info.layout, out);
    }
    std::unreachable();
}
} // namespace PortAudio::Wav
