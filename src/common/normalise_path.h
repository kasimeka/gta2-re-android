// Game paths arrive Windows-style ("data\\Bil.sty"); the imported game files are stored lowercased with '/'
// separators. NormalisePath maps one to the other without allocating, into a buffer the caller owns.
#pragma once
#include <stddef.h>

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string_view>

#include "common/gta2_assert.h"

// Win32 MAX_PATH, the size of every path buffer the game builds.
inline constexpr size_t kMaxPath = 260;
// Room left for the save names under it ("player/plyslot7.dat").
inline constexpr size_t kMaxMediaDir = 192;

// The app's media folder, where the game's player\ folder (saves, high scores) lives: absolute, kept with one trailing
// '/', copied verbatim (not lowercased) in front of the save's path.
class MediaDir
{
  public:
    static constexpr std::optional<MediaDir> Parse(std::string_view dir)
    {
        while (dir.ends_with('/'))
        {
            dir.remove_suffix(1);
        }
        const bool usable = dir.starts_with('/') && !dir.contains('\0') && dir.size() < kMaxMediaDir;
        if (!usable)
        {
            return std::nullopt;
        }
        MediaDir media;
        *std::ranges::copy(dir, media.chars_.begin()).out = '/';
        media.length_ = dir.size() + 1;
        return media;
    }

    constexpr std::string_view Path() const
    {
        return {chars_.data(), length_};
    }

  private:
    constexpr MediaDir() = default;
    std::array<char, kMaxMediaDir> chars_{};
    size_t length_ = 0;
};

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
// The game keeps its saves in "player\" under its working directory.
inline constexpr std::string_view kSavesDir = "player/";

// Written by SetMediaDir only.
inline std::optional<MediaDir> gMediaDir;
} // namespace normalise_path_detail

// Writes the normalised path NUL-terminated into out and returns its length. Saves go under media, which only save
// paths need: upstream global constructors open game files during library load, before the engine's start.
constexpr size_t NormalisePath(std::string_view path, const std::optional<MediaDir>& media,
                               std::span<char, kMaxPath> out)
{
    using namespace normalise_path_detail;
    while (path.size() > 2 && StartsWithMapped(path, "./"))
    {
        path.remove_prefix(2);
    }
    const bool onCd = StartsWithMapped(path, kCdMusicDir);
    const bool isSave = StartsWithMapped(path, kSavesDir);
    GTA2_ASSERT(!isSave || media.has_value(), "save path %.*s before the engine's start", static_cast<int>(path.size()),
                path.data());
    const std::string_view head = onCd ? kInstalledMusicDir : isSave ? media->Path() : std::string_view{};
    const std::string_view tail = onCd ? path.substr(kCdMusicDir.size()) : path;
    const size_t length = head.size() + tail.size();
    GTA2_ASSERT(length < out.size(), "path of %zu chars past kMaxPath %zu", length, out.size());
    const auto headEnd = std::ranges::copy(head, out.begin()).out;
    const auto tailEnd = std::ranges::transform(tail, headEnd, MapChar).out;
    *tailEnd = '\0';
    return length;
}

// NormalisePath with the media folder of the engine's start.
inline size_t NormalisePath(std::string_view path, std::span<char, kMaxPath> out)
{
    return NormalisePath(path, normalise_path_detail::gMediaDir, out);
}

// Once per process, before the game's thread exists (a later start must pass the same folder). UI thread.
inline void SetMediaDir(const MediaDir& media)
{
    std::optional<MediaDir>& kept = normalise_path_detail::gMediaDir;
    if (kept)
    {
        GTA2_ASSERT(kept->Path() == media.Path(), "media folder changed from %.*s",
                    static_cast<int>(kept->Path().size()), kept->Path().data());
        return;
    }
    kept = media;
}
