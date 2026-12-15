// See smoothing.h. After reG2's port/src/interpolation.cpp (SetOffset, GlideFrom, SlideFrom, SnapshotResim,
// ApplyOffsets, ApplyGlides, ApplySlides, FromPose), on fixed tables, one entry a sprite slot.
#include "mods/reg2-multiplayer/smoothing.h"

#include <windows.h>
#include <types.hpp>
#include "ang16.hpp"
#include "sprite.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>

namespace PortReg2Multiplayer::Smoothing
{
namespace
{
constexpr size_t kSprites = std::extent_v<decltype(decltype(SpritePool::field_0_pool)::field_4_pool)>;
constexpr float kFixOne = 16384.0F;     // a block in Fix16
constexpr s32 kTurn = 1440;             // Ang16's full turn
constexpr s32 kMaxStepMove = 2 * 16384; // further in a step is a jump, drawn where it is
constexpr s32 kMaxStepTurn = 360;
// Steps a late shot takes to slide from the gun to its place: 3 frames at 60 fps
constexpr double kSlideSteps = 1.5;
constexpr size_t kMaxSlides = 128;
constexpr size_t kMaxMeasures = 256;

struct Pose
{
    s32 x, y, z;
    s16 rot;
    s16 id;
};

struct Offset
{
    s16 id = 0;           // the sprite it is for; 0: none
    float dx = 0, dy = 0; // blocks, after the step
    float prevDx = 0, prevDy = 0;
    float rot = 0, prevRot = 0;     // Ang16
    float vx = 0, vy = 0, vrot = 0; // the easing's change a step
    float ease = 0;                 // the time constant in steps of its easing out; 0: held
};

struct Glide
{
    s16 id = 0;           // 0: none
    float dx = 0, dy = 0; // blocks, at its start
    double start = -1;    // the time of its first frame; -1 before it
    double steps = 0;
};

struct Slide
{
    Sprite* sprite;
    const Sprite* from;
    s16 id, fromId;
    float muzzle;
    bool slide;
    double start; // -1 before its first frame
};

std::array<Offset, kSprites> gOffsets{};
std::array<Glide, kSprites> gGlides{};
std::array<Slide, kMaxSlides> gSlides{};
size_t gSlideCount = 0;
std::array<std::array<float, 2>, kMaxMeasures> gMeasures{};
size_t gMeasureCount = 0;

// The corrected game's places at a rollback (SnapshotResim), until the next step
std::array<Pose, kSprites> gResim{};
bool gResimValid = false;
// The game's places before the interpolation feature moved them for the draw (DrawBegin)
std::array<Pose, kSprites> gTrue{};
// What DrawApply moved, to put back (DrawRestore)
std::array<Pose, kSprites> gSaved{};
std::array<uint16_t, kSprites> gSavedSlots{};
std::array<bool, kSprites> gIsSaved{};
size_t gSavedCount = 0;

uint32_t gSteps = 0;
double gDrawTime = 0;

auto Pool() -> std::span<Sprite>
{
    return gSpritePool_703818 != nullptr ? std::span<Sprite>(gSpritePool_703818->field_0_pool.field_4_pool)
                                         : std::span<Sprite>();
}

auto SlotOf(const Sprite* sprite) -> std::optional<size_t>
{
    const std::span<Sprite> pool = Pool();
    if (pool.empty() || sprite < pool.data() || sprite >= pool.data() + pool.size())
    {
        return std::nullopt;
    }
    return static_cast<size_t>(sprite - pool.data());
}

auto PoseOf(const Sprite& sprite) -> Pose
{
    return {.x = sprite.field_14_xy.x.mValue,
            .y = sprite.field_14_xy.y.mValue,
            .z = sprite.field_1C_zpos.mValue,
            .rot = sprite.field_0_rotation.rValue,
            .id = sprite.field_20_instance_id};
}

void SetPose(Sprite& sprite, const Pose& pose)
{
    sprite.field_14_xy.x.mValue = pose.x;
    sprite.field_14_xy.y.mValue = pose.y;
    sprite.field_1C_zpos.mValue = pose.z;
    sprite.field_0_rotation.rValue = pose.rot;
    sprite.InvalidateZColAndBBoxes_59E7B0();
}

auto Lerp(s32 from, s32 target, float alpha) -> s32
{
    return static_cast<s32>(std::lround(from + (static_cast<double>(target - from) * alpha)));
}

// The shortest way round, in [-720, 720)
auto TurnBetween(s32 from, s32 target) -> s32
{
    return (((target - from) % kTurn + kTurn + kTurn / 2) % kTurn) - (kTurn / 2);
}

auto NormalTurn(s32 rot) -> s16
{
    return static_cast<s16>(((rot % kTurn) + kTurn) % kTurn);
}

auto ToFix(float blocks) -> s32
{
    return static_cast<s32>(std::lround(blocks * kFixOne));
}

void Save(Sprite& sprite, size_t slot)
{
    if (!gIsSaved.at(slot))
    {
        gIsSaved.at(slot) = true;
        gSaved.at(slot) = PoseOf(sprite);
        gSavedSlots.at(gSavedCount++) = static_cast<uint16_t>(slot);
    }
}

auto IsCarOrPed(const Sprite& sprite) -> bool
{
    return sprite.field_30_sprite_type_enum == sprite_types_enum::car_2 ||
           sprite.field_30_sprite_type_enum == sprite_types_enum::ped_3;
}

// An eased offset a step on: a critically damped spring to none, its drawn motion without a kink at a correction
void Ease(Offset& o)
{
    const float w = 1.0F / o.ease;
    const float e = std::exp(-w);
    const float tx = o.vx + w * o.dx;
    const float ty = o.vy + w * o.dy;
    const float tr = o.vrot + w * o.rot;
    o.dx = (o.dx + tx) * e;
    o.dy = (o.dy + ty) * e;
    o.rot = (o.rot + tr) * e;
    o.vx = (o.vx - w * tx) * e;
    o.vy = (o.vy - w * ty) * e;
    o.vrot = (o.vrot - w * tr) * e;
}

auto Settled(const Offset& o) -> bool
{
    constexpr float kBlock = 1.0F / 1024;
    constexpr float kHalfTurn = 0.5F;
    return std::abs(o.dx) < kBlock && std::abs(o.dy) < kBlock && std::abs(o.vx) < kBlock && std::abs(o.vy) < kBlock &&
           std::abs(o.rot) < kHalfTurn && std::abs(o.vrot) < kHalfTurn;
}

// What is left of a glide at <time>: eased out, fastest at first
auto GlideLeft(const Glide& g, double time) -> float
{
    const double f = g.start < 0 ? 0 : g.steps > 0 ? (time - g.start) / g.steps : 1;
    return f <= 0 ? 1.0F : f >= 1 ? 0.0F : static_cast<float>((1 - f) * (1 - f));
}

// A sprite drawn from the corrected game after a rollback: anything but a car or a ped, whose slot and id may hold
// another object there (reG2's FromPose)
void ApplyResim(std::span<Sprite> pool, float alpha)
{
    for (size_t i = 0; gResimValid && i < pool.size(); i++)
    {
        Sprite& sprite = pool[i];
        const Pose& from = gResim.at(i);
        const Pose& now = gTrue.at(i);
        if (now.id == 0 || IsCarOrPed(sprite) || from.id != now.id || gGlides.at(i).id == now.id)
        {
            continue;
        }
        const bool jumped = std::abs(now.x - from.x) > kMaxStepMove || std::abs(now.y - from.y) > kMaxStepMove ||
                            std::abs(now.z - from.z) > kMaxStepMove ||
                            std::abs(TurnBetween(from.rot, now.rot)) > kMaxStepTurn;
        Save(sprite, i);
        SetPose(sprite, jumped ? now
                               : Pose{.x = Lerp(from.x, now.x, alpha),
                                      .y = Lerp(from.y, now.y, alpha),
                                      .z = Lerp(from.z, now.z, alpha),
                                      .rot = NormalTurn(now.rot - TurnBetween(from.rot, now.rot) +
                                                        Lerp(0, TurnBetween(from.rot, now.rot), alpha)),
                                      .id = now.id});
    }
}

// A gliding sprite is drawn from its glide alone, not between its places before and after the step: its place before
// the correction is in the glide
void UnlerpGliding(std::span<Sprite> pool)
{
    for (size_t i = 0; i < pool.size(); i++)
    {
        if (gGlides.at(i).id != 0 && pool[i].field_20_instance_id == gGlides.at(i).id)
        {
            Save(pool[i], i);
            SetPose(pool[i], gTrue.at(i));
        }
    }
}

void ApplyGlides(std::span<Sprite> pool)
{
    for (size_t i = 0; i < pool.size(); i++)
    {
        Glide& g = gGlides.at(i);
        if (g.id == 0)
        {
            continue;
        }
        if (g.start < 0)
        {
            g.start = gDrawTime;
        }
        const float left = GlideLeft(g, gDrawTime);
        if (pool[i].field_20_instance_id != g.id || left <= 0)
        {
            g = Glide{};
            continue;
        }
        Save(pool[i], i);
        Pose drawn = PoseOf(pool[i]);
        drawn.x += ToFix(g.dx * left);
        drawn.y += ToFix(g.dy * left);
        SetPose(pool[i], drawn);
    }
}

// Each offset sprite drawn off its place, <alpha> of the way from the offset before the step to the one after it
void ApplyOffsets(std::span<Sprite> pool, float alpha)
{
    for (size_t i = 0; i < pool.size(); i++)
    {
        const Offset& o = gOffsets.at(i);
        if (o.id == 0 || pool[i].field_20_instance_id != o.id)
        {
            continue;
        }
        Save(pool[i], i);
        Pose drawn = PoseOf(pool[i]);
        drawn.x += ToFix(o.prevDx + (o.dx - o.prevDx) * alpha);
        drawn.y += ToFix(o.prevDy + (o.dy - o.prevDy) * alpha);
        drawn.rot = NormalTurn(drawn.rot + static_cast<s32>(std::lround(o.prevRot + (o.rot - o.prevRot) * alpha)));
        SetPose(pool[i], drawn);
    }
}

// Each sliding shot between its shooter's drawn gun and its drawn place
void ApplySlides()
{
    size_t kept = 0;
    for (size_t i = 0; i < gSlideCount; i++)
    {
        Slide slide = gSlides.at(i);
        Sprite& sprite = *slide.sprite;
        if (sprite.field_20_instance_id != slide.id || slide.from->field_20_instance_id != slide.fromId ||
            (slide.start >= 0 && gDrawTime - slide.start >= kSlideSteps))
        {
            continue;
        }
        const Sprite& from = *slide.from;
        const float gx =
            from.field_14_xy.x.ToFloat() + slide.muzzle * Ang16::sine_40F500(from.field_0_rotation).ToFloat();
        const float gy =
            from.field_14_xy.y.ToFloat() + slide.muzzle * Ang16::cosine_40F520(from.field_0_rotation).ToFloat();
        const float gz = from.field_1C_zpos.ToFloat();
        const float x = sprite.field_14_xy.x.ToFloat();
        const float y = sprite.field_14_xy.y.ToFloat();
        const float z = sprite.field_1C_zpos.ToFloat();
        const bool first = slide.start < 0;
        if (first)
        {
            slide.start = gDrawTime;
        }
        const float f = slide.slide ? static_cast<float>((gDrawTime - slide.start) / kSlideSteps) : 1.0F;
        if (f < 1.0F)
        {
            if (const auto slot = SlotOf(&sprite))
            {
                Save(sprite, *slot);
            }
            Pose drawn = PoseOf(sprite);
            drawn.x = ToFix(gx + (x - gx) * f);
            drawn.y = ToFix(gy + (y - gy) * f);
            drawn.z = ToFix(gz + (z - gz) * f);
            SetPose(sprite, drawn);
        }
        if (first && gMeasureCount < kMaxMeasures)
        {
            const float dx = sprite.field_14_xy.x.ToFloat() - gx;
            const float dy = sprite.field_14_xy.y.ToFloat() - gy;
            gMeasures.at(gMeasureCount++) = {std::hypot(x - gx, y - gy), std::hypot(dx, dy)};
        }
        gSlides.at(kept++) = slide;
    }
    gSlideCount = kept;
}
} // namespace

void SetOffset(const Sprite* sprite, float dx, float dy, int rot, float ease)
{
    const auto slot = SlotOf(sprite);
    if (!slot)
    {
        return;
    }
    Offset& o = gOffsets.at(*slot);
    if (o.id != sprite->field_20_instance_id)
    {
        o = Offset{.id = sprite->field_20_instance_id, .ease = ease};
    }
    if (ease == 0 || (dx == 0 && dy == 0 && rot == 0))
    {
        o.vx = o.vy = o.vrot = 0;
    }
    o.dx = dx;
    o.dy = dy;
    o.rot = static_cast<float>(rot);
    o.ease = ease;
}

auto OffsetOf(const Sprite* sprite, float* dx, float* dy, int* rot) -> bool
{
    const auto slot = SlotOf(sprite);
    const Offset* o = slot && gOffsets.at(*slot).id == sprite->field_20_instance_id ? &gOffsets.at(*slot) : nullptr;
    *dx = o != nullptr ? o->dx : 0;
    *dy = o != nullptr ? o->dy : 0;
    *rot = o != nullptr ? static_cast<int>(std::lround(o->rot)) : 0;
    return o != nullptr;
}

void GlideFrom(const Sprite* sprite, float dx, float dy, double steps)
{
    const auto slot = SlotOf(sprite);
    if (!slot)
    {
        return;
    }
    Glide& g = gGlides.at(*slot);
    if (g.id == sprite->field_20_instance_id) // still gliding: from where it is drawn now
    {
        const float left = GlideLeft(g, gDrawTime);
        g.dx = g.dx * left + dx;
        g.dy = g.dy * left + dy;
    }
    else
    {
        g = Glide{.id = sprite->field_20_instance_id, .dx = dx, .dy = dy};
    }
    g.start = -1;
    g.steps = steps;
}

auto GlideOffset(const Sprite* sprite, float* dx, float* dy) -> bool
{
    const auto slot = SlotOf(sprite);
    if (!slot || gGlides.at(*slot).id != sprite->field_20_instance_id)
    {
        return false;
    }
    const Glide& g = gGlides.at(*slot);
    const float left = GlideLeft(g, gDrawTime);
    *dx = g.dx * left;
    *dy = g.dy * left;
    return left > 0;
}

void SlideFrom(Sprite* sprite, const Sprite* from, float muzzle, bool slide)
{
    if (sprite != nullptr && from != nullptr && gSlideCount < kMaxSlides)
    {
        gSlides.at(gSlideCount++) =
            Slide{sprite, from, sprite->field_20_instance_id, from->field_20_instance_id, muzzle, slide, -1.0};
    }
}

auto TakeSlideMeasure(float* wouldBe, float* drawn) -> bool
{
    if (gMeasureCount == 0)
    {
        return false;
    }
    gMeasureCount--;
    *wouldBe = gMeasures.at(gMeasureCount)[0];
    *drawn = gMeasures.at(gMeasureCount)[1];
    return true;
}

void SnapshotResim()
{
    const std::span<Sprite> pool = Pool();
    gResimValid = !pool.empty();
    for (size_t i = 0; i < pool.size(); i++)
    {
        gResim.at(i) = PoseOf(pool[i]);
    }
}

void BeforeStep()
{
    gSteps++;
    gResimValid = false;
    for (Offset& o : gOffsets)
    {
        if (o.id == 0)
        {
            continue;
        }
        if ((o.dx == 0 && o.dy == 0 && o.rot == 0) || (o.ease > 0 && Settled(o)))
        {
            o = Offset{};
            continue;
        }
        o.prevDx = o.dx;
        o.prevDy = o.dy;
        o.prevRot = o.rot;
        if (o.ease > 0)
        {
            Ease(o);
        }
    }
}

void DrawBegin()
{
    const std::span<Sprite> pool = Pool();
    for (size_t i = 0; i < pool.size(); i++)
    {
        gTrue.at(i) = PoseOf(pool[i]);
    }
}

void DrawApply(float alpha)
{
    gDrawTime = gSteps + static_cast<double>(alpha);
    const std::span<Sprite> pool = Pool();
    UnlerpGliding(pool);
    ApplyResim(pool, alpha);
    ApplyOffsets(pool, alpha);
    ApplyGlides(pool);
    ApplySlides();
}

void DrawRestore()
{
    const std::span<Sprite> pool = Pool();
    for (size_t n = gSavedCount; n-- > 0;)
    {
        const size_t slot = gSavedSlots.at(n);
        gIsSaved.at(slot) = false;
        if (slot < pool.size())
        {
            SetPose(pool[slot], gSaved.at(slot));
        }
    }
    gSavedCount = 0;
}

void Clear()
{
    gOffsets.fill(Offset{});
    gGlides.fill(Glide{});
    gSlideCount = 0;
    gResimValid = false;
}
} // namespace PortReg2Multiplayer::Smoothing
