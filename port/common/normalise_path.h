// Game paths arrive Windows-style ("data\\Bil.sty"); the imported game files are stored lowercased with '/'
// separators. NormalisePath maps one to the other without allocating, into a buffer the caller owns.
#pragma once
#include <stddef.h>

#include <algorithm>
#include <span>
#include <string_view>

#include "common/gta2_assert.h"

// Win32 MAX_PATH, the size of every path buffer the game builds.
inline constexpr size_t kMaxPath = 260;

namespace normalise_path_detail
{
// ASCII only, like bionic's tolower.
constexpr char MapChar(char c)
{
    return c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

constexpr bool StartsWithMapped(std::string_view s, std::string_view prefix)
{
    return s.size() >= prefix.size() && std::ranges::equal(s.substr(0, prefix.size()), prefix, {}, MapChar);
}

// The game looks for its music CD as "<drive>:\GTAUDIO\". The music files are installed in data/gtaudio, so drive C
// stands in for the CD.
inline constexpr std::string_view kCdMusicDir = "c:/gtaudio";
inline constexpr std::string_view kInstalledMusicDir = "data/gtaudio";
} // namespace normalise_path_detail

// Writes the normalised path NUL-terminated into out and returns its length.
constexpr size_t NormalisePath(std::string_view path, std::span<char, kMaxPath> out)
{
    using namespace normalise_path_detail;
    while (path.size() > 2 && StartsWithMapped(path, "./"))
    {
        path.remove_prefix(2);
    }
    const bool onCd = StartsWithMapped(path, kCdMusicDir);
    const std::string_view head = onCd ? kInstalledMusicDir : std::string_view{};
    const std::string_view tail = onCd ? path.substr(kCdMusicDir.size()) : path;
    const size_t length = head.size() + tail.size();
    GTA2_ASSERT(length < out.size(), "path of %zu chars past kMaxPath %zu", length, out.size());
    const auto headEnd = std::ranges::copy(head, out.begin()).out;
    const auto tailEnd = std::ranges::transform(tail, headEnd, MapChar).out;
    *tailEnd = '\0';
    return length;
}
