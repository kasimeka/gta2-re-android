#include <algorithm>
// The GBH renderer interface (d3ddll.dll) for Android.
//
// The game hands this layer pre-transformed vertices in a 640x480 reference
// space, 8-bit paletted textures and per-draw flags. Each draw becomes
// triangles in a per-frame vertex array, batched while texture and blend mode
// stay the same; the GLES3 renderer (rendering/gl_renderer.cpp) draws the
// batches when the frame is presented. Textures are converted to RGBA once, on register,
// palette change or unlock. No depth buffer: draw order is the game's (D07).
//
// Semantics (flags, palette layout, lighting, tile UV rotation) follow the
// documented behaviour of the original driver interface.
#include "rendering/gl_renderer.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <array>
#include <limits>
#include <optional>
#include <span>
#include <utility>

#include "gbh_graphics.hpp"
#include "rendering/content_table.h"
#include "rendering/frame_list.h"
#include "rendering/game_textures.h"
#include "rendering/scene_lights.h"

namespace
{
// The game's per-draw flags.
struct DrawFlags
{
    u32 bits;
    constexpr bool Has(u32 flag) const { return (bits & flag) != 0; }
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

// Palettes: the game passes kPaletteColours 32-bit colours stored as a column
// (kPaletteStride DWORDs apart). The 16-bit copy the game can read through
// STexture is kept, and the palette id is stored just before it so textures
// can find the source.
constexpr int kMaxPalettes = 16384;
constexpr int kPaletteColours = 256;
constexpr int kPaletteStride = 64;
constexpr size_t kPaletteIdWords = 2;
struct Palette
{
    const DWORD* original;
    // The id, then the colours twice.
    std::array<u16, kPaletteIdWords + 2 * kPaletteColours> block;
    u16* Data565() { return block.data() + kPaletteIdWords; }
};
static_assert(kPaletteIdWords * sizeof(u16) == sizeof(u32));
// Indexed by the game's palette id; empty while not registered. All zero until used, so it stays in .bss.
std::array<std::optional<Palette>, kMaxPalettes> gPalettes{};

u16 ToRGB565(u32 rgb)
{
    const u32 r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
    return static_cast<u16>(((r * 31 / 255) << 11) | ((g * 63 / 255) << 5) | (b * 31 / 255));
}

std::optional<u32> PaletteIdOf(const u16* data565)
{
    if (!data565)
    {
        return std::nullopt;
    }
    u32 id;
    memcpy(&id, data565 - kPaletteIdWords, sizeof(id));
    GTA2_ASSERT(id < kMaxPalettes, "palette id %u past kMaxPalettes", id);
    return id;
}

// The game's palette ids are s32; only 0..kMaxPalettes-1 name a slot.
std::optional<u32> PaletteSlot(s32 id)
{
    return id >= 0 && id < kMaxPalettes ? std::optional(static_cast<u32>(id)) : std::nullopt;
}

const Palette* RegisteredPalette(std::optional<u32> palId)
{
    if (!palId)
    {
        return nullptr;
    }
    GTA2_ASSERT(*palId < kMaxPalettes, "palette id %u past kMaxPalettes", *palId);
    return gPalettes[*palId] ? &*gPalettes[*palId] : nullptr;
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

// STexture::field_1C_ptr carries a TextureId; null when the texture has none.
static_assert(sizeof(void*) == sizeof(uint64_t));
std::optional<TextureId> TextureIdOf(const STexture& t)
{
    const auto bits = reinterpret_cast<uintptr_t>(t.field_1C_ptr);
    if (bits == 0)
    {
        return std::nullopt;
    }
    return TextureId{static_cast<uint32_t>(bits), static_cast<uint32_t>(bits >> 32)};
}

void SetTextureId(STexture& t, TextureId id)
{
    // generation is never 0, so a set id is never null.
    t.field_1C_ptr = reinterpret_cast<void*>(static_cast<uintptr_t>(id.generation) << 32 | id.slot);
}

namespace ContentChecks
{
constexpr bool FindsAfterEraseInProbeChain()
{
    ContentTable<8> table;
    // 1, 9 and 17 share home 1; 2 lands behind them.
    table.Insert({1}, {1, 1});
    table.Insert({9}, {2, 1});
    table.Insert({17}, {3, 1});
    table.Insert({2}, {4, 1});
    table.Erase({9});
    table.Erase({1});
    return !table.Find({1}) && !table.Find({9}) && table.Find({17}) == TextureId{3, 1} &&
           table.Find({2}) == TextureId{4, 1} && table.Count() == 2;
}
static_assert(FindsAfterEraseInProbeChain());

constexpr bool WrapsAroundTheEnd()
{
    ContentTable<8> table;
    table.Insert({7}, {1, 1});
    table.Insert({15}, {2, 1});
    table.Insert({0}, {3, 1});
    table.Erase({7});
    return table.Find({15}) == TextureId{2, 1} && table.Find({0}) == TextureId{3, 1} && !table.Find({7});
}
static_assert(WrapsAroundTheEnd());
} // namespace ContentChecks

ContentKey ContentKeyOf(const u8* pix, int w, int h, std::optional<u32> palId)
{
    uint64_t hash = 1469598103934665603ull;
    auto mix = [&](uint64_t v) {
        hash ^= v;
        hash *= 1099511628211ull;
    };
    mix(static_cast<uint64_t>(w) << 32 | static_cast<uint32_t>(h));
    mix(palId.value_or(0xFFFFFFFFu));
    for (int y = 0; y < h; ++y)
    {
        const u8* row = pix + static_cast<size_t>(y) * kPagePitch;
        for (int x = 0; x < w; ++x)
        {
            mix(row[x]);
        }
    }
    return {hash};
}

std::optional<TextureId> UploadPaletted(STexture* t)
{
    const int w = t->field_E_width, h = t->field_10_height;
    const u8* pix = t->field_14_original_pixel_data_ptr;
    const std::optional<u32> palId = PaletteIdOf(t->field_18_pPaltData);
    if (!pix || w <= 0 || h <= 0 || w > kPagePitch)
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

    const TextureSize size{static_cast<u16>(w), static_cast<u16>(h)};
    const std::optional<TextureClass> cls = GameTextures::PalettedClassFor(size);
    GTA2_ASSERT(cls.has_value(), "paletted texture %dx%d larger than a page", w, h);
    const Palette* palette = RegisteredPalette(palId);
    const DWORD* pal = palette ? palette->original : nullptr;
    for (int y = 0; y < h; ++y)
    {
        const u8* row = pix + static_cast<size_t>(y) * kPagePitch;
        for (int x = 0; x < w; ++x)
        {
            const u8 idx = row[x];
            const u32 rgb = pal ? pal[idx * kPaletteStride] : (idx * 0x010101u);
            u8* o = &gConvert[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4];
            o[0] = (rgb >> 16) & 0xFF;
            o[1] = (rgb >> 8) & 0xFF;
            o[2] = rgb & 0xFF;
            o[3] = idx == 0 ? 0 : 255; // colour 0 of every palette is transparent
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
TextureId UploadImage(STexture* t, const u8* src)
{
    const int w = t->field_E_width, h = t->field_10_height;
    const TextureSize size{static_cast<u16>(w), static_cast<u16>(h)};
    GTA2_ASSERT(w > 0 && h > 0 && size.Bytes() <= gConvert.size(), "image %dx%d larger than the screen", w, h);
    const size_t width = size.w, height = size.h;
    for (size_t y = 0; y < height; ++y)
    {
        for (size_t x = 0; x < width; ++x)
        {
            u16 p;
            memcpy(&p, src + (y * width + x) * 2, 2);
            u8* o = &gConvert[((height - 1 - y) * width + x) * 4];
            o[0] = static_cast<u8>(((p >> 10) & 31) * 255 / 31);
            o[1] = static_cast<u8>(((p >> 5) & 31) * 255 / 31);
            o[2] = static_cast<u8>((p & 31) * 255 / 31);
            o[3] = 255;
        }
    }
    const TextureId id = GameTextures::Create(TextureClass::Image, size, std::span(gConvert).first(size.Bytes())).id;
    SetTextureId(*t, id);
    return id;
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

STexture* NewTexture(s32 w, s32 h, BYTE* data)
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

void FreeTextureRecord(STexture* t)
{
    const auto index = static_cast<size_t>(t - gTextureRecords.data());
    GTA2_ASSERT(index < gFreshTextureRecords && gFreeTextureRecordCount < kMaxTextureRecords,
                "texture record %zu not from the pool", index);
    gFreeTextureRecords[gFreeTextureRecordCount++] = static_cast<u32>(index);
}

// Hud.cpp resets the ambient to 1 before drawing the HUD (gbh_SetAmbient): from there on draws are unlit.
enum class Pass
{
    World,
    Hud,
};
constexpr float kHudAmbient = 0.999f;

using SceneLights::Light;
using SceneLights::WorldRect;

Pass gPass = Pass::World;
SceneLights::Rgb gAmbient{1.0f, 1.0f, 1.0f};
float gLightScale = 1.0f;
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
std::optional<u32> AddSceneLight(const Light& light)
{
    if (gLightCount >= kMaxSceneLights)
    {
        return std::nullopt;
    }
    gLights[gLightCount] = light;
    return gLightCount++;
}

// A game light as the scene's; none for the types never drawn.
constexpr std::optional<Light> GameLight(const SLight& l)
{
    if ((l.field_0 & kLightTypeMask) != kLightTypeDrawn)
    {
        return std::nullopt;
    }
    return Light{l.field_4_x,
                 l.field_8_y,
                 l.field_C_z,
                 SceneLights::RadiusFromSteps((l.field_0 >> kLightRadiusShift) & SceneLights::kMaxRadiusSteps),
                 SceneLights::ColourAt(l.field_10_colour, l.field_0 & kLightLevelMask),
                 SceneLights::Point{},
                 std::nullopt};
}

// The frame's lights, at most kMaxGlLights: per-pixel cost grows with them.
struct SelectedLights
{
    std::array<Light, kMaxGlLights> lights;
    size_t count;
};

// The lights reaching the view, nearest its centre first when there are too many; with no view, every light.
constexpr SelectedLights SelectLights(std::span<const Light> lights, std::optional<WorldRect> view)
{
    GTA2_ASSERT(lights.size() <= kMaxSceneLights, "%zu lights past kMaxSceneLights", lights.size());
    struct Candidate
    {
        float score;
        u32 index;
    };
    std::array<Candidate, kMaxSceneLights> candidates{};
    size_t total = 0;
    const float cx = view ? 0.5f * (view->minX + view->maxX) : 0.0f;
    const float cy = view ? 0.5f * (view->minY + view->maxY) : 0.0f;
    for (u32 i = 0; i < lights.size(); ++i)
    {
        const Light& l = lights[i];
        if (view && !view->Reaches(l.x, l.y, l.radius))
        {
            continue;
        }
        // Nearest to view centre first: stable ordering, so lights do not pop in/out frame to frame.
        const float dx = l.x - cx, dy = l.y - cy;
        candidates[total++] = {-(dx * dx + dy * dy), i};
    }
    const size_t n = std::min<size_t>(total, kMaxGlLights);
    if (total > n)
    {
        std::partial_sort(candidates.begin(), candidates.begin() + n, candidates.begin() + total,
                          [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
    }
    SelectedLights out{{}, n};
    for (size_t k = 0; k < n; ++k)
    {
        out.lights[k] = lights[candidates[k].index];
    }
    return out;
}

namespace LightChecks
{
constexpr Light At(float x, float y)
{
    return {x, y, 0, 1, {1, 1, 1}, SceneLights::Point{}, std::nullopt};
}

constexpr bool DropsLightsOutsideTheView()
{
    const std::array<Light, 2> lights{At(5, 5), At(30, 5)};
    const SelectedLights s = SelectLights(lights, WorldRect{0, 0, 10, 10});
    return s.count == 1 && s.lights[0] == lights[0] && SelectLights(lights, std::nullopt).count == 2;
}
static_assert(DropsLightsOutsideTheView());

constexpr bool KeepsTheNearestWhenTooMany()
{
    std::array<Light, kMaxGlLights + 1> lights{};
    for (size_t i = 0; i < lights.size(); ++i)
    {
        lights[i] = At(static_cast<float>(lights.size() - i), 0);
    }
    const SelectedLights s = SelectLights(lights, WorldRect{-100, -100, 100, 100});
    return s.count == kMaxGlLights &&
           std::ranges::none_of(std::span(s.lights).first(s.count), [&](const Light& l) { return l == lights[0]; });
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

std::span<const Vert> DrawVerts(DrawFlags flags, const Vert* v, size_t corners)
{
    return {v, flags.Has(kLighting) ? kLitVertBlock : corners};
}

// What a draw is lit as, when it is lit.
enum class Surface
{
    Sprite,
    Tile,
};

constexpr LitKind LitKindOf(Pass pass, DrawFlags flags, Surface surface)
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

constexpr Blend BlendOf(DrawFlags flags)
{
    return flags.Has(kAdditive) ? Blend::Additive : flags.Has(kAlphaBlend) ? Blend::Alpha : Blend::Opaque;
}

struct TexSize
{
    float w, h;
};

// The game's ARGB as the frame vertex's R,G,B,A bytes.
constexpr u32 RgbaOf(u32 argb)
{
    return ((argb >> 16) & 0xFF) | (argb & 0xFF00) | ((argb & 0xFF) << 16) | (argb & 0xFF000000u);
}

// An opaque grey from the low byte of the draw's colour.
constexpr u32 GreyOf(u32 colour)
{
    const u32 g = colour & 0xFF;
    return 0xFF000000u | (g << 16) | (g << 8) | g;
}

// Fit-to-texture corners as fractions of the texture's size.
constexpr std::array<std::array<float, 2>, kMaxDrawCorners> kFitCorners{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
constexpr std::array<std::array<size_t, 3>, 2> kFan{{{0, 1, 2}, {0, 2, 3}}};

// Corner i as a frame vertex. Fit-to-texture draws place every corner from the first, the texture's size apart.
constexpr FrameVertex PlanCorner(DrawFlags flags, TexSize tex, std::span<const Vert> v, size_t i, u32 colour,
                                 LitKind lit)
{
    const Vert& s = v[i];
    const bool fit = flags.Has(kFitToTexture);
    const float fu = kFitCorners[i][0] * tex.w, fv = kFitCorners[i][1] * tex.h;
    const float z = fit ? v[0].z : s.z;
    const float u = fit ? fu : s.u, vv = fit ? fv : s.v;
    const u32 diff = flags.Has(kUseVertexDiffuse) ? s.diff : GreyOf(colour);
    // Inside the block: i < kMaxDrawCorners, and lit draws carry kLitVertBlock Verts (asserted by Draw).
    const Vert* world = lit == LitKind::Unlit ? nullptr : &v[i + kLitWorldOffset];
    return {(fit ? v[0].x + fu : s.x) - 0.5f,
            (fit ? v[0].y + fv : s.y) - 0.5f,
            z,
            u / tex.w,
            vv / tex.h,
            RgbaOf(diff),
            world ? world->x : 0.0f,
            world ? world->y : 0.0f,
            world ? world->z : 0.0f,
            lit};
}

// A draw's triangles and blend, from the game's vertices (left as they are).
struct DrawPlan
{
    std::array<FrameVertex, kMaxDrawVertices> verts;
    size_t count;
    Blend blend;
};

constexpr DrawPlan PlanDraw(DrawFlags flags, TexSize tex, std::span<const Vert> v, size_t corners, u32 colour,
                            LitKind lit)
{
    std::array<FrameVertex, kMaxDrawCorners> at{};
    for (size_t i = 0; i < corners; ++i)
    {
        at[i] = PlanCorner(flags, tex, v, i, colour, lit);
    }
    DrawPlan plan{{}, 3 * (corners - 2), BlendOf(flags)};
    for (size_t t = 0; t < corners - 2; ++t)
    {
        for (size_t c = 0; c < 3; ++c)
        {
            plan.verts[3 * t + c] = at[kFan[t][c]];
        }
    }
    return plan;
}

namespace DrawChecks
{
constexpr std::array<Vert, kLitVertBlock> kQuad{{
    {10, 20, 2, 0, 0xFF102030u, 0, 0, 0},
    {30, 20, 2, 0, 0xFF102030u, 0, 32, 0},
    {30, 40, 2, 0, 0xFF102030u, 0, 32, 32},
    {10, 40, 2, 0, 0xFF102030u, 0, 0, 32},
    {1, 2, 3, 0, 0, 0, 0, 0},
    {4, 5, 6, 0, 0, 0, 0, 0},
    {7, 8, 9, 0, 0, 0, 0, 0},
    {10, 11, 12, 0, 0, 0, 0, 0},
}};

constexpr bool PlansAQuadAsTwoTriangles()
{
    const DrawPlan p = PlanDraw({kLighting | kAlphaBlend}, {64, 64}, kQuad, 4, 0x80, LitKind::Tile);
    const FrameVertex& last = p.verts[5];
    return p.count == 6 && p.blend == Blend::Alpha && last.x == 9.5f && last.y == 39.5f && last.w == 2 &&
           last.u == 0 && last.v == 0.5f && last.rgba == 0xFF808080u && last.wx == 10 && last.wz == 12 && last.lit == LitKind::Tile &&
           p.verts[2].u == 0.5f && p.verts[2].v == 0.5f;
}
static_assert(PlansAQuadAsTwoTriangles());

constexpr bool FitsToTextureWithVertexColour()
{
    const DrawPlan p = PlanDraw({kFitToTexture | kUseVertexDiffuse | kAdditive}, {16, 8}, kQuad, 3, 0, LitKind::Unlit);
    const FrameVertex& c = p.verts[2];
    return p.count == 3 && p.blend == Blend::Additive && c.x == 25.5f && c.y == 27.5f && c.u == 1 && c.v == 1 &&
           c.rgba == 0xFF302010u && c.wx == 0 && c.lit == LitKind::Unlit;
}
static_assert(FitsToTextureWithVertexColour());
} // namespace DrawChecks

// Corner i of a tile takes the UV of corner order[i].
using CornerOrder = std::array<u8, 4>;

// a, then b.
constexpr CornerOrder Then(CornerOrder a, CornerOrder b)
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

constexpr CornerOrder TileOrderFor(u32 flags)
{
    const CornerOrder turned = kQuarterTurns[(flags & kTileQuarterTurns) >> kTileQuarterTurnShift];
    const CornerOrder flippedV = Then(turned, (flags & kTileFlipVertical) ? kFlipVertical : kSameCorners);
    return Then(flippedV, (flags & kTileFlipHorizontal) ? kFlipHorizontal : kSameCorners);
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
static_assert(kTileOrders[0x40 >> kTileOrderShift] == kTileOrders[0x18 >> kTileOrderShift]);
static_assert(kTileOrders[0x48 >> kTileOrderShift] == kTileOrders[0x10 >> kTileOrderShift]);
static_assert(kTileOrders[0x20 >> kTileOrderShift] == CornerOrder{3, 0, 1, 2});

struct TileUV
{
    float u, v;
    constexpr bool operator==(const TileUV&) const = default;
};
using TileUVs = std::array<TileUV, 4>;

// Without given UVs a tile covers its 64x64 texture, half a texel in.
constexpr float kTileUVLow = 0.5f;
constexpr float kTileUVHigh = 63.4999f;
constexpr TileUVs kDefaultTileUVs{{{kTileUVLow, kTileUVLow},
                                   {kTileUVHigh, kTileUVLow},
                                   {kTileUVHigh, kTileUVHigh},
                                   {kTileUVLow, kTileUVHigh}}};

constexpr TileUVs MapTileUVs(u32 flags, const TileUVs& given)
{
    const TileUVs& from = (flags & kTileUVGiven) ? given : kDefaultTileUVs;
    const CornerOrder order = kTileOrders[(flags >> kTileOrderShift) % kTileOrderCount];
    return {from[order[0]], from[order[1]], from[order[2]], from[order[3]]};
}
static_assert(MapTileUVs(0x60, kDefaultTileUVs)[0] == kDefaultTileUVs[1]);
static_assert(MapTileUVs(kTileUVGiven | 0x08, {{{1, 2}, {3, 4}, {5, 6}, {7, 8}}})[0] == TileUV{3, 4});

// The tile's Verts with their UVs mapped; the game's own are left as they are.
constexpr std::array<Vert, kLitVertBlock> MappedTile(u32 flags, std::span<const Vert> given)
{
    std::array<Vert, kLitVertBlock> out{};
    std::ranges::copy(given, out.begin());
    const TileUVs uvs =
        MapTileUVs(flags, {{{given[0].u, given[0].v}, {given[1].u, given[1].v}, {given[2].u, given[2].v},
                            {given[3].u, given[3].v}}});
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
    if (corners < 3 || corners > kMaxDrawCorners || !tex || v[0].z <= 0.0f)
    {
        return;
    }
    const LitKind lit = LitKindOf(gPass, flags, surface);
    GTA2_ASSERT(lit == LitKind::Unlit || v.size() == kLitVertBlock, "lit draw without its world positions (%zu Verts)",
                v.size());
    std::optional<TextureId> texId = TextureIdOf(*tex);
    if ((!texId || !GameTextures::Live(*texId)) && tex->field_14_original_pixel_data_ptr)
    {
        texId = UploadPaletted(tex);
    }
    const TexSize size{static_cast<float>(tex->field_E_width), static_cast<float>(tex->field_10_height)};
    const DrawPlan plan = PlanDraw(flags, size, v, corners, colour, lit);
    gta2_frame_push_triangles(texId, plan.blend, std::span(plan.verts).first(plan.count));
}

void DrawTile(DrawFlags flags, STexture* tex, const Vert* p, u32 colour)
{
    const std::span<const Vert> given = DrawVerts(flags, p, 4);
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

// ---------------------------------------------------------------------------
// Exported interface. Signatures match the game's T_* typedefs exactly
// (gbh_graphics.hpp); exports.cpp checks that at compile time.
extern "C" {

void CC ConvertColourBank(BYTE*)
{
}
s32 CC DrawLine(s32, s32 a2, s32, s32 a4, s32)
{
    return abs(a4 - a2);
}
void CC SetShadeTableA(s32, s32, s32, s32, s32)
{
}
s32* CC MakeScreenTable(s32 value, s32 step, u32 count)
{
    s32* p = gScreenTable.data();
    for (u32 i = 0; i < std::min(count, kScreenTableRows); ++i)
    {
        *p++ = value;
        value += step;
    }
    return p;
}

u32 CC gbh_InitDLL(SVideo*)
{
    static constexpr std::array<u32, 12> kCacheDefaults{10, 62, 62, 88, 1, 0, 110, 126, 126, 40, 10, 0};
    static_assert(kCacheDefaultsAt + kCacheDefaults.size() <= kGlobalCount);
    std::ranges::copy(kCacheDefaults, gGlobals.begin() + kCacheDefaultsAt);
    return 1;
}
s32 CC gbh_Init(s32)
{
    return 0;
}
void CC gbh_CloseDLL()
{
}
void CC gbh_CloseScreen(SVideo*)
{
}
u32* CC gbh_GetGlobals()
{
    return gGlobals.data();
}
s32 CC gbh_GetUsedCache(s32)
{
    return 0;
}
s32 CC gbh_SetColourDepth()
{
    return 1;
}
s32 CC gbh_SetCamera(float minX, float minY, float maxX, float maxY)
{
    gView = maxX > minX && maxY > minY ? std::optional{WorldRect{minX, minY, maxX, maxY}} : std::nullopt;
    return 0;
}
void CC gbh_SetWindow(float, float, float, float)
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
    gAmbient = {a, a, a};
    gLightScale = 1.0f;
}
void CC gbh_ResetLights()
{
    gLightCount = 0;
}
s32 CC gbh_AddLight(SLight* l)
{
    const std::optional<u32> index = GameLight(*l).and_then(AddSceneLight);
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

u32 CC gbh_RegisterPalette(s32 id, DWORD* data)
{
    const std::optional<u32> slot = PaletteSlot(id);
    if (!slot)
    {
        return 0;
    }
    DWORD* p = data;
    for (int i = 0; i < kPaletteColours; ++i, p += kPaletteStride)
    {
        if (i == 0)
        {
            *p = 0; // colour 0 is transparent
        }
        else if (*p == 0)
        {
            *p = 0x10000; // keeps other black entries opaque
        }
    }
    Palette& pal = gPalettes[*slot].emplace();
    memcpy(pal.block.data(), &*slot, sizeof(*slot));
    pal.original = data;
    u16* data565 = pal.Data565();
    for (int i = 0; i < kPaletteColours; ++i)
    {
        data565[i] = data565[kPaletteColours + i] = ToRGB565(data[i * kPaletteStride]);
    }
    return *slot;
}
void CC gbh_FreePalette(s32 id)
{
    if (const std::optional<u32> slot = PaletteSlot(id))
    {
        gPalettes[*slot].reset();
    }
}

STexture* CC gbh_RegisterTexture(s32 width, s32 height, BYTE* data, s32 palId, char_type)
{
    STexture* t = NewTexture(width, height, data);
    if (const std::optional<u32> slot = PaletteSlot(palId))
    {
        t->field_12_bPalIsValid = static_cast<u8>(gPalettes[*slot].has_value());
        t->field_18_pPaltData = gPalettes[*slot] ? gPalettes[*slot]->Data565() : nullptr;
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
    t->field_18_pPaltData = gPalettes[*slot] ? gPalettes[*slot]->Data565() : nullptr;
    t->field_12_bPalIsValid = static_cast<u8>(gPalettes[*slot].has_value());
    if (!(t->field_13_flags & 1))
    {
        t->field_1C_ptr = nullptr;
    }
}
STexture* CC gbh_LockTexture(STexture* t)
{
    t->field_8_locked_pixels_ptr = t->field_14_original_pixel_data_ptr;
    t->field_13_flags |= 1;
    t->field_6_pal_size = 256;
    return t;
}
STexture* CC gbh_UnlockTexture(STexture* t)
{
    t->field_6_pal_size = 0;
    t->field_8_locked_pixels_ptr = nullptr;
    t->field_13_flags &= 0xFE;
    UploadPaletted(t);
    return t;
}
void CC gbh_FreeTexture(STexture* t)
{
    // GPU textures are shared by content; they stay cached until evicted (see UploadPaletted).
    FreeTextureRecord(t);
}

s32 CC gbh_InitImageTable(s32 size)
{
    GTA2_ASSERT(size >= 0 && static_cast<u32>(size) <= GameTextures::kMaxImages, "image table of %d past kMaxImages",
                size);
    gImageCount = static_cast<u32>(size);
    return 0;
}
s32 CC gbh_FreeImageTable()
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
s32 CC gbh_LoadImage(SImage* img)
{
    if (!img || img->field_1 || img->field_2 != 2 || img->field_10 != 16)
    {
        return -2;
    }
    for (u32 i = 0; i < gImageCount; ++i)
    {
        if (!gImages[i])
        {
            STexture* t = NewTexture(img->field_C_width, img->field_E_height, nullptr);
            const u8* src = reinterpret_cast<const u8*>(&img->field_12) + img->field_0;
            gImages[i] = Image{t, UploadImage(t, src)};
            return static_cast<s32>(i);
        }
    }
    return -1;
}
s32 CC gbh_BlitImage(s32 index, s32 left, s32 top, s32 right, s32 bottom, s32 x, s32 y)
{
    if (index < 0 || static_cast<u32>(index) >= gImageCount)
    {
        return -1;
    }
    const std::optional<Image>& image = gImages[static_cast<u32>(index)];
    if (!image)
    {
        return -1;
    }
    Vert v[8] = {};
    const float w = static_cast<float>(right - left), h = static_cast<float>(bottom - top);
    const float xs[4] = {0, w, w, 0}, ys[4] = {0, 0, h, h};
    for (int i = 0; i < 4; ++i)
    {
        v[i].x = static_cast<float>(x) + xs[i];
        v[i].y = static_cast<float>(y) + ys[i];
        v[i].z = v[i].w = 1.0f;
        v[i].u = static_cast<float>(left) + xs[i];
        v[i].v = static_cast<float>(top) + ys[i];
        v[i].diff = 0xFFFFFFFF;
    }
    Draw({kUseVertexDiffuse}, image->tex, v, 4, 0xFF);
    return 0;
}

void CC gbh_DrawQuad(s32 flags, STexture* t, Vert* v, s32 colour)
{
    const DrawFlags f{static_cast<u32>(flags)};
    Draw(f, t, DrawVerts(f, v, 4), 4, static_cast<u32>(colour));
}
void CC gbh_DrawTriangle(s32 flags, STexture* t, Vert* v, u8 colour)
{
    const DrawFlags f{static_cast<u32>(flags)};
    Draw(f, t, DrawVerts(f, v, 3), 3, colour);
}
s32 CC gbh_DrawTilePart(u32 flags, STexture* t, Vert* v, s32 colour)
{
    DrawTile({flags}, t, v, static_cast<u32>(colour));
    return 0;
}
s32 CC gbh_DrawTile(u32 flags, STexture* t, Vert* v, u8 colour)
{
    DrawTile({flags}, t, v, colour);
    return 0;
}

// Present in the interface but not used by the game in practice.
s32 CC gbh_BlitBuffer(s32, s32, s32, s32, s32, s32)
{
    return 0;
}
void CC gbh_DrawQuadClipped(s32, s32, s32, s32, s32)
{
}
s32 CC gbh_DrawFlatRect(Vert*, s32)
{
    return 0;
}
void CC gbh_Plot(f32, f32, s32, s32)
{
}
s32 CC gbh_PrintBitmap(s32, s32)
{
    return 0;
}
u32 CC gbh_Convert16BitGraphic(s32, u32, WORD*, s32)
{
    return 0;
}
u32 CC gbh_ConvertColour(u8 r, u8 g, u8 b)
{
    return (static_cast<u32>(r) << 16) | (static_cast<u32>(g) << 8) | b;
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
