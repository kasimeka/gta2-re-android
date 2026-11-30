// The GBH renderer interface (d3ddll.dll) for Android.
//
// The game hands this layer pre-transformed vertices in a 640x480 reference
// space, 8-bit paletted textures and per-draw flags. Each draw becomes
// triangles in a per-frame vertex array, batched while texture and blend mode
// stay the same; the GLES3 renderer (rendering/gl_renderer.cpp) draws the
// batches when the frame is presented. Textures are converted to RGBA once, on register,
// palette change or unlock. No depth buffer: draw order is the game's.
//
// Semantics (flags, palette layout, lighting, tile UV rotation) follow the
// documented behaviour of the original driver interface.
#include "rendering/frame.h"
#include "rendering/gl_renderer.h"
#include <3rdParty/GTA2Hax/d3ddll/d3ddll.hpp>
#include <3rdParty/GTA2Hax/DmaVideo/DmaVideo.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <types.hpp>
#include <utility>
#include <windows.h>

#include "gbh_graphics.hpp"
#include "rendering/content_table.h"
#include "rendering/frame_list.h"
#include "rendering/game_textures.h"
#include "rendering/scene_lights.h"
#include "rendering/texture_pool.h"

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr,bugprone-easily-swappable-parameters):
// the d3ddll interface passes raw pixel, palette, vertex and texture pointers and fixes the signatures
namespace
{
// The game's per-draw flags.
struct DrawFlags
{
    u32 bits;
    [[nodiscard]] constexpr auto Has(u32 flag) const -> bool
    {
        return (bits & flag) != 0;
    }
};
constexpr u32 kFitToTexture = 0x10000;
constexpr u32 kAdditive = 0x200;
constexpr u32 kAlphaBlend = 0x180;
constexpr u32 kLighting = 0x8000;
constexpr u32 kUseVertexDiffuse = 0x2000;
constexpr u32 kTileUVGiven = 0x4000;
// Tiles: quarter turns of the UV mapping, then flips.
constexpr u32 kTileFlipVertical = 0x08;
constexpr u32 kTileFlipHorizontal = 0x10;
constexpr u32 kTileQuarterTurns = 0x60;
// STexture::field_13_flags: the game holds the texture's pixels locked.
constexpr u8 kTextureLocked = 0x01;

// Palettes: the game passes kPaletteColours 32-bit colours stored as a column
// (kPaletteStride DWORDs apart). The 16-bit copy the game can read through
// STexture is kept, and the palette id is stored just before it so textures
// can find the source.
constexpr int kMaxPalettes = 16384;
constexpr int kPaletteColours = 256;
constexpr int kPaletteStride = 64;
constexpr size_t kPaletteIdWords = 2;
// Black that is not colour 0's transparent zero.
constexpr DWORD kNearBlack = 0x10000;
struct Palette
{
    const DWORD* original;
    // The id, then the colours twice.
    std::array<u16, kPaletteIdWords + static_cast<size_t>(2 * kPaletteColours)> block;
    auto Data565() -> u16*
    {
        return block.data() + kPaletteIdWords;
    }
};
static_assert(kPaletteIdWords * sizeof(u16) == sizeof(u32));
// Indexed by the game's palette id; empty while not registered. All zero until used, so it stays in .bss.
std::array<std::optional<Palette>, kMaxPalettes> gPalettes{};

// Channels of the game's 32-bit (A)RGB colours and of the 16-bit RGB565 and RGB555 pixels.
constexpr u32 kChannelMask = 0xFF;
constexpr u32 kChannelMax = 255;
constexpr u32 kRedShift = 16;
constexpr u32 kGreenShift = 8;
constexpr u32 kAlphaMask = 0xFF000000U;
constexpr u32 kWhite = 0xFFFFFFFFU;
constexpr u32 kGreenMask = kChannelMask << kGreenShift;
constexpr u8 kOpaqueAlpha = 255;
constexpr u32 kMax5Bit = 31;
constexpr u32 kMax6Bit = 63;
constexpr u32 kRgb565RedShift = 11;
constexpr u32 kRgb565GreenShift = 5;
constexpr u32 kRgb555RedShift = 10;
constexpr u32 kRgb555GreenShift = 5;
constexpr size_t kRgbaBytes = 4;

constexpr auto Expand5(u32 value) -> u8
{
    return static_cast<u8>((value & kMax5Bit) * kChannelMax / kMax5Bit);
}

auto ToRGB565(u32 rgb) -> u16
{
    const u32 r = (rgb >> kRedShift) & kChannelMask;
    const u32 g = (rgb >> kGreenShift) & kChannelMask;
    const u32 b = rgb & kChannelMask;
    return static_cast<u16>(((r * kMax5Bit / kChannelMax) << kRgb565RedShift) |
                            ((g * kMax6Bit / kChannelMax) << kRgb565GreenShift) | (b * kMax5Bit / kChannelMax));
}

auto PaletteIdOf(const u16* data565) -> std::optional<u32>
{
    if (data565 == nullptr)
    {
        return std::nullopt;
    }
    u32 paletteId = 0;
    memcpy(&paletteId, data565 - kPaletteIdWords, sizeof(paletteId));
    GTA2_ASSERT(paletteId < kMaxPalettes, "palette id %u past kMaxPalettes", paletteId);
    return paletteId;
}

// The game's palette ids are s32; only 0..kMaxPalettes-1 name a slot.
auto PaletteSlot(s32 gameId) -> std::optional<u32>
{
    return gameId >= 0 && gameId < kMaxPalettes ? std::optional(static_cast<u32>(gameId)) : std::nullopt;
}

auto RegisteredPalette(std::optional<u32> palId) -> const Palette*
{
    if (!palId)
    {
        return nullptr;
    }
    GTA2_ASSERT(*palId < kMaxPalettes, "palette id %u past kMaxPalettes", *palId);
    const std::optional<Palette>& palette = gPalettes[*palId];
    return palette ? &*palette : nullptr;
}

// The game's image table holds at most GameTextures::kMaxImages (Frontend's gTableSize_61FF20).
struct Image
{
    STexture* tex;
    TextureId id;
};
std::array<std::optional<Image>, GameTextures::kMaxImages> gImages{};
u32 gImageCount = 0;

// The largest texture converted at once: a front-end image (a paletted one is at most a 256x256 page).
std::array<u8, GameTextures::kMaxTextureBytes> gConvert{};

// Paletted textures point into the style file's 256-pixel-wide pages, so
// every row is 256 bytes apart (the game indexes them as data[row * 256]).
constexpr int kPagePitch = 256;

// The game re-fills some STexture objects many times per frame (the shared
// text texture, digits, car damage) while the renderer draws at present time.
// Textures are therefore content-addressed: each distinct (pixels, size,
// palette) gets its own GPU texture, and STexture::field_1C_ptr holds the
// TextureId matching its current content from when it is registered or unlocked.
// A content texture evicted to make room leaves that id stale; drawing the
// STexture then makes it again from its pixels.
constexpr size_t kContentTableSize = 8192;
static_assert(GameTextures::kMaxContentTextures <= ContentTable<kContentTableSize>::kMaxEntries);
ContentTable<kContentTableSize> gContent;
// The key each content texture's slot is filed under; empty for image slots and free ones.
std::array<std::optional<ContentKey>, GameTextures::Pool::kSlots> gKeyBySlot{};

// STexture::field_1C_ptr carries a TextureId (generation in the high word); null when the texture has none.
static_assert(sizeof(void*) == sizeof(uint64_t));
constexpr unsigned kHighWordShift = 32;
auto TextureIdOf(const STexture& t) -> std::optional<TextureId>
{
    const auto bits = reinterpret_cast<uintptr_t>(t.field_1C_ptr);
    if (bits == 0)
    {
        return std::nullopt;
    }
    return TextureId{.slot = static_cast<uint32_t>(bits), .generation = static_cast<uint32_t>(bits >> kHighWordShift)};
}

void SetTextureId(STexture& t, TextureId textureId)
{
    // generation is never 0, so a set id is never null.
    t.field_1C_ptr =
        reinterpret_cast<void*>(static_cast<uintptr_t>(textureId.generation) << kHighWordShift | textureId.slot);
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace ContentChecks
{
constexpr auto FindsAfterEraseInProbeChain() -> bool
{
    ContentTable<8> table;
    // 1, 9 and 17 share home 1; 2 lands behind them.
    table.Insert({1}, {.slot = 1, .generation = 1});
    table.Insert({9}, {.slot = 2, .generation = 1});
    table.Insert({17}, {.slot = 3, .generation = 1});
    table.Insert({2}, {.slot = 4, .generation = 1});
    table.Erase({9});
    table.Erase({1});
    return !table.Find({1}) && !table.Find({9}) && table.Find({17}) == TextureId{.slot = 3, .generation = 1} &&
           table.Find({2}) == TextureId{.slot = 4, .generation = 1} && table.Count() == 2;
}
static_assert(FindsAfterEraseInProbeChain());

constexpr auto WrapsAroundTheEnd() -> bool
{
    ContentTable<8> table;
    table.Insert({7}, {.slot = 1, .generation = 1});
    table.Insert({15}, {.slot = 2, .generation = 1});
    table.Insert({0}, {.slot = 3, .generation = 1});
    table.Erase({7});
    return table.Find({15}) == TextureId{.slot = 2, .generation = 1} &&
           table.Find({0}) == TextureId{.slot = 3, .generation = 1} && !table.Find({7});
}
static_assert(WrapsAroundTheEnd());
} // namespace ContentChecks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

// FNV-1a, 64-bit.
constexpr uint64_t kFnvOffsetBasis = 1469598103934665603ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;
// Stands in for "no palette" in the content key, outside the palette ids.
constexpr u32 kNoPaletteKey = 0xFFFFFFFFU;

auto ContentKeyOf(const u8* pix, int w, int h, std::optional<u32> palId) -> ContentKey
{
    uint64_t hash = kFnvOffsetBasis;
    auto mix = [&](uint64_t v) {
        hash ^= v;
        hash *= kFnvPrime;
    };
    mix(static_cast<uint64_t>(w) << kHighWordShift | static_cast<uint32_t>(h));
    mix(palId.value_or(kNoPaletteKey));
    for (int y = 0; y < h; ++y)
    {
        const u8* row = pix + (static_cast<size_t>(y) * kPagePitch);
        for (int x = 0; x < w; ++x)
        {
            mix(row[x]);
        }
    }
    return {hash};
}

auto UploadPaletted(STexture* t) -> std::optional<TextureId>
{
    const int w = t->field_E_width;
    const int h = t->field_10_height;
    const u8* pix = t->field_14_original_pixel_data_ptr;
    const std::optional<u32> palId = PaletteIdOf(t->field_18_pPaltData);
    if ((pix == nullptr) || w <= 0 || h <= 0 || w > kPagePitch)
    {
        return std::nullopt;
    }
    const ContentKey key = ContentKeyOf(pix, w, h, palId);
    if (const std::optional<TextureId> cached = gContent.Find(key))
    {
        GameTextures::MarkUsed(*cached);
        SetTextureId(*t, *cached);
        return cached;
    }

    const TextureSize size{.w = static_cast<u16>(w), .h = static_cast<u16>(h)};
    const std::optional<TextureClass> cls = GameTextures::PalettedClassFor(size);
    GTA2_ASSERT(cls.has_value(), "paletted texture %dx%d larger than a page", w, h);
    const Palette* palette = RegisteredPalette(palId);
    const DWORD* pal = (palette != nullptr) ? palette->original : nullptr;
    for (int y = 0; y < h; ++y)
    {
        const u8* row = pix + (static_cast<size_t>(y) * kPagePitch);
        for (int x = 0; x < w; ++x)
        {
            const u8 idx = row[x];
            const u32 rgb = (pal != nullptr) ? pal[static_cast<ptrdiff_t>(idx * kPaletteStride)] : (idx * 0x010101U);
            u8* texel =
                &gConvert[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * kRgbaBytes];
            texel[0] = (rgb >> kRedShift) & kChannelMask;
            texel[1] = (rgb >> kGreenShift) & kChannelMask;
            texel[2] = rgb & kChannelMask;
            texel[3] = idx == 0 ? 0 : kOpaqueAlpha; // colour 0 of every palette is transparent
        }
    }
    const GameTextures::Pool::Acquired created =
        GameTextures::Create(*cls, size, std::span(gConvert).first(size.Bytes()));
    if (created.evicted)
    {
        if (const std::optional<ContentKey> evictedKey = std::exchange(gKeyBySlot[created.evicted->slot], std::nullopt))
        {
            gContent.Erase(*evictedKey);
        }
    }
    gContent.Insert(key, created.id);
    gKeyBySlot[created.id.slot] = key;
    SetTextureId(*t, created.id);
    return created.id;
}

// 16-bit RGB555 TGA images (front-end backgrounds), stored bottom-up.
auto UploadImage(STexture* t, const u8* src) -> TextureId
{
    const int w = t->field_E_width;
    const int h = t->field_10_height;
    const TextureSize size{.w = static_cast<u16>(w), .h = static_cast<u16>(h)};
    GTA2_ASSERT(w > 0 && h > 0 && size.Bytes() <= gConvert.size(), "image %dx%d larger than the screen", w, h);
    const size_t width = size.w;
    const size_t height = size.h;
    for (size_t y = 0; y < height; ++y)
    {
        for (size_t x = 0; x < width; ++x)
        {
            u16 pixel = 0;
            memcpy(&pixel, src + ((y * width + x) * 2), 2);
            u8* texel = &gConvert[((height - 1 - y) * width + x) * kRgbaBytes];
            texel[0] = Expand5(pixel >> kRgb555RedShift);
            texel[1] = Expand5(pixel >> kRgb555GreenShift);
            texel[2] = Expand5(pixel);
            texel[3] = kOpaqueAlpha;
        }
    }
    const TextureId textureId =
        GameTextures::Create(TextureClass::Image, size, std::span(gConvert).first(size.Bytes())).id;
    SetTextureId(*t, textureId);
    return textureId;
}

// Texture records: a style registers one per sprite and remap (30,000+), the front end a few.
constexpr u32 kMaxTextureRecords = 65536;
// All zero until used, so they stay in .bss.
std::array<STexture, kMaxTextureRecords> gTextureRecords{};
std::array<u32, kMaxTextureRecords> gFreeTextureRecords{};
u32 gFreeTextureRecordCount = 0;
u32 gFreshTextureRecords = 0; // records [0, this) have been handed out at least once

// A texture's id is its record's index: unique among live textures.
static_assert(kMaxTextureRecords - 1 <= std::numeric_limits<decltype(STexture::field_0_id)>::max());

auto NewTexture(s32 w, s32 h, BYTE* data) -> STexture*
{
    GTA2_ASSERT(gFreeTextureRecordCount > 0 || gFreshTextureRecords < kMaxTextureRecords,
                "more than kMaxTextureRecords (%u) textures", kMaxTextureRecords);
    const u32 index =
        gFreeTextureRecordCount > 0 ? gFreeTextureRecords[--gFreeTextureRecordCount] : gFreshTextureRecords++;
    STexture* t = &gTextureRecords[index];
    *t = STexture{};
    t->field_0_id = static_cast<u16>(index);
    t->field_E_width = static_cast<u16>(w);
    t->field_10_height = static_cast<u16>(h);
    t->field_14_original_pixel_data_ptr = data;
    return t;
}

void FreeTextureRecord(const STexture* t)
{
    const auto index = static_cast<size_t>(t - gTextureRecords.data());
    GTA2_ASSERT(index < gFreshTextureRecords && gFreeTextureRecordCount < kMaxTextureRecords,
                "texture record %zu not from the pool", index);
    gFreeTextureRecords[gFreeTextureRecordCount++] = static_cast<u32>(index);
}

// Hud.cpp resets the ambient to 1 before drawing the HUD (gbh_SetAmbient): from there on draws are unlit.
enum class Pass : uint8_t
{
    World,
    Hud,
};
constexpr float kHudAmbient = 0.999F;

using SceneLights::Light;
using SceneLights::WorldRect;

Pass gPass = Pass::World;
SceneLights::Rgb gAmbient{.r = 1.0F, .g = 1.0F, .b = 1.0F};
float gLightScale = 1.0F;
// The camera's view of the world (gbh_SetCamera); empty until it has an area.
std::optional<WorldRect> gView;

// Lights a scene holds; it refuses more.
constexpr u32 kMaxSceneLights = 512;
// gbh_AddLight's result: the light's byte offset in the original driver's records of this size.
constexpr s32 kOriginalLightRecordBytes = 0x2C;
// Flag bits 16-17 of the game's lights: only lights of type 1 are drawn.
constexpr u32 kLightTypeMask = 0x30000;
constexpr u32 kLightTypeDrawn = 0x10000;
constexpr u32 kLightLevelMask = 0xFF;
constexpr u32 kLightRadiusShift = 8;

std::array<Light, kMaxSceneLights> gLights{};
u32 gLightCount = 0;

// The light's index in the scene; none when the scene is full.
auto AddSceneLight(const Light& light) -> std::optional<u32>
{
    if (gLightCount >= kMaxSceneLights)
    {
        return std::nullopt;
    }
    gLights[gLightCount] = light;
    return gLightCount++;
}

// A game light as the scene's; none for the types never drawn.
constexpr auto GameLight(const SLight& light) -> std::optional<Light>
{
    if ((light.field_0 & kLightTypeMask) != kLightTypeDrawn)
    {
        return std::nullopt;
    }
    return Light{.x = light.field_4_x,
                 .y = light.field_8_y,
                 .z = light.field_C_z,
                 .radius =
                     SceneLights::RadiusFromSteps((light.field_0 >> kLightRadiusShift) & SceneLights::kMaxRadiusSteps),
                 .colour = SceneLights::ColourAt(light.field_10_colour, light.field_0 & kLightLevelMask),
                 .shape = SceneLights::Point{},
                 .ceiling = std::nullopt};
}

// The frame's lights, at most kMaxGlLights: per-pixel cost grows with them.
struct SelectedLights
{
    std::array<Light, kMaxGlLights> lights;
    size_t count{};
};

// The lights reaching the view, nearest its centre first when there are too many; with no view, every light.
constexpr auto SelectLights(std::span<const Light> lights, std::optional<WorldRect> view) -> SelectedLights
{
    GTA2_ASSERT(lights.size() <= kMaxSceneLights, "%zu lights past kMaxSceneLights", lights.size());
    struct Candidate
    {
        float score;
        u32 index;
    };
    std::array<Candidate, kMaxSceneLights> candidates{};
    size_t total = 0;
    const float cx = view ? 0.5F * (view->minX + view->maxX) : 0.0F;
    const float cy = view ? 0.5F * (view->minY + view->maxY) : 0.0F;
    for (u32 i = 0; i < lights.size(); ++i)
    {
        const Light& light = lights[i];
        if (view && !view->Reaches(light.x, light.y, light.radius))
        {
            continue;
        }
        // Nearest to view centre first: stable ordering, so lights do not pop in/out frame to frame.
        const float dx = light.x - cx;
        const float dy = light.y - cy;
        candidates[total++] = {.score = -((dx * dx) + (dy * dy)), .index = i};
    }
    const size_t n = std::min<size_t>(total, kMaxGlLights);
    if (total > n)
    {
        std::partial_sort(candidates.begin(), candidates.begin() + n, candidates.begin() + total,
                          [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
    }
    SelectedLights out{.lights = {}, .count = n};
    for (size_t k = 0; k < n; ++k)
    {
        out.lights[k] = lights[candidates[k].index];
    }
    return out;
}

namespace LightChecks
{
constexpr auto At(float x, float y) -> Light
{
    return {.x = x,
            .y = y,
            .z = 0,
            .radius = 1,
            .colour = {.r = 1, .g = 1, .b = 1},
            .shape = SceneLights::Point{},
            .ceiling = std::nullopt};
}

constexpr auto DropsLightsOutsideTheView() -> bool
{
    const std::array<Light, 2> lights{At(5, 5), At(30, 5)};
    const SelectedLights selected = SelectLights(lights, WorldRect{.minX = 0, .minY = 0, .maxX = 10, .maxY = 10});
    return selected.count == 1 && selected.lights[0] == lights[0] && SelectLights(lights, std::nullopt).count == 2;
}
static_assert(DropsLightsOutsideTheView());

constexpr auto KeepsTheNearestWhenTooMany() -> bool
{
    std::array<Light, kMaxGlLights + 1> lights{};
    for (size_t i = 0; i < lights.size(); ++i)
    {
        lights[i] = At(static_cast<float>(lights.size() - i), 0);
    }
    const SelectedLights selected =
        SelectLights(lights, WorldRect{.minX = -100, .minY = -100, .maxX = 100, .maxY = 100});
    return selected.count == kMaxGlLights &&
           std::ranges::none_of(std::span(selected.lights).first(selected.count),
                                [&](const Light& light) { return light == lights[0]; });
}
static_assert(KeepsTheNearestWhenTooMany());
} // namespace LightChecks

// A lit draw passes a block of 8 Verts: the 3 or 4 screen corners, then from kLitWorldOffset each corner's world
// position (the game's gTileVerts_7036D0 and the map renderer's tile vertices).
constexpr size_t kLitVertBlock = 8;
constexpr size_t kLitWorldOffset = 4;
constexpr size_t kMaxDrawCorners = 4;
static_assert(kLitWorldOffset >= kMaxDrawCorners && kLitWorldOffset + kMaxDrawCorners <= kLitVertBlock);
// A draw is a triangle, or a quad drawn as two.
constexpr size_t kMaxDrawVertices = 3 * (kMaxDrawCorners - 2);

auto DrawVerts(DrawFlags flags, const Vert* v, size_t corners) -> std::span<const Vert>
{
    return {v, flags.Has(kLighting) ? kLitVertBlock : corners};
}

// What a draw is lit as, when it is lit.
enum class Surface : uint8_t
{
    Sprite,
    Tile,
};

constexpr auto LitKindOf(Pass pass, DrawFlags flags, Surface surface) -> LitKind
{
    if (pass == Pass::Hud || !flags.Has(kLighting))
    {
        return LitKind::Unlit;
    }
    switch (surface)
    {
    case Surface::Sprite:
        return LitKind::Sprite;
    case Surface::Tile:
        return LitKind::Tile;
    }
    std::unreachable();
}

constexpr auto BlendOf(DrawFlags flags) -> Blend
{
    if (flags.Has(kAdditive))
    {
        return Blend::Additive;
    }
    return flags.Has(kAlphaBlend) ? Blend::Alpha : Blend::Opaque;
}

struct TexSize
{
    float w, h;
};

// The game's ARGB as the frame vertex's R,G,B,A bytes.
constexpr auto RgbaOf(u32 argb) -> u32
{
    return ((argb >> kRedShift) & kChannelMask) | (argb & kGreenMask) | ((argb & kChannelMask) << kRedShift) |
           (argb & kAlphaMask);
}

// An opaque grey from the low byte of the draw's colour.
constexpr auto GreyOf(u32 colour) -> u32
{
    const u32 g = colour & kChannelMask;
    return kAlphaMask | (g << kRedShift) | (g << kGreenShift) | g;
}

// The game's D3D coordinates put pixel centres on whole numbers; GL puts them half a pixel in.
constexpr float kPixelCentre = 0.5F;

// Fit-to-texture corners as fractions of the texture's size.
constexpr std::array<std::array<float, 2>, kMaxDrawCorners> kFitCorners{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
constexpr std::array<std::array<size_t, 3>, 2> kFan{{{0, 1, 2}, {0, 2, 3}}};

// Corner i as a frame vertex. Fit-to-texture draws place every corner from the first, the texture's size apart.
constexpr auto PlanCorner(DrawFlags flags, TexSize tex, std::span<const Vert> v, size_t i, u32 colour, LitKind lit)
    -> FrameVertex
{
    const Vert& src = v[i];
    const bool fit = flags.Has(kFitToTexture);
    const float fitU = kFitCorners[i][0] * tex.w;
    const float fitV = kFitCorners[i][1] * tex.h;
    const float z = fit ? v[0].z : src.z;
    const float u = fit ? fitU : src.u;
    const float texV = fit ? fitV : src.v;
    const u32 diff = flags.Has(kUseVertexDiffuse) ? src.diff : GreyOf(colour);
    // Inside the block: i < kMaxDrawCorners, and lit draws carry kLitVertBlock Verts (asserted by Draw).
    const Vert* world = lit == LitKind::Unlit ? nullptr : &v[i + kLitWorldOffset];
    return {.x = (fit ? v[0].x + fitU : src.x) - kPixelCentre,
            .y = (fit ? v[0].y + fitV : src.y) - kPixelCentre,
            .w = z,
            .u = u / tex.w,
            .v = texV / tex.h,
            .rgba = RgbaOf(diff),
            .wx = (world != nullptr) ? world->x : 0.0F,
            .wy = (world != nullptr) ? world->y : 0.0F,
            .wz = (world != nullptr) ? world->z : 0.0F,
            .lit = lit};
}

// A draw's triangles and blend, from the game's vertices (left as they are).
struct DrawPlan
{
    std::array<FrameVertex, kMaxDrawVertices> verts;
    size_t count;
    Blend blend;
};

constexpr auto PlanDraw(DrawFlags flags, TexSize tex, std::span<const Vert> v, size_t corners, u32 colour, LitKind lit)
    -> DrawPlan
{
    std::array<FrameVertex, kMaxDrawCorners> planned{};
    for (size_t i = 0; i < corners; ++i)
    {
        planned[i] = PlanCorner(flags, tex, v, i, colour, lit);
    }
    DrawPlan plan{.verts = {}, .count = 3 * (corners - 2), .blend = BlendOf(flags)};
    for (size_t triangle = 0; triangle < corners - 2; ++triangle)
    {
        for (size_t corner = 0; corner < 3; ++corner)
        {
            plan.verts[(3 * triangle) + corner] = planned[kFan[triangle][corner]];
        }
    }
    return plan;
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
namespace DrawChecks
{
constexpr std::array<Vert, kLitVertBlock> kQuad{{
    {.x = 10, .y = 20, .z = 2, .w = 0, .diff = 0xFF102030U, .spec = 0, .u = 0, .v = 0},
    {.x = 30, .y = 20, .z = 2, .w = 0, .diff = 0xFF102030U, .spec = 0, .u = 32, .v = 0},
    {.x = 30, .y = 40, .z = 2, .w = 0, .diff = 0xFF102030U, .spec = 0, .u = 32, .v = 32},
    {.x = 10, .y = 40, .z = 2, .w = 0, .diff = 0xFF102030U, .spec = 0, .u = 0, .v = 32},
    {.x = 1, .y = 2, .z = 3, .w = 0, .diff = 0, .spec = 0, .u = 0, .v = 0},
    {.x = 4, .y = 5, .z = 6, .w = 0, .diff = 0, .spec = 0, .u = 0, .v = 0},
    {.x = 7, .y = 8, .z = 9, .w = 0, .diff = 0, .spec = 0, .u = 0, .v = 0},
    {.x = 10, .y = 11, .z = 12, .w = 0, .diff = 0, .spec = 0, .u = 0, .v = 0},
}};

constexpr auto PlansAQuadAsTwoTriangles() -> bool
{
    const DrawPlan plan = PlanDraw({kLighting | kAlphaBlend}, {.w = 64, .h = 64}, kQuad, 4, 0x80, LitKind::Tile);
    const FrameVertex& last = plan.verts[5];
    return plan.count == 6 && plan.blend == Blend::Alpha && last.x == 9.5F && last.y == 39.5F && last.w == 2 &&
           last.u == 0 && last.v == 0.5F && last.rgba == 0xFF808080U && last.wx == 10 && last.wz == 12 &&
           last.lit == LitKind::Tile && plan.verts[2].u == 0.5F && plan.verts[2].v == 0.5F;
}
static_assert(PlansAQuadAsTwoTriangles());

constexpr auto FitsToTextureWithVertexColour() -> bool
{
    const DrawPlan plan =
        PlanDraw({kFitToTexture | kUseVertexDiffuse | kAdditive}, {.w = 16, .h = 8}, kQuad, 3, 0, LitKind::Unlit);
    const FrameVertex& corner = plan.verts[2];
    return plan.count == 3 && plan.blend == Blend::Additive && corner.x == 25.5F && corner.y == 27.5F &&
           corner.u == 1 && corner.v == 1 && corner.rgba == 0xFF302010U && corner.wx == 0 &&
           corner.lit == LitKind::Unlit;
}
static_assert(FitsToTextureWithVertexColour());
} // namespace DrawChecks
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

// Corner i of a tile takes the UV of corner order[i].
using CornerOrder = std::array<u8, 4>;

// a, then b.
constexpr auto Then(CornerOrder a, CornerOrder b) -> CornerOrder
{
    return {a[b[0]], a[b[1]], a[b[2]], a[b[3]]};
}

constexpr CornerOrder kSameCorners{0, 1, 2, 3};
constexpr std::array<CornerOrder, 4> kQuarterTurns{{{0, 1, 2, 3}, {3, 0, 1, 2}, {2, 3, 0, 1}, {1, 2, 3, 0}}};
constexpr CornerOrder kFlipVertical{1, 0, 3, 2};
constexpr CornerOrder kFlipHorizontal{3, 2, 1, 0};

// The tile flag bits, from the lowest flip bit up to the quarter turns.
constexpr u32 kTileOrderShift = 3;
constexpr size_t kTileOrderCount = 16;
static_assert((kTileFlipVertical | kTileFlipHorizontal | kTileQuarterTurns) >> kTileOrderShift == kTileOrderCount - 1);
constexpr u32 kTileQuarterTurnShift = 5;
static_assert(kTileQuarterTurns >> kTileQuarterTurnShift == kQuarterTurns.size() - 1);

constexpr auto TileOrderFor(u32 flags) -> CornerOrder
{
    const CornerOrder turned = kQuarterTurns[(flags & kTileQuarterTurns) >> kTileQuarterTurnShift];
    const CornerOrder flippedV = Then(turned, ((flags & kTileFlipVertical) != 0U) ? kFlipVertical : kSameCorners);
    return Then(flippedV, ((flags & kTileFlipHorizontal) != 0U) ? kFlipHorizontal : kSameCorners);
}

constexpr std::array<CornerOrder, kTileOrderCount> kTileOrders = [] {
    std::array<CornerOrder, kTileOrderCount> orders{};
    for (u32 i = 0; i < kTileOrderCount; ++i)
    {
        orders[i] = TileOrderFor(i << kTileOrderShift);
    }
    return orders;
}();

// A half turn is both flips, as the original driver draws it.
// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
static_assert(kTileOrders[0x40 >> kTileOrderShift] == kTileOrders[0x18 >> kTileOrderShift]);
static_assert(kTileOrders[0x48 >> kTileOrderShift] == kTileOrders[0x10 >> kTileOrderShift]);
static_assert(kTileOrders[0x20 >> kTileOrderShift] == CornerOrder{3, 0, 1, 2});
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

struct TileUV
{
    float u, v;
    constexpr auto operator==(const TileUV&) const -> bool = default;
};
using TileUVs = std::array<TileUV, 4>;

// Without given UVs a tile covers its 64x64 texture, half a texel in.
constexpr float kTileUVLow = 0.5F;
constexpr float kTileUVHigh = 63.4999F;
constexpr TileUVs kDefaultTileUVs{{{.u = kTileUVLow, .v = kTileUVLow},
                                   {.u = kTileUVHigh, .v = kTileUVLow},
                                   {.u = kTileUVHigh, .v = kTileUVHigh},
                                   {.u = kTileUVLow, .v = kTileUVHigh}}};

constexpr auto MapTileUVs(u32 flags, const TileUVs& given) -> TileUVs
{
    const TileUVs& from = ((flags & kTileUVGiven) != 0U) ? given : kDefaultTileUVs;
    const CornerOrder order = kTileOrders[(flags >> kTileOrderShift) % kTileOrderCount];
    return {from[order[0]], from[order[1]], from[order[2]], from[order[3]]};
}
// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
static_assert(MapTileUVs(0x60, kDefaultTileUVs)[0] == kDefaultTileUVs[1]);
static_assert(MapTileUVs(kTileUVGiven | 0x08,
                         {{{.u = 1, .v = 2}, {.u = 3, .v = 4}, {.u = 5, .v = 6}, {.u = 7, .v = 8}}})[0] ==
              TileUV{.u = 3, .v = 4});
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

// The tile's Verts with their UVs mapped; the game's own are left as they are.
constexpr auto MappedTile(u32 flags, std::span<const Vert> given) -> std::array<Vert, kLitVertBlock>
{
    std::array<Vert, kLitVertBlock> out{};
    std::ranges::copy(given, out.begin());
    const TileUVs uvs = MapTileUVs(flags, {{{.u = given[0].u, .v = given[0].v},
                                            {.u = given[1].u, .v = given[1].v},
                                            {.u = given[2].u, .v = given[2].v},
                                            {.u = given[3].u, .v = given[3].v}}});
    for (size_t i = 0; i < uvs.size(); ++i)
    {
        out[i].u = uvs[i].u;
        out[i].v = uvs[i].v;
    }
    return out;
}

void Draw(DrawFlags flags, STexture* tex, std::span<const Vert> v, size_t corners, u32 colour,
          Surface surface = Surface::Sprite)
{
    if (corners < 3 || corners > kMaxDrawCorners || (tex == nullptr) || v[0].z <= 0.0F)
    {
        return;
    }
    const LitKind lit = LitKindOf(gPass, flags, surface);
    GTA2_ASSERT(lit == LitKind::Unlit || v.size() == kLitVertBlock, "lit draw without its world positions (%zu Verts)",
                v.size());
    std::optional<TextureId> texId = TextureIdOf(*tex);
    if ((!texId || !GameTextures::Live(*texId)) && (tex->field_14_original_pixel_data_ptr != nullptr))
    {
        texId = UploadPaletted(tex);
    }
    const TexSize size{.w = static_cast<float>(tex->field_E_width), .h = static_cast<float>(tex->field_10_height)};
    const DrawPlan plan = PlanDraw(flags, size, v, corners, colour, lit);
    gta2_frame_push_triangles(texId, plan.blend, std::span(plan.verts).first(plan.count));
}

void DrawTile(DrawFlags flags, STexture* tex, const Vert* verts, u32 colour)
{
    const std::span<const Vert> given = DrawVerts(flags, verts, 4);
    const std::array<Vert, kLitVertBlock> mapped = MappedTile(flags.bits, given);
    Draw(flags, tex, std::span(mapped).first(given.size()), 4, colour, Surface::Tile);
}

// The game's globals block (gbh_GetGlobals); its cache sizes start at kCacheDefaultsAt.
constexpr size_t kGlobalCount = 64;
constexpr size_t kCacheDefaultsAt = 40;
std::array<u32, kGlobalCount> gGlobals{};
// Rows MakeScreenTable fills at most.
constexpr u32 kScreenTableRows = 1700;
std::array<s32, kScreenTableRows> gScreenTable{};
} // namespace

// Exported interface. Signatures match the game's T_* typedefs exactly
// (gbh_graphics.hpp); exports.cpp checks that at compile time.
extern "C" {

void CC ConvertColourBank(BYTE* /*unused*/)
{
}
auto CC DrawLine(s32 /*unused*/, s32 fromY, s32 /*unused*/, s32 toY, s32 /*unused*/) -> s32
{
    return abs(toY - fromY);
}
void CC SetShadeTableA(s32 /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/)
{
}
auto CC MakeScreenTable(s32 value, s32 step, u32 count) -> s32*
{
    s32* out = gScreenTable.data();
    for (u32 i = 0; i < std::min(count, kScreenTableRows); ++i)
    {
        *out++ = value;
        value += step;
    }
    return out;
}

auto CC gbh_InitDLL(SVideo* /*unused*/) -> u32
{
    static constexpr std::array<u32, 12> kCacheDefaults{10, 62, 62, 88, 1, 0, 110, 126, 126, 40, 10, 0};
    static_assert(kCacheDefaultsAt + kCacheDefaults.size() <= kGlobalCount);
    std::ranges::copy(kCacheDefaults, gGlobals.begin() + kCacheDefaultsAt);
    return 1;
}
auto CC gbh_Init(s32 /*unused*/) -> s32
{
    return 0;
}
void CC gbh_CloseDLL()
{
}
void CC gbh_CloseScreen(SVideo* /*unused*/)
{
}
auto CC gbh_GetGlobals() -> u32*
{
    return gGlobals.data();
}
auto CC gbh_GetUsedCache(s32 /*unused*/) -> s32
{
    return 0;
}
auto CC gbh_SetColourDepth() -> s32
{
    return 1;
}
auto CC gbh_SetCamera(float minX, float minY, float maxX, float maxY) -> s32
{
    gView = maxX > minX && maxY > minY
                ? std::optional{WorldRect{.minX = minX, .minY = minY, .maxX = maxX, .maxY = maxY}}
                : std::nullopt;
    return 0;
}
void CC gbh_SetWindow(float /*unused*/, float /*unused*/, float /*unused*/, float /*unused*/)
{
}
void CC gbh_SetAmbient(float a)
{
    if (a >= kHudAmbient)
    {
        gPass = Pass::Hud;
        gta2_frame_mark_hud_start();
        return;
    }
    gPass = Pass::World;
    gAmbient = {.r = a, .g = a, .b = a};
    gLightScale = 1.0F;
}
void CC gbh_ResetLights()
{
    gLightCount = 0;
}
// cppcheck-suppress constParameterPointer ; the gbh driver interface fixes the signature
auto CC gbh_AddLight(SLight* light) -> s32
{
    const std::optional<u32> index = GameLight(*light).and_then(AddSceneLight);
    return index ? static_cast<s32>(*index) * kOriginalLightRecordBytes : -1;
}

void SyncGlLighting()
{
    const SelectedLights selected = SelectLights(std::span(gLights).first(gLightCount), gView);
    gta2_gl_set_lighting(gAmbient, gLightScale, std::span(selected.lights).first(selected.count));
}

void CC gbh_BeginScene()
{
}
// The scene is complete here and its lights stay as they are until the next scene: one sync per frame.
void CC gbh_EndScene()
{
    SyncGlLighting();
}
void CC gbh_BeginLevel()
{
}
void CC gbh_EndLevel()
{
}

auto CC gbh_RegisterPalette(s32 paletteId, DWORD* data) -> u32
{
    const std::optional<u32> slot = PaletteSlot(paletteId);
    if (!slot)
    {
        return 0;
    }
    DWORD* entry = data;
    for (int i = 0; i < kPaletteColours; ++i, entry += kPaletteStride)
    {
        if (i == 0)
        {
            *entry = 0; // colour 0 is transparent
        }
        else if (*entry == 0)
        {
            *entry = kNearBlack; // keeps other black entries opaque
        }
    }
    Palette& pal = gPalettes[*slot].emplace();
    memcpy(pal.block.data(), &*slot, sizeof(*slot));
    pal.original = data;
    u16* data565 = pal.Data565();
    for (int i = 0; i < kPaletteColours; ++i)
    {
        data565[i] = data565[kPaletteColours + i] = ToRGB565(data[static_cast<ptrdiff_t>(i * kPaletteStride)]);
    }
    return *slot;
}
void CC gbh_FreePalette(s32 paletteId)
{
    if (const std::optional<u32> slot = PaletteSlot(paletteId))
    {
        gPalettes[*slot].reset();
    }
}

auto CC gbh_RegisterTexture(s32 width, s32 height, BYTE* data, s32 palId, char_type /*unused*/) -> STexture*
{
    STexture* t = NewTexture(width, height, data);
    if (const std::optional<u32> slot = PaletteSlot(palId))
    {
        std::optional<Palette>& palette = gPalettes[*slot];
        t->field_12_bPalIsValid = static_cast<u8>(palette.has_value());
        t->field_18_pPaltData = palette ? palette->Data565() : nullptr;
    }
    // Lazy GPU upload on first Draw() so loading 30,000+ style remap textures
    // does not stall or exhaust GLES texture memory on Android.
    return t;
}
void CC gbh_AssignPalette(STexture* t, s32 palId)
{
    const std::optional<u32> slot = PaletteSlot(palId);
    if (!slot)
    {
        return;
    }
    std::optional<Palette>& palette = gPalettes[*slot];
    t->field_18_pPaltData = palette ? palette->Data565() : nullptr;
    t->field_12_bPalIsValid = static_cast<u8>(palette.has_value());
    if ((t->field_13_flags & kTextureLocked) == 0)
    {
        t->field_1C_ptr = nullptr;
    }
}
auto CC gbh_LockTexture(STexture* t) -> STexture*
{
    t->field_8_locked_pixels_ptr = t->field_14_original_pixel_data_ptr;
    t->field_13_flags |= kTextureLocked;
    t->field_6_pal_size = kPaletteColours;
    return t;
}
auto CC gbh_UnlockTexture(STexture* t) -> STexture*
{
    t->field_6_pal_size = 0;
    t->field_8_locked_pixels_ptr = nullptr;
    t->field_13_flags &= static_cast<u8>(~kTextureLocked);
    UploadPaletted(t);
    return t;
}
// cppcheck-suppress constParameterPointer ; the gbh driver interface fixes the signature
void CC gbh_FreeTexture(STexture* t)
{
    // GPU textures are shared by content; they stay cached until evicted (see UploadPaletted).
    FreeTextureRecord(t);
}

auto CC gbh_InitImageTable(s32 size) -> s32
{
    GTA2_ASSERT(size >= 0 && std::cmp_less_equal(size, GameTextures::kMaxImages), "image table of %d past kMaxImages",
                size);
    gImageCount = static_cast<u32>(size);
    return 0;
}
auto CC gbh_FreeImageTable() -> s32
{
    for (std::optional<Image>& image : std::span(gImages).first(gImageCount))
    {
        if (image)
        {
            GameTextures::Release(image->id);
            FreeTextureRecord(image->tex);
            image.reset();
        }
    }
    gImageCount = 0;
    return 0;
}
// SImage is a TGA header followed by the image id and 16-bit pixels.
constexpr u8 kTgaTrueColour = 2;
constexpr u8 kTgaImageBits = 16;
auto CC gbh_LoadImage(SImage* img) -> s32
{
    if ((img == nullptr) || (img->field_1 != 0U) || img->field_2 != kTgaTrueColour || img->field_10 != kTgaImageBits)
    {
        return -2;
    }
    const std::span<std::optional<Image>> images = std::span(gImages).first(gImageCount);
    const auto unused = std::ranges::find_if(images, [](const std::optional<Image>& image) { return !image; });
    if (unused == images.end())
    {
        return -1;
    }
    STexture* t = NewTexture(img->field_C_width, img->field_E_height, nullptr);
    const u8* src = reinterpret_cast<const u8*>(&img->field_12) + img->field_0;
    *unused = Image{.tex = t, .id = UploadImage(t, src)};
    return static_cast<s32>(std::distance(images.begin(), unused));
}
auto CC gbh_BlitImage(s32 index, s32 left, s32 top, s32 right, s32 bottom, s32 x, s32 y) -> s32
{
    if (index < 0 || std::cmp_greater_equal(index, gImageCount))
    {
        return -1;
    }
    const std::optional<Image>& image = gImages[static_cast<u32>(index)];
    if (!image)
    {
        return -1;
    }
    const auto w = static_cast<float>(right - left);
    const auto h = static_cast<float>(bottom - top);
    constexpr size_t kCorners = 4;
    const std::array<float, kCorners> cornerXs = {0, w, w, 0};
    const std::array<float, kCorners> cornerYs = {0, 0, h, h};
    std::array<Vert, kLitVertBlock> v{};
    for (size_t i = 0; i < kCorners; ++i)
    {
        v[i].x = static_cast<float>(x) + cornerXs[i];
        v[i].y = static_cast<float>(y) + cornerYs[i];
        v[i].z = v[i].w = 1.0F;
        v[i].u = static_cast<float>(left) + cornerXs[i];
        v[i].v = static_cast<float>(top) + cornerYs[i];
        v[i].diff = kWhite;
    }
    Draw({kUseVertexDiffuse}, image->tex, v, kCorners, kChannelMax);
    return 0;
}

// cppcheck-suppress constParameterPointer ; the gbh driver interface fixes the signature
void CC gbh_DrawQuad(s32 flags, STexture* t, Vert* v, s32 colour)
{
    const DrawFlags drawFlags{static_cast<u32>(flags)};
    Draw(drawFlags, t, DrawVerts(drawFlags, v, 4), 4, static_cast<u32>(colour));
}
// cppcheck-suppress constParameterPointer ; the gbh driver interface fixes the signature
void CC gbh_DrawTriangle(s32 flags, STexture* t, Vert* v, u8 colour)
{
    const DrawFlags drawFlags{static_cast<u32>(flags)};
    Draw(drawFlags, t, DrawVerts(drawFlags, v, 3), 3, colour);
}
// cppcheck-suppress constParameterPointer ; the gbh driver interface fixes the signature
auto CC gbh_DrawTilePart(u32 flags, STexture* t, Vert* v, s32 colour) -> s32
{
    DrawTile({flags}, t, v, static_cast<u32>(colour));
    return 0;
}
// cppcheck-suppress constParameterPointer ; the gbh driver interface fixes the signature
auto CC gbh_DrawTile(u32 flags, STexture* t, Vert* v, u8 colour) -> s32
{
    DrawTile({flags}, t, v, colour);
    return 0;
}

// Present in the interface but not used by the game in practice.
auto CC gbh_BlitBuffer(s32 /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/)
    -> s32
{
    return 0;
}
void CC gbh_DrawQuadClipped(s32 /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/, s32 /*unused*/)
{
}
auto CC gbh_DrawFlatRect(Vert* /*unused*/, s32 /*unused*/) -> s32
{
    return 0;
}
void CC gbh_Plot(f32 /*unused*/, f32 /*unused*/, s32 /*unused*/, s32 /*unused*/)
{
}
auto CC gbh_PrintBitmap(s32 /*unused*/, s32 /*unused*/) -> s32
{
    return 0;
}
auto CC gbh_Convert16BitGraphic(s32 /*unused*/, u32 /*unused*/, WORD* /*unused*/, s32 /*unused*/) -> u32
{
    return 0;
}
auto CC gbh_ConvertColour(u8 r, u8 g, u8 b) -> u32
{
    return (static_cast<u32>(r) << kRedShift) | (static_cast<u32>(g) << kGreenShift) | b;
}

} // extern "C"

namespace SceneLights
{
void Add(const Light& light)
{
    AddSceneLight(light);
}

void SetAmbient(Rgb ambient, float lightScale)
{
    gPass = Pass::World;
    gAmbient = ambient;
    gLightScale = lightScale;
}
} // namespace SceneLights
// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr,bugprone-easily-swappable-parameters)
