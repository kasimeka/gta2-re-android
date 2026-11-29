#include "rendering/interpolation.h"

#include "Camera.hpp"
#include "Game.hpp"
#include "Player.hpp"
#include "sprite.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>
#include <vector>

extern "C" int32_t gGta2PortInterpolate;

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

std::vector<Pose> sBefore; // each sprite slot's place before the last step
std::vector<size_t> sLive;  // the slots holding a sprite then: only those can be drawn between two steps
std::vector<Saved> sSaved; // what a draw moved, put back after it
bool sValid = false;
Camera* spCamera = nullptr;
CameraPos sCameraBefore{};
Camera* spAppliedCamera = nullptr;
alignas(Camera) unsigned char sCameraBytes[sizeof(Camera)];
unsigned sStepsSinceDraw = 1;
unsigned sTotalSteps = 0;

Sprite* Sprites()
{
    return gSpritePool_703818 ? gSpritePool_703818->field_0_pool.field_4_pool : nullptr;
}

Camera* ViewCamera()
{
    return gGame_0x40_67E008 && gGame_0x40_67E008->field_1C_draw_player ? &gGame_0x40_67E008->field_1C_draw_player->field_14C_view_camera
                                                                         : nullptr;
}

Pose PoseOf(const Sprite& s)
{
    return {s.field_14_xy.x.mValue, s.field_14_xy.y.mValue, s.field_1C_zpos.mValue, s.field_0_rotation.rValue, s.field_20_instance_id};
}

s32 Lerp(s32 from, s32 to, float alpha)
{
    return static_cast<s32>(std::lround(from + static_cast<double>(to - from) * alpha));
}

// The shortest way round, in [-720, 720).
s32 TurnBetween(s32 from, s32 to)
{
    return ((to - from) % kTurn + kTurn + kTurn / 2) % kTurn - kTurn / 2;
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
bool Between(const Pose& before, const Pose& now, float alpha, Pose* pOut)
{
    if (!now.id || now.id != before.id)
    {
        return false;
    }
    const s32 turn = TurnBetween(before.rot, now.rot);
    const s32 drawnTurn = std::abs(turn) > kMaxStepTurn ? 0 : turn;
    const bool moved = now.x != before.x || now.y != before.y || now.z != before.z;
    const bool jumped = std::abs(now.x - before.x) > kMaxStepMove || std::abs(now.y - before.y) > kMaxStepMove ||
                        std::abs(now.z - before.z) > kMaxStepMove;
    if ((!moved && !drawnTurn) || jumped)
    {
        return false;
    }
    const s32 rot = ((now.rot - drawnTurn + Lerp(0, drawnTurn, alpha)) % kTurn + kTurn) % kTurn;
    *pOut = {Lerp(before.x, now.x, alpha), Lerp(before.y, now.y, alpha), Lerp(before.z, now.z, alpha), static_cast<s16>(rot), now.id};
    return true;
}

bool CameraStepped(const CameraPos& before, const CameraPos& now)
{
    return std::abs(now.field_0_x.mValue - before.field_0_x.mValue) <= kMaxCameraStepMove &&
           std::abs(now.field_4_y.mValue - before.field_4_y.mValue) <= kMaxCameraStepMove &&
           std::abs(now.field_8_z.mValue - before.field_8_z.mValue) <= kMaxCameraStepMove;
}
} // namespace

extern "C" {

void gta2_interp_snapshot()
{
    Sprite* sprites = Sprites();
    spCamera = ViewCamera();
    sValid = sprites && spCamera;
    if (!sValid)
    {
        return;
    }
    sBefore.resize(kNumSprites);
    std::transform(sprites, sprites + kNumSprites, sBefore.begin(), PoseOf);
    sLive.clear();
    for (size_t i = 0; i < kNumSprites; ++i)
    {
        if (sBefore[i].id)
        {
            sLive.push_back(i);
        }
    }
    sCameraBefore = spCamera->field_98_cur_pos;
}

void gta2_interp_clear()
{
    sValid = false;
}

void gta2_interp_apply(float alpha)
{
    sSaved.clear();
    spAppliedCamera = nullptr;
    Sprite* sprites = Sprites();
    if (!sValid || !sprites || ViewCamera() != spCamera)
    {
        return;
    }
    for (const size_t i : sLive)
    {
        const Pose now = PoseOf(sprites[i]);
        Pose drawn{};
        if (Between(sBefore[i], now, alpha, &drawn))
        {
            sSaved.push_back({&sprites[i], now});
            SetPose(sprites[i], drawn);
        }
    }

    const CameraPos now = spCamera->field_98_cur_pos;
    if (CameraStepped(sCameraBefore, now))
    {
        std::memcpy(sCameraBytes, static_cast<const void*>(spCamera), sizeof(Camera));
        spAppliedCamera = spCamera;
        spCamera->field_98_cur_pos.field_0_x.mValue = Lerp(sCameraBefore.field_0_x.mValue, now.field_0_x.mValue, alpha);
        spCamera->field_98_cur_pos.field_4_y.mValue = Lerp(sCameraBefore.field_4_y.mValue, now.field_4_y.mValue, alpha);
        spCamera->field_98_cur_pos.field_8_z.mValue = Lerp(sCameraBefore.field_8_z.mValue, now.field_8_z.mValue, alpha);
        spCamera->field_98_cur_pos.field_C_zoom.mValue = Lerp(sCameraBefore.field_C_zoom.mValue, now.field_C_zoom.mValue, alpha);
        spCamera->UpdateBoundaries_435B90();
    }
}

void gta2_interp_restore()
{
    if (spAppliedCamera)
    {
        std::memcpy(static_cast<void*>(spAppliedCamera), sCameraBytes, sizeof(Camera));
        spAppliedCamera = nullptr;
    }
    std::for_each(sSaved.rbegin(), sSaved.rend(), [](const Saved& s) { SetPose(*s.sprite, s.pose); });
    sSaved.clear();
}

unsigned gta2_interp_steps_before_draw()
{
    return gGta2PortInterpolate ? sStepsSinceDraw : 1u;
}

void gta2_interp_count_step()
{
    ++sStepsSinceDraw;
    ++sTotalSteps;
}

unsigned gta2_interp_total_steps()
{
    return sTotalSteps;
}

void gta2_interp_count_draw()
{
    sStepsSinceDraw = 0;
}

} // extern "C"
