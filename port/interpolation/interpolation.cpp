#include "interpolation/interpolation.h"

#include "Camera.hpp"
#include "Game.hpp"
#include "Player.hpp"
#include "sprite.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <type_traits>
#include <types.hpp>

namespace
{
// Fix16 units: one block is 16384. Further than this in one step is a jump (a respawn, a teleport, a sprite slot
// reused): drawn where it is, not swept across the map.
constexpr s32 kMaxStepMove = 2 * 16384;
constexpr s32 kMaxCameraStepMove = 4 * 16384;
// Ang16 units: 1440 a turn. Turning further in one step is a snap round.
constexpr s32 kTurn = 1440;
constexpr s32 kMaxStepTurn = 360;

constexpr size_t kNumSprites = std::extent_v<decltype(decltype(SpritePool::field_0_pool)::field_4_pool)>;

struct Pose
{
    s32 x;
    s32 y;
    s32 z;
    s16 rot;
    s16 id; // 0: no live sprite
};

struct Saved
{
    Sprite* sprite;
    Pose pose;
};

using SpriteSlot = u16;
static_assert(kNumSprites <= std::numeric_limits<SpriteSlot>::max(), "sprite slots fit SpriteSlot");

// Static and all zero, so they sit in .bss; nothing is allocated per step or per draw. Read only while sSnapshot
// holds: each sprite slot's place before the last step, and the slots holding a sprite then (only those can be drawn
// between two steps).
std::array<Pose, kNumSprites> sBefore;
std::array<SpriteSlot, kNumSprites> sLive;
// What a draw moved, put back after it; a subset of the live slots.
std::array<Saved, kNumSprites> sSaved;
size_t sSavedCount = 0;

// The places the last step started from.
struct Snapshot
{
    Camera* camera;
    CameraPos cameraBefore;
    std::span<const SpriteSlot> live; // into sLive
};

// The view camera's bytes before a draw moved it, copied whole: moving it also moves its view bounds.
struct SavedCamera
{
    Camera* camera;
    alignas(Camera) std::array<std::byte, sizeof(Camera)> before;
};
// Putting the bytes back is Camera's own (trivial) assignment; only its empty destructor keeps it from being
// trivially copyable, and no Camera is created or destroyed here.
static_assert(std::is_trivially_copy_assignable_v<Camera>);

std::optional<Snapshot> sSnapshot;
std::optional<SavedCamera> sSavedCamera;
bool sEnabled = true;
unsigned sStepsSinceDraw = 1;
unsigned sTotalSteps = 0;

auto Sprites() -> Sprite*
{
    return (gSpritePool_703818 != nullptr) ? gSpritePool_703818->field_0_pool.field_4_pool : nullptr;
}

auto ViewCamera() -> Camera*
{
    return (gGame_0x40_67E008 != nullptr) && (gGame_0x40_67E008->field_1C_draw_player != nullptr)
               ? &gGame_0x40_67E008->field_1C_draw_player->field_14C_view_camera
               : nullptr;
}

auto PoseOf(const Sprite& s) -> Pose
{
    return {.x = s.field_14_xy.x.mValue,
            .y = s.field_14_xy.y.mValue,
            .z = s.field_1C_zpos.mValue,
            .rot = s.field_0_rotation.rValue,
            .id = s.field_20_instance_id};
}

auto Lerp(s32 from, s32 to, float alpha) -> s32
{
    return static_cast<s32>(std::lround(from + (static_cast<double>(to - from) * alpha)));
}

// The shortest way round, in [-720, 720).
auto TurnBetween(s32 from, s32 to) -> s32
{
    return (((to - from) % kTurn + kTurn + kTurn / 2) % kTurn) - (kTurn / 2);
}

void SetPose(Sprite& s, const Pose& p)
{
    s.field_14_xy.x.mValue = p.x;
    s.field_14_xy.y.mValue = p.y;
    s.field_1C_zpos.mValue = p.z;
    s.field_0_rotation.rValue = p.rot;
    s.InvalidateZColAndBBoxes_59E7B0();
}

// Where a sprite is drawn alpha of the way from its place before the step to its place now; nothing for a sprite
// that did not move, is new in its slot, or jumped.
auto Between(const Pose& before, const Pose& now, float alpha) -> std::optional<Pose>
{
    if ((now.id == 0) || now.id != before.id)
    {
        return std::nullopt;
    }
    const s32 turn = TurnBetween(before.rot, now.rot);
    const s32 drawnTurn = std::abs(turn) > kMaxStepTurn ? 0 : turn;
    const bool moved = now.x != before.x || now.y != before.y || now.z != before.z;
    const bool jumped = std::abs(now.x - before.x) > kMaxStepMove || std::abs(now.y - before.y) > kMaxStepMove ||
                        std::abs(now.z - before.z) > kMaxStepMove;
    if ((!moved && (drawnTurn == 0)) || jumped)
    {
        return std::nullopt;
    }
    const s32 rot = ((now.rot - drawnTurn + Lerp(0, drawnTurn, alpha)) % kTurn + kTurn) % kTurn;
    return Pose{.x = Lerp(before.x, now.x, alpha),
                .y = Lerp(before.y, now.y, alpha),
                .z = Lerp(before.z, now.z, alpha),
                .rot = static_cast<s16>(rot),
                .id = now.id};
}

auto CameraStepped(const CameraPos& before, const CameraPos& now) -> bool
{
    return std::abs(now.field_0_x.mValue - before.field_0_x.mValue) <= kMaxCameraStepMove &&
           std::abs(now.field_4_y.mValue - before.field_4_y.mValue) <= kMaxCameraStepMove &&
           std::abs(now.field_8_z.mValue - before.field_8_z.mValue) <= kMaxCameraStepMove;
}

auto LerpCamera(const CameraPos& before, const CameraPos& now, float alpha) -> CameraPos
{
    CameraPos at = now;
    at.field_0_x.mValue = Lerp(before.field_0_x.mValue, now.field_0_x.mValue, alpha);
    at.field_4_y.mValue = Lerp(before.field_4_y.mValue, now.field_4_y.mValue, alpha);
    at.field_8_z.mValue = Lerp(before.field_8_z.mValue, now.field_8_z.mValue, alpha);
    at.field_C_zoom.mValue = Lerp(before.field_C_zoom.mValue, now.field_C_zoom.mValue, alpha);
    return at;
}

using PortInterp::Plan;
using PortInterp::Resync;
constexpr PortInterp::StepMs kStep33 = *PortInterp::StepMs::Of(33);
static_assert(!PortInterp::StepMs::Of(0));
static_assert(Plan(1000, 1000, kStep33, Resync::IfFarBehind).steps == 1 &&
              Plan(1000, 1000, kStep33, Resync::IfFarBehind).alpha == 0.0F);
static_assert(Plan(1050, 1000, kStep33, Resync::IfFarBehind).steps == 2 &&
              !Plan(1050, 1000, kStep33, Resync::IfFarBehind).restartAt);
static_assert(Plan(1132, 1000, kStep33, Resync::IfFarBehind).steps == PortInterp::kMaxCatchUpSteps);
static_assert(Plan(1132, 1000, kStep33, Resync::IfFarBehind).alpha == 1.0F);
static_assert(Plan(1133, 1000, kStep33, Resync::IfFarBehind).restartAt == 1133U &&
              Plan(1133, 1000, kStep33, Resync::IfFarBehind).steps == 1);
static_assert(Plan(990, 1000, kStep33, Resync::IfFarBehind).steps == 0 &&
              Plan(990, 1000, kStep33, Resync::IfFarBehind).alpha > 0.69F);
static_assert(Plan(990, 1000, kStep33, Resync::Now).restartAt == 990U);
static_assert(Plan(5, 0xFFFFFFF0U, kStep33, Resync::IfFarBehind).steps == 1);
} // namespace

void gta2_interp_snapshot()
{
    sSnapshot.reset();
    Sprite* sprites = Sprites();
    Camera* camera = ViewCamera();
    if ((sprites == nullptr) || (camera == nullptr))
    {
        return;
    }
    std::transform(sprites, sprites + kNumSprites, sBefore.begin(), PoseOf);
    size_t liveCount = 0;
    for (size_t i = 0; i < kNumSprites; ++i)
    {
        if (sBefore[i].id != 0)
        {
            sLive[liveCount++] = static_cast<SpriteSlot>(i);
        }
    }
    sSnapshot =
        Snapshot{.camera = camera, .cameraBefore = camera->field_98_cur_pos, .live = std::span(sLive).first(liveCount)};
}

void gta2_interp_clear()
{
    sSnapshot.reset();
}

void gta2_interp_apply(float alpha)
{
    sSavedCount = 0;
    sSavedCamera.reset();
    Sprite* sprites = Sprites();
    if (!sSnapshot || (sprites == nullptr) || ViewCamera() != sSnapshot->camera)
    {
        return;
    }
    for (const SpriteSlot i : sSnapshot->live)
    {
        const Pose now = PoseOf(sprites[i]);
        if (const std::optional<Pose> drawn = Between(sBefore[i], now, alpha))
        {
            sSaved[sSavedCount++] = {.sprite = &sprites[i], .pose = now};
            SetPose(sprites[i], *drawn);
        }
    }

    Camera& camera = *sSnapshot->camera;
    const CameraPos now = camera.field_98_cur_pos;
    if (CameraStepped(sSnapshot->cameraBefore, now))
    {
        SavedCamera& saved = sSavedCamera.emplace(&camera);
        std::memcpy(saved.before.data(), static_cast<const void*>(&camera), sizeof(Camera));
        camera.field_98_cur_pos = LerpCamera(sSnapshot->cameraBefore, now, alpha);
        camera.UpdateBoundaries_435B90();
    }
}

void gta2_interp_restore()
{
    if (sSavedCamera)
    {
        std::memcpy(static_cast<void*>(sSavedCamera->camera), sSavedCamera->before.data(), sizeof(Camera));
        sSavedCamera.reset();
    }
    GTA2_ASSERT(sSavedCount <= sSaved.size(), "%zu saved poses past the pool's %zu", sSavedCount, sSaved.size());
    std::ranges::for_each(std::span(sSaved).first(sSavedCount) | std::views::reverse,
                          [](const Saved& s) { SetPose(*s.sprite, s.pose); });
    sSavedCount = 0;
}

auto gta2_interp_steps_before_draw() -> unsigned
{
    return sEnabled ? sStepsSinceDraw : 1U;
}

void gta2_interp_count_step()
{
    ++sStepsSinceDraw;
    ++sTotalSteps;
}

auto gta2_interp_total_steps() -> unsigned
{
    return sTotalSteps;
}

void gta2_interp_count_draw()
{
    sStepsSinceDraw = 0;
}

auto PortInterp::Enabled() -> bool
{
    return sEnabled;
}

void PortInterp::SetEnabled(bool on)
{
    sEnabled = on;
}
