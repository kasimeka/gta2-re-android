// reg2client::Game boundary adapter for gta2-re-android's decomp.
// Maps reg2client's LayoutTable, OpsTable, GlobalTable, and FunctionTable to build/src/Source/.
// NOLINTBEGIN: generated boundary glue bridging upstream decomp types to reg2client handles
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#include <windows.h>
#include <types.hpp>

#include "Camera.hpp"
#include "Car.hpp"
#include "CarAI.hpp"
#include "CarChaseTaskTable.hpp"
#include "CarPhysics.hpp"
#include "Char_Pool.hpp"
#include "CollisionSoundQueue.hpp"
#include "CrimeReportQueue.hpp"
#include "DoorPool.hpp"
#include "Draw.hpp"
#include "Explosion.hpp"
#include "Frontend.hpp"
#include "Game.hpp"
#include "GameSession.hpp"
#include "Gang.hpp"
#include "Hud.hpp"
#include "Light.hpp"
#include "LightPool.hpp"
#include "MapRenderer.hpp"
#include "NetPlay.hpp"
#include "NetUi.hpp"
#include "ObjectPool.hpp"
#include "Object_3C_Pool.hpp"
#include "Object_5C.hpp"
#include "Object_8_Pool.hpp"
#include "ParticleManager.hpp"
#include "Ped.hpp"
#include "PedGroup.hpp"
#include "PedRefTable.hpp"
#include "Player.hpp"
#include "Police.hpp"
#include "PublicTransport.hpp"
#include "ScriptManager.hpp"
#include "ScriptThread.hpp"
#include "SpriteGrid.hpp"
#include "TagGame.hpp"
#include "TextTable.hpp"
#include "TextureCache.hpp"
#include "TrafficLights.hpp"
#include "Weapon.hpp"
#include "WeaponManager.hpp"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wkeyword-macro"
#define private public
#include "cSampleManager.hpp"
#include "sound_obj.hpp"
#undef private
#pragma clang diagnostic pop
#include "collide.hpp"
#include "debug.hpp"
#include "gbh_graphics.hpp"
#include "gtx_0x106C.hpp"
#include "map_0x370.hpp"
#include "network_data.hpp"
#include "rng.hpp"
#include "root_sound.hpp"
#include "sprite.hpp"
#include "winmain.hpp"

#include "reg2client/game.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

extern GridCell_Pool* gGridCell_Pool_679204;
extern GridSpriteLink_Pool* gGridSpriteLink_Pool_679200;
extern Light** gLightGrid_6F5400;
extern u8 gNumDummyChars_6787E2;

namespace PortReg2Multiplayer
{
namespace
{

template <class NodeT>
inline auto PoolFreeCount(const NodeT* head, int32_t upTo) -> int32_t
{
    int32_t n = 0;
    for (const NodeT* p = head; p != nullptr && n < upTo; p = p->mpNext)
    {
        ++n;
    }
    return n;
}

using Pool_Car_306 = Pool<Car, 306>;
using Pool_Object_3825 = Pool<Object, 3825>;
using Pool_Particle_4C_500 = Pool<Particle_4C, 500>;
using Pool_Ped_200 = Pool<Ped, 200>;
using Pool_ScriptThread_8 = Pool<ScriptThread, 8>;
using Pool_Weapon_255 = Pool<Weapon, 255>;
using PoolBasic_Char_400 = PoolBasic<Char, 400>;
using PoolBasic_GridCell_6000 = PoolBasic<GridCell, 6000>;
using PoolBasic_GridSpriteLink_4096 = PoolBasic<GridSpriteLink, 4096>;
using PoolBasic_Object_3C_385 = PoolBasic<Object_3C, 385>;
using PoolBasic_Object_8_1101 = PoolBasic<Object_8, 1101>;
using PoolBasic_Sprite_5031 = PoolBasic<Sprite, 5031>;
using PoolBasic_SpriteShape_5031 = PoolBasic<SpriteShape, 5031>;
using PoolBasic_Trailer_10 = PoolBasic<Trailer, 10>;

template <class HostT, class HandleT>
inline auto ToHost(HandleT h) -> HostT*
{
    return static_cast<HostT*>(h.Object());
}

template <class Dst, class Src>
inline auto CastVal(const Src& s) -> Dst
{
    static_assert(sizeof(Dst) == sizeof(Src), "value layout mismatch across reg2client boundary");
    alignas(Dst) unsigned char buf[sizeof(Dst)];
    std::memcpy(buf, &s, sizeof(Dst));
    return *reinterpret_cast<const Dst*>(buf);
}

const reg2client::LayoutTable kLayouts = {
    .ArrowTrace = {.size = static_cast<uint32_t>(sizeof(ArrowTrace)),
                   .mPlayer = static_cast<uint32_t>(offsetof(ArrowTrace, field_C_player)),
                   .mTargetType = static_cast<uint32_t>(offsetof(ArrowTrace, field_10_target_type))},
    .AttachedSprite = {.size = static_cast<uint32_t>(sizeof(AttachedSprite)),
                       .mpSprite = static_cast<uint32_t>(offsetof(AttachedSprite, field_0_pSprite)),
                       .mpNext = static_cast<uint32_t>(offsetof(AttachedSprite, mpNext)),
                       .mOffsetX = static_cast<uint32_t>(offsetof(AttachedSprite, field_8_offset_x)),
                       .mOffsetY = static_cast<uint32_t>(offsetof(AttachedSprite, field_C_offset_y)),
                       .mOffsetRot = static_cast<uint32_t>(offsetof(AttachedSprite, field_10_offset_rot))},
    .AudioEntity = {.size = static_cast<uint32_t>(sizeof(AudioEntity)),
                    .mbUsed = static_cast<uint32_t>(offsetof(AudioEntity, field_0_bUsed)),
                    .mpObj = static_cast<uint32_t>(offsetof(AudioEntity, field_4_pObj))},
    .Camera = {.size = static_cast<uint32_t>(sizeof(Camera)),
               .mPaddedViewBounds = static_cast<uint32_t>(offsetof(Camera, field_20_padded_view_bounds)),
               .mTargetPed = static_cast<uint32_t>(offsetof(Camera, field_34_target_ped)),
               .mTargetCar = static_cast<uint32_t>(offsetof(Camera, field_38_target_car)),
               .mScreenScale = static_cast<uint32_t>(offsetof(Camera, field_60_screen_scale)),
               .mScreenPxWidth = static_cast<uint32_t>(offsetof(Camera, field_68_screen_px_width)),
               .mScreenPxHeight = static_cast<uint32_t>(offsetof(Camera, field_6C_screen_px_height)),
               .mScreenPxCenterX = static_cast<uint32_t>(offsetof(Camera, field_70_screen_px_center_x)),
               .mScreenPxCenterY = static_cast<uint32_t>(offsetof(Camera, field_74_screen_px_center_y)),
               .mViewBounds = static_cast<uint32_t>(offsetof(Camera, field_78_view_bounds)),
               .mPrevPos = static_cast<uint32_t>(offsetof(Camera, field_88_prev_pos)),
               .mCurPos = static_cast<uint32_t>(offsetof(Camera, field_98_cur_pos)),
               .mUiScale = static_cast<uint32_t>(offsetof(Camera, field_A8_ui_scale))},
    .Car = {.size = static_cast<uint32_t>(sizeof(Car)),
            .mAttachments = static_cast<uint32_t>(offsetof(Car, field_0_attachments)),
            .mPassengersList = static_cast<uint32_t>(offsetof(Car, field_4_passengers_list)),
            .mDamagedAreas = static_cast<uint32_t>(offsetof(Car, field_8_damaged_areas)),
            .mpNext = static_cast<uint32_t>(offsetof(Car, mpNext)),
            .mCarSprite = static_cast<uint32_t>(offsetof(Car, field_50_car_sprite)),
            .mDriver = static_cast<uint32_t>(offsetof(Car, field_54_driver)),
            .mPhysics = static_cast<uint32_t>(offsetof(Car, field_58_physics)),
            .mAI = static_cast<uint32_t>(offsetof(Car, field_5C_AI)),
            .mpChaseTask = static_cast<uint32_t>(offsetof(Car, field_60_pChaseTask)),
            .mpTrailer = static_cast<uint32_t>(offsetof(Car, field_64_pTrailer)),
            .mCarId = static_cast<uint32_t>(offsetof(Car, field_6C_car_id)),
            .mExploderPedId = static_cast<uint32_t>(offsetof(Car, field_70_exploder_ped_id)),
            .mDamage = static_cast<uint32_t>(offsetof(Car, field_74_damage)),
            .mFlags = static_cast<uint32_t>(offsetof(Car, field_78_flags)),
            .mCarInfoIdx = static_cast<uint32_t>(offsetof(Car, field_84_car_info_idx)),
            .mDespawnStatus = static_cast<uint32_t>(offsetof(Car, field_88_despawn_status)),
            .mDamageLevel = static_cast<uint32_t>(offsetof(Car, field_8C_damage_level)),
            .mEngineStatus = static_cast<uint32_t>(offsetof(Car, field_9C_engine_status)),
            .mCarKind = static_cast<uint32_t>(offsetof(Car, field_A0_car_kind)),
            .mFlashPhaseCounter = static_cast<uint32_t>(offsetof(Car, field_A5_flash_phase_counter)),
            .mHorn = static_cast<uint32_t>(offsetof(Car, field_A7_horn)),
            .mHornCooldown = static_cast<uint32_t>(offsetof(Car, field_A8_horn_cooldown)),
            .mWreckCountdown = static_cast<uint32_t>(offsetof(Car, field_A9_wreck_countdown)),
            .mLightFlags = static_cast<uint32_t>(offsetof(Car, field_A4_light_flags))},
    .CarAI = {.size = static_cast<uint32_t>(sizeof(CarAI)),
              .mManeuverActive = static_cast<uint32_t>(offsetof(CarAI, field_8_maneuver_active)),
              .mProbeX = static_cast<uint32_t>(offsetof(CarAI, field_9_probe_x)),
              .mProbeY = static_cast<uint32_t>(offsetof(CarAI, field_A_probe_y)),
              .mAngle = static_cast<uint32_t>(offsetof(CarAI, field_10_angle)),
              .mSpeed = static_cast<uint32_t>(offsetof(CarAI, field_14_speed)),
              .mTargetSpeed = static_cast<uint32_t>(offsetof(CarAI, field_18_target_speed)),
              .mAcceleration = static_cast<uint32_t>(offsetof(CarAI, field_1C_acceleration)),
              .mRouteIdx = static_cast<uint32_t>(offsetof(CarAI, field_28_route_idx)),
              .mStoppedTimer = static_cast<uint32_t>(offsetof(CarAI, field_2A_stopped_timer)),
              .mTicksSinceAlloc = static_cast<uint32_t>(offsetof(CarAI, field_2B_ticks_since_alloc)),
              .mYieldTimer = static_cast<uint32_t>(offsetof(CarAI, field_2C_yield_timer)),
              .mArrowStart = static_cast<uint32_t>(offsetof(CarAI, field_2D_arrow_start)),
              .mArrowCur = static_cast<uint32_t>(offsetof(CarAI, field_2E_arrow_cur)),
              .mArrowEnd = static_cast<uint32_t>(offsetof(CarAI, field_2F_arrow_end)),
              .mForcedStopTimer = static_cast<uint32_t>(offsetof(CarAI, field_30_forced_stop_timer)),
              .mJunctionTurnDirection = static_cast<uint32_t>(offsetof(CarAI, field_38_junction_turn_direction)),
              .mSeekingRoad = static_cast<uint32_t>(offsetof(CarAI, field_3C_seeking_road)),
              .mPrevTargetDirection = static_cast<uint32_t>(offsetof(CarAI, field_40_prev_target_direction)),
              .mTargetDirection = static_cast<uint32_t>(offsetof(CarAI, field_44_target_direction)),
              .mProbeDirection = static_cast<uint32_t>(offsetof(CarAI, field_48_probe_direction)),
              .mCurrDirection = static_cast<uint32_t>(offsetof(CarAI, field_4C_curr_direction)),
              .mSeekRoadTurn = static_cast<uint32_t>(offsetof(CarAI, field_50_seek_road_turn)),
              .mAccelCooldown = static_cast<uint32_t>(offsetof(CarAI, field_54_accel_cooldown)),
              .mRoutePos = static_cast<uint32_t>(offsetof(CarAI, field_56_route_pos)),
              .mOffRoadTimer = static_cast<uint32_t>(offsetof(CarAI, field_58_off_road_timer)),
              .mObstacleTimer = static_cast<uint32_t>(offsetof(CarAI, field_5A_obstacle_timer)),
              .mCarInCollision = static_cast<uint32_t>(offsetof(CarAI, field_68_car_in_collision)),
              .mYieldToCar = static_cast<uint32_t>(offsetof(CarAI, field_6C_yield_to_car)),
              .mMaxSpeed = static_cast<uint32_t>(offsetof(CarAI, field_74_max_speed)),
              .mFlags = static_cast<uint32_t>(offsetof(CarAI, field_24_flags)),
              .mBf24 = static_cast<uint32_t>(offsetof(CarAI, field_24_bf))},
    .CarAIPool = {.size = static_cast<uint32_t>(sizeof(CarAIPool))},
    .CarChaseTask = {.size = static_cast<uint32_t>(sizeof(CarChaseTask)),
                     .mInUse = static_cast<uint32_t>(offsetof(CarChaseTask, field_0_in_use)),
                     .mpDriver = static_cast<uint32_t>(offsetof(CarChaseTask, field_4_pDriver))},
    .CarChaseTaskTable = {.size = static_cast<uint32_t>(sizeof(CarChaseTaskTable)),
                          .mEntries = static_cast<uint32_t>(offsetof(CarChaseTaskTable, field_0_entries))},
    .CarManager = {.size = static_cast<uint32_t>(sizeof(CarManager)),
                   .mLightStateA = static_cast<uint32_t>(offsetof(CarManager, field_20_light_state_a)),
                   .mRecycledCars = static_cast<uint32_t>(offsetof(CarManager, field_28_recycled_cars)),
                   .mProtoRecycledCars = static_cast<uint32_t>(offsetof(CarManager, field_40_proto_recycled_cars))},
    .CarPhysics = {.size = static_cast<uint32_t>(sizeof(CarPhysics)),
                   .mVelReadOnly = static_cast<uint32_t>(offsetof(CarPhysics, field_0_vel_read_only)),
                   .mDamagedUntilCycle = static_cast<uint32_t>(offsetof(CarPhysics, field_8_damaged_until_cycle)),
                   .mLastSkidPos = static_cast<uint32_t>(offsetof(CarPhysics, field_10_last_skid_pos)),
                   .mCm1 = static_cast<uint32_t>(offsetof(CarPhysics, field_30_cm1)),
                   .mCp1 = static_cast<uint32_t>(offsetof(CarPhysics, field_38_cp1)),
                   .mLinvel1 = static_cast<uint32_t>(offsetof(CarPhysics, field_40_linvel_1)),
                   .mForceAccum = static_cast<uint32_t>(offsetof(CarPhysics, field_48_force_accum)),
                   .mLinearAccel = static_cast<uint32_t>(offsetof(CarPhysics, field_50_linear_accel)),
                   .mTheta = static_cast<uint32_t>(offsetof(CarPhysics, field_58_theta)),
                   .mGasPedal = static_cast<uint32_t>(offsetof(CarPhysics, field_60_gas_pedal)),
                   .mBrakePressure = static_cast<uint32_t>(offsetof(CarPhysics, field_64_brake_pressure)),
                   .mAirZVel = static_cast<uint32_t>(offsetof(CarPhysics, field_68_air_z_vel)),
                   .mCp3 = static_cast<uint32_t>(offsetof(CarPhysics, field_6C_cp3)),
                   .mZVel = static_cast<uint32_t>(offsetof(CarPhysics, field_70_z_vel)),
                   .mAngVelRad = static_cast<uint32_t>(offsetof(CarPhysics, field_74_ang_vel_rad)),
                   .mPointingAngRad = static_cast<uint32_t>(offsetof(CarPhysics, field_78_pointing_ang_rad)),
                   .mTorqueAccum = static_cast<uint32_t>(offsetof(CarPhysics, field_7C_torque_accum)),
                   .mAngularAccel = static_cast<uint32_t>(offsetof(CarPhysics, field_80_angular_accel)),
                   .mFrontSkid = static_cast<uint32_t>(offsetof(CarPhysics, field_84_front_skid)),
                   .mRearSkid = static_cast<uint32_t>(offsetof(CarPhysics, field_88_rear_skid)),
                   .mState = static_cast<uint32_t>(offsetof(CarPhysics, field_8C_state)),
                   .mTimerSinceLastMove = static_cast<uint32_t>(offsetof(CarPhysics, field_90_timer_since_last_move)),
                   .mIsFootBrakeOn = static_cast<uint32_t>(offsetof(CarPhysics, field_91_is_foot_brake_on)),
                   .mIsHandBrakeOn = static_cast<uint32_t>(offsetof(CarPhysics, field_92_is_hand_brake_on)),
                   .mIsForwardGasOn = static_cast<uint32_t>(offsetof(CarPhysics, field_93_is_forward_gas_on)),
                   .mIsBackwardGasOn = static_cast<uint32_t>(offsetof(CarPhysics, field_94_is_backward_gas_on)),
                   .mIsCoasting = static_cast<uint32_t>(offsetof(CarPhysics, field_95_is_coasting)),
                   .mSurfaceType = static_cast<uint32_t>(offsetof(CarPhysics, field_98_surface_type)),
                   .mBlockSpec = static_cast<uint32_t>(offsetof(CarPhysics, field_9C_block_spec)),
                   .mOilSpinDir = static_cast<uint32_t>(offsetof(CarPhysics, field_A0_oil_spin_dir)),
                   .mOilSpinTimer = static_cast<uint32_t>(offsetof(CarPhysics, field_A4_oil_spin_timer)),
                   .mCurrentSlopeLength = static_cast<uint32_t>(offsetof(CarPhysics, field_A5_current_slope_length)),
                   .mCurrentSlopeLeftTiles =
                       static_cast<uint32_t>(offsetof(CarPhysics, field_A6_current_slope_left_tiles)),
                   .mCurrentTileZ = static_cast<uint32_t>(offsetof(CarPhysics, field_A7_current_tile_z)),
                   .mHandBrakeForce = static_cast<uint32_t>(offsetof(CarPhysics, field_A8_hand_brake_force)),
                   .mCarModel = static_cast<uint32_t>(offsetof(CarPhysics, field_A9_car_model)),
                   .mSbw = static_cast<uint32_t>(offsetof(CarPhysics, field_AA_sbw)),
                   .mTpa = static_cast<uint32_t>(offsetof(CarPhysics, field_AB_tpa)),
                   .mDriveWheelsLockedQ = static_cast<uint32_t>(offsetof(CarPhysics, field_AC_drive_wheels_locked_q)),
                   .mTurnDirection = static_cast<uint32_t>(offsetof(CarPhysics, field_AD_turn_direction))},
    .CarPool = {.size = static_cast<uint32_t>(sizeof(CarPool)),
                .mPool = static_cast<uint32_t>(offsetof(CarPool, field_0_pool))},
    .Char = {.size = static_cast<uint32_t>(sizeof(Char)),
             .mPedState1 = static_cast<uint32_t>(offsetof(Char, field_8_ped_state_1)),
             .mPedState2 = static_cast<uint32_t>(offsetof(Char, field_C_ped_state_2)),
             .mCharState = static_cast<uint32_t>(offsetof(Char, field_10_char_state)),
             .mTargetRotation = static_cast<uint32_t>(offsetof(Char, field_14_target_rotation)),
             .mStateInitPending = static_cast<uint32_t>(offsetof(Char, field_16_state_init_pending)),
             .mVelocity = static_cast<uint32_t>(offsetof(Char, field_38_velocity)),
             .mRunOrJumpSpeed = static_cast<uint32_t>(offsetof(Char, field_3C_run_or_jump_speed)),
             .mRotation = static_cast<uint32_t>(offsetof(Char, field_40_rotation)),
             .mRotationJitter = static_cast<uint32_t>(offsetof(Char, field_42_rotation_jitter)),
             .mTimer = static_cast<uint32_t>(offsetof(Char, field_46_timer)),
             .mLyingOnFloorTimer = static_cast<uint32_t>(offsetof(Char, field_48_lying_on_floor_timer)),
             .mTimeout = static_cast<uint32_t>(offsetof(Char, field_4A_timeout)),
             .mConveyorDx = static_cast<uint32_t>(offsetof(Char, field_4C_conveyor_dx)),
             .mConveyorDy = static_cast<uint32_t>(offsetof(Char, field_50_conveyor_dy)),
             .mJumpScaleCounter = static_cast<uint32_t>(offsetof(Char, field_54_jump_scale_counter)),
             .mAnimationFrame = static_cast<uint32_t>(offsetof(Char, field_68_animation_frame)),
             .mRepulsionTimer = static_cast<uint32_t>(offsetof(Char, field_6A_repulsion_timer)),
             .mAnimationState = static_cast<uint32_t>(offsetof(Char, field_6C_animation_state)),
             .mFrameTimer = static_cast<uint32_t>(offsetof(Char, field_70_frame_timer)),
             .mFrameDelay = static_cast<uint32_t>(offsetof(Char, field_71_frame_delay)),
             .mRepulsionRotation = static_cast<uint32_t>(offsetof(Char, field_74_repulsion_rotation)),
             .mpNext = static_cast<uint32_t>(offsetof(Char, mpNext)),
             .mpPed = static_cast<uint32_t>(offsetof(Char, field_7C_pPed)),
             .mSpritePtr = static_cast<uint32_t>(offsetof(Char, field_80_sprite_ptr)),
             .mTargetCar = static_cast<uint32_t>(offsetof(Char, field_84_target_car)),
             .mObj2c = static_cast<uint32_t>(offsetof(Char, field_88_obj_2c)),
             .mVelocityVector = static_cast<uint32_t>(offsetof(Char, field_98_velocity_vector))},
    .CharPool = {.size = static_cast<uint32_t>(sizeof(CharPool)),
                 .mPool = static_cast<uint32_t>(offsetof(CharPool, field_0_pool))},
    .CollisionSoundQueue = {.size = static_cast<uint32_t>(sizeof(CollisionSoundQueue)),
                            .mCount = static_cast<uint32_t>(offsetof(CollisionSoundQueue, field_C84_count))},
    .CrimeReportQueue = {.size = static_cast<uint32_t>(sizeof(CrimeReportQueue)),
                         .mWriteIdx = static_cast<uint32_t>(offsetof(CrimeReportQueue, field_0_write_idx)),
                         .mReadIdx = static_cast<uint32_t>(offsetof(CrimeReportQueue, field_2_read_idx))},
    .Door = {.size = static_cast<uint32_t>(sizeof(Door)),
             .mPrimaryDoorData = static_cast<uint32_t>(offsetof(Door, field_0_primary_door_data)),
             .mSecondaryDoorData = static_cast<uint32_t>(offsetof(Door, field_4_secondary_door_data))},
    .DoorData = {.size = static_cast<uint32_t>(sizeof(DoorData)),
                 .mX = static_cast<uint32_t>(offsetof(DoorData, field_4_x)),
                 .mY = static_cast<uint32_t>(offsetof(DoorData, field_5_y)),
                 .mZ = static_cast<uint32_t>(offsetof(DoorData, field_6_z))},
    .DoorPool = {.size = static_cast<uint32_t>(sizeof(DoorPool)),
                 .mDoors = static_cast<uint32_t>(offsetof(DoorPool, field_0_doors)),
                 .mCount = static_cast<uint32_t>(offsetof(DoorPool, field_4D0_count))},
    .Explosion = {.size = static_cast<uint32_t>(sizeof(Explosion)),
                  .mType = static_cast<uint32_t>(offsetof(Explosion, field_10_type)),
                  .mpObj2C = static_cast<uint32_t>(offsetof(Explosion, field_14_pObj2C)),
                  .mTimer = static_cast<uint32_t>(offsetof(Explosion, field_1A_timer)),
                  .mOwnerPedId = static_cast<uint32_t>(offsetof(Explosion, field_2C_owner_ped_id))},
    .ExplosionPool = {.size = static_cast<uint32_t>(sizeof(ExplosionPool)),
                      .mExplosions = static_cast<uint32_t>(offsetof(ExplosionPool, field_0_explosions)),
                      .mbUsed = static_cast<uint32_t>(offsetof(ExplosionPool, field_780_bUsed))},
    .ExplosionPool_3D4 = {.size = static_cast<uint32_t>(sizeof(ExplosionPool_3D4)),
                          .mExplosions = static_cast<uint32_t>(offsetof(ExplosionPool_3D4, field_0_explosions)),
                          .mbUsed = static_cast<uint32_t>(offsetof(ExplosionPool_3D4, field_3C0_bUsed))},
    .Frontend = {.size = static_cast<uint32_t>(sizeof(Frontend))},
    .Game = {.size = static_cast<uint32_t>(sizeof(Game)),
             .mGameState = static_cast<uint32_t>(offsetof(Game, field_0_game_state)),
             .mPlayers = static_cast<uint32_t>(offsetof(Game, field_4_players)),
             .mNumPlayers = static_cast<uint32_t>(offsetof(Game, field_23_num_players)),
             .mLocalPlayerIdx = static_cast<uint32_t>(offsetof(Game, field_24_local_player_idx)),
             .mNetworkFrameMs = static_cast<uint32_t>(offsetof(Game, field_34_network_frame_ms)),
             .mLocalPlayer = static_cast<uint32_t>(offsetof(Game, field_38_local_player))},
    .GameSession = {.size = static_cast<uint32_t>(sizeof(GameSession)),
                    .mFragsList = static_cast<uint32_t>(offsetof(GameSession, field_490_frags_list)),
                    .mPointsList = static_cast<uint32_t>(offsetof(GameSession, field_49C_points_list))},
    .Gang = {.size = static_cast<uint32_t>(sizeof(Gang))},
    .GangPool = {.size = static_cast<uint32_t>(sizeof(GangPool)),
                 .mGangList = static_cast<uint32_t>(offsetof(GangPool, field_0_gang_list))},
    .GridCell = {.size = static_cast<uint32_t>(sizeof(GridCell)),
                 .mX = static_cast<uint32_t>(offsetof(GridCell, field_0_x)),
                 .mpSpriteLinks = static_cast<uint32_t>(offsetof(GridCell, field_4_pSpriteLinks)),
                 .mpNext = static_cast<uint32_t>(offsetof(GridCell, mpNext))},
    .GridCell_Pool = {.size = static_cast<uint32_t>(sizeof(GridCell_Pool))},
    .GridSpriteLink = {.size = static_cast<uint32_t>(sizeof(GridSpriteLink)),
                       .mpSprite = static_cast<uint32_t>(offsetof(GridSpriteLink, field_0_pSprite)),
                       .mpNext = static_cast<uint32_t>(offsetof(GridSpriteLink, mpNext))},
    .GridSpriteLink_Pool = {.size = static_cast<uint32_t>(sizeof(GridSpriteLink_Pool))},
    .Hud = {.size = static_cast<uint32_t>(sizeof(Hud)),
            .mArrows = static_cast<uint32_t>(offsetof(Hud, field_1F18_arrows)),
            .mMpMessage = static_cast<uint32_t>(offsetof(Hud, field_12F0_mp_message))},
    .Hud_Arrow = {.size = static_cast<uint32_t>(sizeof(Hud_Arrow)),
                  .mTargets = static_cast<uint32_t>(offsetof(Hud_Arrow, field_18_targets))},
    .Hud_ArrowGangInfo = {.size = static_cast<uint32_t>(sizeof(Hud_ArrowGangInfo)),
                          .mInUse = static_cast<uint32_t>(offsetof(Hud_ArrowGangInfo, field_6_in_use))},
    .Hud_ArrowTargets = {.size = static_cast<uint32_t>(sizeof(Hud_ArrowTargets)),
                         .mArrowSprtIdx = static_cast<uint32_t>(offsetof(Hud_ArrowTargets, field_2C_arrow_sprt_idx)),
                         .mGangInfo = static_cast<uint32_t>(offsetof(Hud_ArrowTargets, field_10_gang_info)),
                         .mPrimaryTarget = static_cast<uint32_t>(offsetof(Hud_ArrowTargets, field_18_primary_target))},
    .Hud_Arrow_7C_Array = {.size = static_cast<uint32_t>(sizeof(Hud_Arrow_7C_Array)),
                           .mArray = static_cast<uint32_t>(offsetof(Hud_Arrow_7C_Array, field_0_array))},
    .Hud_MpMessage = {.size = static_cast<uint32_t>(sizeof(Hud_MpMessage))},
    .Light = {.size = static_cast<uint32_t>(sizeof(Light))},
    .MapRenderer = {.size = static_cast<uint32_t>(sizeof(MapRenderer)),
                    .mAmbient = static_cast<uint32_t>(offsetof(MapRenderer, field_0_ambient)),
                    .mTargetAmbient = static_cast<uint32_t>(offsetof(MapRenderer, field_4_target_ambient)),
                    .mAmbientStep = static_cast<uint32_t>(offsetof(MapRenderer, field_8_ambient_step))},
    .Map_0x370 = {.size = static_cast<uint32_t>(sizeof(Map_0x370)),
                  .mpZoneData = static_cast<uint32_t>(offsetof(Map_0x370, field_328_pZoneData)),
                  .mpZones = static_cast<uint32_t>(offsetof(Map_0x370, field_32C_pZones))},
    .NetPlay = {.size = static_cast<uint32_t>(sizeof(NetPlay)),
                .mbModem = static_cast<uint32_t>(offsetof(NetPlay, field_4_bModem)),
                .mModemNum = static_cast<uint32_t>(offsetof(NetPlay, field_5_modem_num)),
                .mbIsHost = static_cast<uint32_t>(offsetof(NetPlay, field_5CC_bIsHost)),
                .mPlayerIdx = static_cast<uint32_t>(offsetof(NetPlay, field_5D4_player_idx)),
                .mN2 = static_cast<uint32_t>(offsetof(NetPlay, field_758_n2)),
                .mReceiveDisabled = static_cast<uint32_t>(offsetof(NetPlay, field_8F0_receive_disabled)),
                .mTimeDiff = static_cast<uint32_t>(offsetof(NetPlay, field_8F4_time_diff)),
                .mCount = static_cast<uint32_t>(offsetof(NetPlay, field_CB8_count))},
    .NetworkGameSettings = {.size = static_cast<uint32_t>(sizeof(NetworkGameSettings)),
                            .mGameSpeed = static_cast<uint32_t>(offsetof(NetworkGameSettings, field_20190_game_speed)),
                            .mFragLimit = static_cast<uint32_t>(offsetof(NetworkGameSettings, field_20194_frag_limit)),
                            .mGameType = static_cast<uint32_t>(offsetof(NetworkGameSettings, field_20198_game_type)),
                            .mPoliceOn = static_cast<uint32_t>(offsetof(NetworkGameSettings, field_201A0_police_on)),
                            .mGameTimeLimit =
                                static_cast<uint32_t>(offsetof(NetworkGameSettings, field_201A4_game_time_limit))},
    .Network_Game_Session = {.size = static_cast<uint32_t>(sizeof(Network_Game_Session)),
                             .mPlayersCount =
                                 static_cast<uint32_t>(offsetof(Network_Game_Session, field_4_players_count))},
    .Network_PlayerInputs = {.size = static_cast<uint32_t>(sizeof(Network_PlayerInputs)),
                             .mInputs = static_cast<uint32_t>(offsetof(Network_PlayerInputs, field_0_inputs))},
    .Object = {.size = static_cast<uint32_t>(sizeof(Object)),
               .mpNext = static_cast<uint32_t>(offsetof(Object, mpNext)),
               .mSprite = static_cast<uint32_t>(offsetof(Object, field_4_sprite)),
               .mDefinition = static_cast<uint32_t>(offsetof(Object, field_8_definition)),
               .mpAny = static_cast<uint32_t>(offsetof(Object, field_C_pAny)),
               .mObj3c = static_cast<uint32_t>(offsetof(Object, field_10_obj_3c)),
               .mId = static_cast<uint32_t>(offsetof(Object, field_14_id)),
               .mModel = static_cast<uint32_t>(offsetof(Object, field_18_model)),
               .mHasExplosion = static_cast<uint32_t>(offsetof(Object, field_1C_has_explosion)),
               .mPoolListState = static_cast<uint32_t>(offsetof(Object, field_20_pool_list_state)),
               .mRemovalState = static_cast<uint32_t>(offsetof(Object, field_25_removal_state)),
               .mPedRefIdx = static_cast<uint32_t>(offsetof(Object, field_26_ped_ref_idx)),
               .mUnused28 = static_cast<uint32_t>(offsetof(Object, field_28_unused)),
               .mUnused2B = static_cast<uint32_t>(offsetof(Object, field_2B_unused))},
    .Object_TAny = {.size = static_cast<uint32_t>(sizeof(Object::TAny)),
                    .pExplosion = static_cast<uint32_t>(offsetof(Object::TAny, pExplosion)),
                    .o8 = static_cast<uint32_t>(offsetof(Object::TAny, o8))},
    .ObjectDefinition = {.size = static_cast<uint32_t>(sizeof(ObjectDefinition)),
                         .mBehaviorType = static_cast<uint32_t>(offsetof(ObjectDefinition, field_34_behavior_type)),
                         .mCollisionBucketCategory =
                             static_cast<uint32_t>(offsetof(ObjectDefinition, field_40_collision_bucket_category))},
    .ObjectDefinitions = {.size = static_cast<uint32_t>(sizeof(ObjectDefinitions)),
                          .mDefinitionByIdx =
                              static_cast<uint32_t>(offsetof(ObjectDefinitions, field_87F4_definition_by_idx))},
    .Object_3C = {.size = static_cast<uint32_t>(sizeof(Object_3C)),
                  .mAttachedSprites = static_cast<uint32_t>(offsetof(Object_3C, field_0_attached_sprites)),
                  .mAngle = static_cast<uint32_t>(offsetof(Object_3C, field_4_angle)),
                  .mpNext = static_cast<uint32_t>(offsetof(Object_3C, mpNext)),
                  .mSpeed = static_cast<uint32_t>(offsetof(Object_3C, field_C_speed)),
                  .mZSpeed = static_cast<uint32_t>(offsetof(Object_3C, field_10_z_speed)),
                  .mSavedSpeed = static_cast<uint32_t>(offsetof(Object_3C, field_14_saved_speed)),
                  .mFriction = static_cast<uint32_t>(offsetof(Object_3C, field_18_friction)),
                  .mZAccel = static_cast<uint32_t>(offsetof(Object_3C, field_1C_z_accel)),
                  .mNextDefinitionTimer = static_cast<uint32_t>(offsetof(Object_3C, field_28_next_definition_timer)),
                  .mbAirborne = static_cast<uint32_t>(offsetof(Object_3C, field_2A_bAirborne)),
                  .mbOnSlope = static_cast<uint32_t>(offsetof(Object_3C, field_2F_bOnSlope)),
                  .mSpriteCollideMode = static_cast<uint32_t>(offsetof(Object_3C, field_34_sprite_collide_mode))},
    .Object_3C_Pool = {.size = static_cast<uint32_t>(sizeof(Object_3C_Pool))},
    .Object_5C = {.size = static_cast<uint32_t>(sizeof(Object_5C))},
    .Object_8 = {.size = static_cast<uint32_t>(sizeof(Object_8)),
                 .mpNext = static_cast<uint32_t>(offsetof(Object_8, mpNext)),
                 .mTimer = static_cast<uint32_t>(offsetof(Object_8, field_4_timer))},
    .Object_8_Pool = {.size = static_cast<uint32_t>(sizeof(Object_8_Pool))},
    .ParticleManager = {.size = static_cast<uint32_t>(sizeof(ParticleManager))},
    .Particle_4C = {.size = static_cast<uint32_t>(sizeof(Particle_4C)),
                    .mpSprite = static_cast<uint32_t>(offsetof(Particle_4C, field_28_pSprite)),
                    .mState = static_cast<uint32_t>(offsetof(Particle_4C, field_38_state)),
                    .mpNext = static_cast<uint32_t>(offsetof(Particle_4C, mpNext))},
    .Ped = {.size = static_cast<uint32_t>(sizeof(Ped)),
            .mFacingAngle = static_cast<uint32_t>(offsetof(Ped, field_12C_facing_angle)),
            .mAimAngle = static_cast<uint32_t>(offsetof(Ped, field_12E_aim_angle)),
            .mTargetFacingAngle = static_cast<uint32_t>(offsetof(Ped, field_130_target_facing_angle)),
            .mFollowCarOffsetAngle = static_cast<uint32_t>(offsetof(Ped, field_132_follow_car_offset_angle)),
            .mRotation = static_cast<uint32_t>(offsetof(Ped, field_134_rotation)),
            .mStolenCar = static_cast<uint32_t>(offsetof(Ped, field_140_stolen_car)),
            .mAttacker = static_cast<uint32_t>(offsetof(Ped, field_144_attacker)),
            .mObjectiveTargetPed = static_cast<uint32_t>(offsetof(Ped, field_148_objective_target_ped)),
            .mInternalTargetPed = static_cast<uint32_t>(offsetof(Ped, field_14C_internal_target_ped)),
            .mTargetObjectiveCar = static_cast<uint32_t>(offsetof(Ped, field_150_target_objective_car)),
            .mTargetToEnter = static_cast<uint32_t>(offsetof(Ped, field_154_target_to_enter)),
            .mEscapeCar = static_cast<uint32_t>(offsetof(Ped, field_158_escape_car)),
            .mPlayer = static_cast<uint32_t>(offsetof(Ped, field_15C_player)),
            .mpNext = static_cast<uint32_t>(offsetof(Ped, mpNext)),
            .mPedGroup = static_cast<uint32_t>(offsetof(Ped, field_164_ped_group)),
            .mGameObject = static_cast<uint32_t>(offsetof(Ped, field_168_game_object)),
            .mCar = static_cast<uint32_t>(offsetof(Ped, field_16C_car)),
            .mSelectedWeapon = static_cast<uint32_t>(offsetof(Ped, field_170_selected_weapon)),
            .mpWeapon = static_cast<uint32_t>(offsetof(Ped, field_174_pWeapon)),
            .mpGang = static_cast<uint32_t>(offsetof(Ped, field_17C_pGang)),
            .mCarThief = static_cast<uint32_t>(offsetof(Ped, field_180_car_thief)),
            .mpObj2C = static_cast<uint32_t>(offsetof(Ped, field_184_pObj2C)),
            .mLastCharPunched = static_cast<uint32_t>(offsetof(Ped, field_188_last_char_punched)),
            .mHitTargetPed = static_cast<uint32_t>(offsetof(Ped, field_198_hit_target_ped)),
            .mDummyGang = static_cast<uint32_t>(offsetof(Ped, field_19C_dummy_gang)),
            .mPedKiller = static_cast<uint32_t>(offsetof(Ped, field_1A8_ped_killer)),
            .mCam = static_cast<uint32_t>(offsetof(Ped, field_1AC_cam)),
            .mTargetX = static_cast<uint32_t>(offsetof(Ped, field_1B8_target_x)),
            .mTargetY = static_cast<uint32_t>(offsetof(Ped, field_1BC_target_y)),
            .mTargetZ = static_cast<uint32_t>(offsetof(Ped, field_1C0_target_z)),
            .mMoveTargetX = static_cast<uint32_t>(offsetof(Ped, field_1C4_move_target_x)),
            .mMoveTargetY = static_cast<uint32_t>(offsetof(Ped, field_1C8_move_target_y)),
            .mMoveTargetZ = static_cast<uint32_t>(offsetof(Ped, field_1CC_move_target_z)),
            .mInternalTargetX = static_cast<uint32_t>(offsetof(Ped, field_1D0_internal_target_x)),
            .mInternalTargetY = static_cast<uint32_t>(offsetof(Ped, field_1D4_internal_target_y)),
            .mInternalTargetZ = static_cast<uint32_t>(offsetof(Ped, field_1D8_internal_target_z)),
            .mObjectiveTargetX = static_cast<uint32_t>(offsetof(Ped, field_1DC_objective_target_x)),
            .mObjectiveTargetY = static_cast<uint32_t>(offsetof(Ped, field_1E0_objective_target_y)),
            .mObjectiveTargetZ = static_cast<uint32_t>(offsetof(Ped, field_1E4_objective_target_z)),
            .mTargetDistanceLimit = static_cast<uint32_t>(offsetof(Ped, field_1E8_target_distance_limit)),
            .mMaxSpeed = static_cast<uint32_t>(offsetof(Ped, field_1F0_max_speed)),
            .mWalkSpeed = static_cast<uint32_t>(offsetof(Ped, field_1F4_walk_speed)),
            .mRunSpeed = static_cast<uint32_t>(offsetof(Ped, field_1F8_run_speed)),
            .mFollowCarOffsetDistance = static_cast<uint32_t>(offsetof(Ped, field_1FC_follow_car_offset_distance)),
            .mId = static_cast<uint32_t>(offsetof(Ped, field_200_id)),
            .mKillerId = static_cast<uint32_t>(offsetof(Ped, field_204_killer_id)),
            .mInvulnerability = static_cast<uint32_t>(offsetof(Ped, field_208_invulnerability)),
            .mWantedPoints = static_cast<uint32_t>(offsetof(Ped, field_20A_wanted_points)),
            .mTargetUnseenCounter = static_cast<uint32_t>(offsetof(Ped, field_20C_target_unseen_counter)),
            .mShockCounter = static_cast<uint32_t>(offsetof(Ped, field_210_shock_counter)),
            .mElectrocutionThreshold = static_cast<uint32_t>(offsetof(Ped, field_212_electrocution_threshold)),
            .mHealth = static_cast<uint32_t>(offsetof(Ped, field_216_health)),
            .mObjectiveTimer = static_cast<uint32_t>(offsetof(Ped, field_218_objective_timer)),
            .mInternalObjectiveTimer = static_cast<uint32_t>(offsetof(Ped, field_21A_internal_objective_timer)),
            .mBf21C = static_cast<uint32_t>(offsetof(Ped, field_21C_bf)),
            .mLastVoiceRng = static_cast<uint32_t>(offsetof(Ped, field_220_last_voice_rng)),
            .mBf224 = static_cast<uint32_t>(offsetof(Ped, field_224_bf)),
            .mObjectiveStatus = static_cast<uint32_t>(offsetof(Ped, field_225_objective_status)),
            .mInternalObjectiveStatus = static_cast<uint32_t>(offsetof(Ped, field_226_internal_objective_status)),
            .mHitCount = static_cast<uint32_t>(offsetof(Ped, field_228_hit_count)),
            .mMugCount = static_cast<uint32_t>(offsetof(Ped, field_229_mug_count)),
            .mPedClass = static_cast<uint32_t>(offsetof(Ped, field_22C_ped_class)),
            .mJumpOverMode = static_cast<uint32_t>(offsetof(Ped, field_230_jump_over_mode)),
            .mLifetimeTimer = static_cast<uint32_t>(offsetof(Ped, field_234_lifetime_timer)),
            .mPedType = static_cast<uint32_t>(offsetof(Ped, field_238_ped_type)),
            .mGroupIdx = static_cast<uint32_t>(offsetof(Ped, field_23C_group_idx)),
            .mOccupation = static_cast<uint32_t>(offsetof(Ped, field_240_occupation)),
            .mRemap = static_cast<uint32_t>(offsetof(Ped, field_244_remap)),
            .mEnterCarAsPassenger = static_cast<uint32_t>(offsetof(Ped, field_248_enter_car_as_passenger)),
            .mTargetCarDoor = static_cast<uint32_t>(offsetof(Ped, field_24C_target_car_door)),
            .mVoiceEvent = static_cast<uint32_t>(offsetof(Ped, field_250_voice_event)),
            .mObjective = static_cast<uint32_t>(offsetof(Ped, field_258_objective)),
            .mInternalObjective = static_cast<uint32_t>(offsetof(Ped, field_25C_internal_objective)),
            .mWaitCounter = static_cast<uint32_t>(offsetof(Ped, field_260_wait_counter)),
            .mAttackersCount = static_cast<uint32_t>(offsetof(Ped, field_262_attackers_count)),
            .mPrevAttackersCount = static_cast<uint32_t>(offsetof(Ped, field_263_prev_attackers_count)),
            .mKillerIdTimer = static_cast<uint32_t>(offsetof(Ped, field_264_killer_id_timer)),
            .mPedRefIdx = static_cast<uint32_t>(offsetof(Ped, field_267_ped_ref_idx)),
            .mElectrocutionTimer = static_cast<uint32_t>(offsetof(Ped, field_268_electrocution_timer)),
            .mRecentCrimeTimer = static_cast<uint32_t>(offsetof(Ped, field_26A_recent_crime_timer)),
            .mGraphicType = static_cast<uint32_t>(offsetof(Ped, field_26C_graphic_type)),
            .mFireMode = static_cast<uint32_t>(offsetof(Ped, field_270_fire_mode)),
            .mGangCarModel = static_cast<uint32_t>(offsetof(Ped, field_274_gang_car_model)),
            .mPedState1 = static_cast<uint32_t>(offsetof(Ped, field_278_ped_state_1)),
            .mPedState2 = static_cast<uint32_t>(offsetof(Ped, field_27C_ped_state_2)),
            .mStoredPedState1 = static_cast<uint32_t>(offsetof(Ped, field_280_stored_ped_state_1)),
            .mStoredPedState2 = static_cast<uint32_t>(offsetof(Ped, field_284_stored_ped_state_2)),
            .mThreatSearch = static_cast<uint32_t>(offsetof(Ped, field_288_threat_search)),
            .mThreatReaction = static_cast<uint32_t>(offsetof(Ped, field_28C_threat_reaction)),
            .mDeathCause = static_cast<uint32_t>(offsetof(Ped, field_290_death_cause))},
    .PedGroup = {.size = static_cast<uint32_t>(sizeof(PedGroup)),
                 .mPedList = static_cast<uint32_t>(offsetof(PedGroup, field_4_ped_list)),
                 .mPedLeader = static_cast<uint32_t>(offsetof(PedGroup, field_2C_ped_leader)),
                 .mCount34 = static_cast<uint32_t>(offsetof(PedGroup, field_34_count)),
                 .mCount36 = static_cast<uint32_t>(offsetof(PedGroup, field_36_count)),
                 .mGroupType = static_cast<uint32_t>(offsetof(PedGroup, field_38_group_type))},
    .PedListNode = {.size = static_cast<uint32_t>(sizeof(PedListNode)),
                    .mCharPed = static_cast<uint32_t>(offsetof(PedListNode, field_0_char_ped)),
                    .mpNext = static_cast<uint32_t>(offsetof(PedListNode, mpNext))},
    .PedManager = {.size = static_cast<uint32_t>(sizeof(PedManager)),
                   .mMaxDummyChars = static_cast<uint32_t>(offsetof(PedManager, field_0_max_dummy_chars))},
    .PedPool = {.size = static_cast<uint32_t>(sizeof(PedPool)),
                .mPool = static_cast<uint32_t>(offsetof(PedPool, field_0_pool))},
    .PedRefTable = {.size = static_cast<uint32_t>(sizeof(PedRefTable))},
    .Ped_List = {.size = static_cast<uint32_t>(sizeof(Ped_List)),
                 .mpFirstPed = static_cast<uint32_t>(offsetof(Ped_List, field_0_pFirstPed))},
    .Player = {.size = static_cast<uint32_t>(sizeof(Player)),
               .mIsUser = static_cast<uint32_t>(offsetof(Player, field_0_is_user)),
               .mInputs = static_cast<uint32_t>(offsetof(Player, field_4_inputs)),
               .mTurnSpeed = static_cast<uint32_t>(offsetof(Player, field_8_turn_speed)),
               .mTurnAccel = static_cast<uint32_t>(offsetof(Player, field_A_turn_accel)),
               .mMoveDirection = static_cast<uint32_t>(offsetof(Player, field_C_move_direction)),
               .mSavedPedWeaponIdx = static_cast<uint32_t>(offsetof(Player, field_14_saved_ped_weapon_idx)),
               .mSavedCarWeaponIdx = static_cast<uint32_t>(offsetof(Player, field_16_saved_car_weapon_idx)),
               .mWastedOrBusted = static_cast<uint32_t>(offsetof(Player, field_28_wasted_or_busted)),
               .mAuxPedDying = static_cast<uint32_t>(offsetof(Player, field_29_aux_ped_dying)),
               .mDeathCountdown = static_cast<uint32_t>(offsetof(Player, field_2C_death_countdown)),
               .mPlayerIdx = static_cast<uint32_t>(offsetof(Player, field_2E_player_idx)),
               .mSoundObj = static_cast<uint32_t>(offsetof(Player, field_4C_sound_obj)),
               .mJumping = static_cast<uint32_t>(offsetof(Player, field_64_jumping)),
               .mCameraMode = static_cast<uint32_t>(offsetof(Player, field_68_camera_mode)),
               .mInUse = static_cast<uint32_t>(offsetof(Player, field_8E_in_use)),
               .mGameCamera = static_cast<uint32_t>(offsetof(Player, field_90_game_camera)),
               .mViewCamera = static_cast<uint32_t>(offsetof(Player, field_14C_view_camera)),
               .mAuxGameCamera = static_cast<uint32_t>(offsetof(Player, field_208_aux_game_camera)),
               .mPlayerPed = static_cast<uint32_t>(offsetof(Player, field_2C4_player_ped)),
               .mAuxPed = static_cast<uint32_t>(offsetof(Player, field_2C8_aux_ped)),
               .mAuxCamActive = static_cast<uint32_t>(offsetof(Player, field_2D0_aux_cam_active)),
               .mScores = static_cast<uint32_t>(offsetof(Player, field_2D4_scores)),
               .mBusted = static_cast<uint32_t>(offsetof(Player, field_640_busted)),
               .mTrafficSpawnCounter = static_cast<uint32_t>(offsetof(Player, field_680_traffic_spawn_counter)),
               .mTrafficSpawnThreshold = static_cast<uint32_t>(offsetof(Player, field_682_traffic_spawn_threshold)),
               .mMultipliers = static_cast<uint32_t>(offsetof(Player, field_6BC_multipliers)),
               .mPowerUpTimers = static_cast<uint32_t>(offsetof(Player, field_6F4_power_up_timers)),
               .mWeapons = static_cast<uint32_t>(offsetof(Player, field_718_weapons)),
               .mCurrWeaponIdx = static_cast<uint32_t>(offsetof(Player, field_788_curr_weapon_idx)),
               .mHudPaletteType = static_cast<uint32_t>(offsetof(Player, field_78C_hud_palette_type)),
               .mHudPalette = static_cast<uint32_t>(offsetof(Player, field_790_hud_palette)),
               .mIsChatting = static_cast<uint32_t>(offsetof(Player, field_794_is_chatting)),
               .mChatText = static_cast<uint32_t>(offsetof(Player, field_796_chat_text)),
               .mChatTextIdx = static_cast<uint32_t>(offsetof(Player, field_838_chat_text_idx)),
               .mPlayerName = static_cast<uint32_t>(offsetof(Player, field_83C_player_name))},
    .PlayerScoreTracker = {.size = static_cast<uint32_t>(sizeof(PlayerScoreTracker)),
                           .mMoney = static_cast<uint32_t>(offsetof(PlayerScoreTracker, field_0_money)),
                           .mMultiplayerFrags =
                               static_cast<uint32_t>(offsetof(PlayerScoreTracker, field_38_multiplayer_frags)),
                           .mExecutionCount =
                               static_cast<uint32_t>(offsetof(PlayerScoreTracker, field_7C_execution_count))},
    .Police = {.size = static_cast<uint32_t>(sizeof(Police)),
               .mPursuitTargets = static_cast<uint32_t>(offsetof(Police, field_464_pursuit_targets)),
               .mMaxWantedLevel = static_cast<uint32_t>(offsetof(Police, field_654_max_wanted_level)),
               .mHighestCrewTypeInPursuit =
                   static_cast<uint32_t>(offsetof(Police, field_65C_highest_crew_type_in_pursuit)),
               .mMaxWantedStars = static_cast<uint32_t>(offsetof(Police, field_660_max_wanted_stars)),
               .mLastFiringEmergencyPed = static_cast<uint32_t>(offsetof(Police, field_7B0_last_firing_emergency_ped)),
               .mCrewPedOnscreen = static_cast<uint32_t>(offsetof(Police, field_7B4_crew_ped_onscreen))},
    .PolicePursuitTarget = {.size = static_cast<uint32_t>(sizeof(PolicePursuitTarget)),
                            .mCriminalPed = static_cast<uint32_t>(offsetof(PolicePursuitTarget, field_0_criminal_ped)),
                            .mWantedLevel = static_cast<uint32_t>(offsetof(PolicePursuitTarget, field_4_wanted_level)),
                            .mState = static_cast<uint32_t>(offsetof(PolicePursuitTarget, field_8_state)),
                            .mTimer = static_cast<uint32_t>(offsetof(PolicePursuitTarget, field_C_timer)),
                            .mNumCrews = static_cast<uint32_t>(offsetof(PolicePursuitTarget, field_75_num_crews)),
                            .mIsActivelyChased =
                                static_cast<uint32_t>(offsetof(PolicePursuitTarget, field_78_is_actively_chased))},
    .Pool_Car_306 = {.size = static_cast<uint32_t>(sizeof(Pool_Car_306)),
                     .mpStart = static_cast<uint32_t>(offsetof(Pool_Car_306, field_0_pStart)),
                     .mpPrev = static_cast<uint32_t>(offsetof(Pool_Car_306, field_4_pPrev)),
                     .mPool = static_cast<uint32_t>(offsetof(Pool_Car_306, field_8_pool)),
                     .field_X_count = static_cast<uint32_t>(offsetof(Pool_Car_306, field_X_count))},
    .Pool_Object_3825 = {.size = static_cast<uint32_t>(sizeof(Pool_Object_3825)),
                         .mpStart = static_cast<uint32_t>(offsetof(Pool_Object_3825, field_0_pStart)),
                         .mpPrev = static_cast<uint32_t>(offsetof(Pool_Object_3825, field_4_pPrev)),
                         .mPool = static_cast<uint32_t>(offsetof(Pool_Object_3825, field_8_pool)),
                         .field_X_count = static_cast<uint32_t>(offsetof(Pool_Object_3825, field_X_count))},
    .Pool_Particle_4C_500 = {.size = static_cast<uint32_t>(sizeof(Pool_Particle_4C_500)),
                             .mpStart = static_cast<uint32_t>(offsetof(Pool_Particle_4C_500, field_0_pStart)),
                             .mpPrev = static_cast<uint32_t>(offsetof(Pool_Particle_4C_500, field_4_pPrev)),
                             .mPool = static_cast<uint32_t>(offsetof(Pool_Particle_4C_500, field_8_pool)),
                             .field_X_count = static_cast<uint32_t>(offsetof(Pool_Particle_4C_500, field_X_count))},
    .Pool_Ped_200 = {.size = static_cast<uint32_t>(sizeof(Pool_Ped_200)),
                     .mpStart = static_cast<uint32_t>(offsetof(Pool_Ped_200, field_0_pStart)),
                     .mpPrev = static_cast<uint32_t>(offsetof(Pool_Ped_200, field_4_pPrev)),
                     .mPool = static_cast<uint32_t>(offsetof(Pool_Ped_200, field_8_pool)),
                     .field_X_count = static_cast<uint32_t>(offsetof(Pool_Ped_200, field_X_count))},
    .Pool_ScriptThread_8 = {.size = static_cast<uint32_t>(sizeof(Pool_ScriptThread_8)),
                            .mpStart = static_cast<uint32_t>(offsetof(Pool_ScriptThread_8, field_0_pStart)),
                            .mpPrev = static_cast<uint32_t>(offsetof(Pool_ScriptThread_8, field_4_pPrev)),
                            .mPool = static_cast<uint32_t>(offsetof(Pool_ScriptThread_8, field_8_pool)),
                            .field_X_count = static_cast<uint32_t>(offsetof(Pool_ScriptThread_8, field_X_count))},
    .Pool_Weapon_255 = {.size = static_cast<uint32_t>(sizeof(Pool_Weapon_255)),
                        .mpStart = static_cast<uint32_t>(offsetof(Pool_Weapon_255, field_0_pStart)),
                        .mpPrev = static_cast<uint32_t>(offsetof(Pool_Weapon_255, field_4_pPrev)),
                        .mPool = static_cast<uint32_t>(offsetof(Pool_Weapon_255, field_8_pool)),
                        .field_X_count = static_cast<uint32_t>(offsetof(Pool_Weapon_255, field_X_count))},
    .PoolBasic_Char_400 = {.size = static_cast<uint32_t>(sizeof(PoolBasic_Char_400)),
                           .mpHead = static_cast<uint32_t>(offsetof(PoolBasic_Char_400, field_0_pHead)),
                           .mPool = static_cast<uint32_t>(offsetof(PoolBasic_Char_400, field_4_pool))},
    .PoolBasic_GridCell_6000 = {.size = static_cast<uint32_t>(sizeof(PoolBasic_GridCell_6000)),
                                .mpHead = static_cast<uint32_t>(offsetof(PoolBasic_GridCell_6000, field_0_pHead)),
                                .mPool = static_cast<uint32_t>(offsetof(PoolBasic_GridCell_6000, field_4_pool))},
    .PoolBasic_GridSpriteLink_4096 = {.size = static_cast<uint32_t>(sizeof(PoolBasic_GridSpriteLink_4096)),
                                      .mpHead =
                                          static_cast<uint32_t>(offsetof(PoolBasic_GridSpriteLink_4096, field_0_pHead)),
                                      .mPool =
                                          static_cast<uint32_t>(offsetof(PoolBasic_GridSpriteLink_4096, field_4_pool))},
    .PoolBasic_Object_3C_385 = {.size = static_cast<uint32_t>(sizeof(PoolBasic_Object_3C_385)),
                                .mpHead = static_cast<uint32_t>(offsetof(PoolBasic_Object_3C_385, field_0_pHead)),
                                .mPool = static_cast<uint32_t>(offsetof(PoolBasic_Object_3C_385, field_4_pool))},
    .PoolBasic_Object_8_1101 = {.size = static_cast<uint32_t>(sizeof(PoolBasic_Object_8_1101)),
                                .mpHead = static_cast<uint32_t>(offsetof(PoolBasic_Object_8_1101, field_0_pHead)),
                                .mPool = static_cast<uint32_t>(offsetof(PoolBasic_Object_8_1101, field_4_pool))},
    .PoolBasic_Sprite_5031 = {.size = static_cast<uint32_t>(sizeof(PoolBasic_Sprite_5031)),
                              .mpHead = static_cast<uint32_t>(offsetof(PoolBasic_Sprite_5031, field_0_pHead)),
                              .mPool = static_cast<uint32_t>(offsetof(PoolBasic_Sprite_5031, field_4_pool))},
    .PoolBasic_SpriteShape_5031 = {.size = static_cast<uint32_t>(sizeof(PoolBasic_SpriteShape_5031)),
                                   .mpHead = static_cast<uint32_t>(offsetof(PoolBasic_SpriteShape_5031, field_0_pHead)),
                                   .mPool = static_cast<uint32_t>(offsetof(PoolBasic_SpriteShape_5031, field_4_pool))},
    .PoolBasic_Trailer_10 = {.size = static_cast<uint32_t>(sizeof(PoolBasic_Trailer_10)),
                             .mpHead = static_cast<uint32_t>(offsetof(PoolBasic_Trailer_10, field_0_pHead)),
                             .mPool = static_cast<uint32_t>(offsetof(PoolBasic_Trailer_10, field_4_pool))},
    .PublicTransport = {.size = static_cast<uint32_t>(sizeof(PublicTransport)),
                        .mStations = static_cast<uint32_t>(offsetof(PublicTransport, field_0_stations)),
                        .mTrainArray = static_cast<uint32_t>(offsetof(PublicTransport, field_1450_train_array))},
    .RollingDigitCounter = {.size = static_cast<uint32_t>(sizeof(RollingDigitCounter)),
                            .mValue = static_cast<uint32_t>(offsetof(RollingDigitCounter, field_0_value))},
    .STexture = {.size = static_cast<uint32_t>(sizeof(STexture))},
    .ScriptManager = {.size = static_cast<uint32_t>(sizeof(ScriptManager)),
                      .mMissionScriptData =
                          static_cast<uint32_t>(offsetof(ScriptManager, field_13354_mission_script_data)),
                      .mMissionStartCmd =
                          static_cast<uint32_t>(offsetof(ScriptManager, field_C1D34_mission_start_cmd))},
    .ScriptThread = {.size = static_cast<uint32_t>(sizeof(ScriptThread)),
                     .mpNext = static_cast<uint32_t>(offsetof(ScriptThread, mpNext)),
                     .mNextCmd = static_cast<uint32_t>(offsetof(ScriptThread, field_4_next_cmd)),
                     .mStopped = static_cast<uint32_t>(offsetof(ScriptThread, field_10_stopped)),
                     .mInLevelStart = static_cast<uint32_t>(offsetof(ScriptThread, field_118_in_level_start))},
    .ScriptThreadPool = {.size = static_cast<uint32_t>(sizeof(ScriptThreadPool)),
                         .mPool = static_cast<uint32_t>(offsetof(ScriptThreadPool, field_0_pool))},
    .SoundPosEntry = {.size = static_cast<uint32_t>(sizeof(SoundPosEntry))},
    .Sprite = {.size = static_cast<uint32_t>(sizeof(Sprite)),
               .mRotation = static_cast<uint32_t>(offsetof(Sprite, field_0_rotation)),
               .mpVisualShape = static_cast<uint32_t>(offsetof(Sprite, field_4_pVisualShape)),
               .mXy = static_cast<uint32_t>(offsetof(Sprite, field_14_xy)),
               .mZpos = static_cast<uint32_t>(offsetof(Sprite, field_1C_zpos)),
               .mInstanceId = static_cast<uint32_t>(offsetof(Sprite, field_20_instance_id)),
               .mTypeSpriteIdx = static_cast<uint32_t>(offsetof(Sprite, field_22_type_sprite_idx)),
               .mDrawLayer = static_cast<uint32_t>(offsetof(Sprite, field_28_draw_layer)),
               .mSpriteTypeEnum = static_cast<uint32_t>(offsetof(Sprite, field_30_sprite_type_enum)),
               .mPaletteType = static_cast<uint32_t>(offsetof(Sprite, field_34_palette_type)),
               .mCarBcPtr = static_cast<uint32_t>(offsetof(Sprite, field_8_car_bc_ptr)),
               .mCharB4Ptr = static_cast<uint32_t>(offsetof(Sprite, field_8_char_b4_ptr)),
               .mObject2CPtr = static_cast<uint32_t>(offsetof(Sprite, field_8_object_2C_ptr)),
               .mpNext = static_cast<uint32_t>(offsetof(Sprite, mpNext)),
               .mpCollisionShape = static_cast<uint32_t>(offsetof(Sprite, field_C_pCollisionShape))},
    .SpriteGrid = {.size = static_cast<uint32_t>(sizeof(SpriteGrid))},
    .SpriteList = {.size = static_cast<uint32_t>(sizeof(SpriteList)),
                   .mP18 = static_cast<uint32_t>(offsetof(SpriteList, field_0_p18))},
    .SpriteList_4_dtor = {.size = static_cast<uint32_t>(sizeof(SpriteList_4_dtor))},
    .SpritePool = {.size = static_cast<uint32_t>(sizeof(SpritePool)),
                   .mPool = static_cast<uint32_t>(offsetof(SpritePool, field_0_pool))},
    .SpriteShape = {.size = static_cast<uint32_t>(sizeof(SpriteShape)),
                    .mpNext = static_cast<uint32_t>(offsetof(SpriteShape, mpNext))},
    .SpriteShapePool = {.size = static_cast<uint32_t>(sizeof(SpriteShapePool)),
                        .mPool = static_cast<uint32_t>(offsetof(SpriteShapePool, field_0_pool))},
    .TagGame = {.size = static_cast<uint32_t>(sizeof(TagGame)),
                .mFugitive = static_cast<uint32_t>(offsetof(TagGame, field_0_fugitive)),
                .mItTimeSecs = static_cast<uint32_t>(offsetof(TagGame, field_4_it_time_secs)),
                .mTickTimer = static_cast<uint32_t>(offsetof(TagGame, field_1C_tick_timer))},
    .TextTable = {.size = static_cast<uint32_t>(sizeof(TextTable))},
    .TrafficLight = {.size = static_cast<uint32_t>(sizeof(TrafficLight))},
    .TrafficLights = {.size = static_cast<uint32_t>(sizeof(TrafficLights)),
                      .mTrafficLights = static_cast<uint32_t>(offsetof(TrafficLights, field_0_traffic_lights)),
                      .mArrayUsedCount = static_cast<uint32_t>(offsetof(TrafficLights, field_190_array_used_count)),
                      .mPhase = static_cast<uint32_t>(offsetof(TrafficLights, field_192_phase)),
                      .mTimer = static_cast<uint32_t>(offsetof(TrafficLights, field_193_timer))},
    .Trailer = {.size = static_cast<uint32_t>(sizeof(Trailer)),
                .mpNext = static_cast<uint32_t>(offsetof(Trailer, mpNext)),
                .mTruckCab = static_cast<uint32_t>(offsetof(Trailer, field_8_truck_cab)),
                .mTrailerCar = static_cast<uint32_t>(offsetof(Trailer, field_C_trailer_car))},
    .TrailerPool = {.size = static_cast<uint32_t>(sizeof(TrailerPool)),
                    .mPool = static_cast<uint32_t>(offsetof(TrailerPool, field_0_pool))},
    .Train = {.size = static_cast<uint32_t>(sizeof(Train)),
              .mIsHijacked = static_cast<uint32_t>(offsetof(Train, field_0_is_hijacked)),
              .mPassengersFleeing = static_cast<uint32_t>(offsetof(Train, field_2_passengers_fleeing)),
              .mWaitTimer = static_cast<uint32_t>(offsetof(Train, field_4_wait_timer)),
              .mAllocState = static_cast<uint32_t>(offsetof(Train, field_8_alloc_state)),
              .mCarriages = static_cast<uint32_t>(offsetof(Train, field_C_carriages)),
              .mExplosionTimers = static_cast<uint32_t>(offsetof(Train, field_38_explosion_timers)),
              .mWagonCount = static_cast<uint32_t>(offsetof(Train, field_43_wagon_count)),
              .mStopPhase = static_cast<uint32_t>(offsetof(Train, field_48_stop_phase)),
              .mStation = static_cast<uint32_t>(offsetof(Train, field_4C_station)),
              .mState = static_cast<uint32_t>(offsetof(Train, field_50_state)),
              .mPassengerTimer = static_cast<uint32_t>(offsetof(Train, field_54_passenger_timer)),
              .mPassengerCount = static_cast<uint32_t>(offsetof(Train, field_56_passenger_count))},
    .TrainStation = {.size = static_cast<uint32_t>(sizeof(TrainStation)),
                     .mStationType = static_cast<uint32_t>(offsetof(TrainStation, field_0_station_type)),
                     .mpZone = static_cast<uint32_t>(offsetof(TrainStation, field_10_pZone)),
                     .mpStoppedTrain = static_cast<uint32_t>(offsetof(TrainStation, field_18_pStoppedTrain)),
                     .mPlatformState = static_cast<uint32_t>(offsetof(TrainStation, field_1C_platform_state))},
    .Weapon = {.size = static_cast<uint32_t>(sizeof(Weapon)),
               .mAmmo = static_cast<uint32_t>(offsetof(Weapon, field_0_ammo)),
               .mReloadTimer = static_cast<uint32_t>(offsetof(Weapon, field_2_reload_timer)),
               .mCar = static_cast<uint32_t>(offsetof(Weapon, field_14_car)),
               .mpNext = static_cast<uint32_t>(offsetof(Weapon, mpNext)),
               .mWeaponType = static_cast<uint32_t>(offsetof(Weapon, field_1C_weapon_type)),
               .mpPed = static_cast<uint32_t>(offsetof(Weapon, field_24_pPed)),
               .mShotFired = static_cast<uint32_t>(offsetof(Weapon, field_2C_shot_fired))},
    .WeaponManager = {.size = static_cast<uint32_t>(sizeof(WeaponManager))},
    .WeaponPool = {.size = static_cast<uint32_t>(sizeof(WeaponPool)),
                   .mPool = static_cast<uint32_t>(offsetof(WeaponPool, field_0_pool))},
    .cSampleManager = {.size = static_cast<uint32_t>(sizeof(cSampleManager))},
    .gmp_zone_list = {.size = static_cast<uint32_t>(sizeof(gmp_zone_list)),
                      .mNumZones = static_cast<uint32_t>(offsetof(gmp_zone_list, field_0_num_zones))},
    .gtx_0x106C = {.size = static_cast<uint32_t>(sizeof(gtx_0x106C))},
    .rng = {.size = static_cast<uint32_t>(sizeof(rng)), .mRng = static_cast<uint32_t>(offsetof(rng, field_0_rng))},
    .root_sound = {.size = static_cast<uint32_t>(sizeof(root_sound))},
    .sound_0x68 = {.size = static_cast<uint32_t>(sizeof(sound_0x68)),
                   .mEntityIndex = static_cast<uint32_t>(offsetof(sound_0x68, field_0_EntityIndex)),
                   .mSampleIndex = static_cast<uint32_t>(offsetof(sound_0x68, field_4_SampleIndex)),
                   .mObj = static_cast<uint32_t>(offsetof(sound_0x68, field_8_obj)),
                   .mSampIdx = static_cast<uint32_t>(offsetof(sound_0x68, field_14_samp_idx)),
                   .mnVolume = static_cast<uint32_t>(offsetof(sound_0x68, field_24_nVolume)),
                   .mbIsBeingPlayed = static_cast<uint32_t>(offsetof(sound_0x68, field_2C_bIsBeingPlayed)),
                   .mLoopCount = static_cast<uint32_t>(offsetof(sound_0x68, field_30_loop_count)),
                   .mFramesToPlay = static_cast<uint32_t>(offsetof(sound_0x68, field_44_frames_to_play)),
                   .mReleasingVolumeDivider =
                       static_cast<uint32_t>(offsetof(sound_0x68, field_4C_releasing_volume_divider)),
                   .mType = static_cast<uint32_t>(offsetof(sound_0x68, field_58_type)),
                   .mpReleaseSource = static_cast<uint32_t>(offsetof(sound_0x68, field_5C_pReleaseSource))},
    .sound_obj = {.size = static_cast<uint32_t>(sizeof(sound_obj)),
                  .mbSoundInitialized = static_cast<uint32_t>(offsetof(sound_obj, field_0_bSoundInitialized)),
                  .mIsPaused = static_cast<uint32_t>(offsetof(sound_obj, field_1_isPaused)),
                  .mServiceEnabled = static_cast<uint32_t>(offsetof(sound_obj, field_2_service_enabled)),
                  .mnActiveSamples = static_cast<uint32_t>(offsetof(sound_obj, field_10_nActiveSamples)),
                  .mB3dSound = static_cast<uint32_t>(offsetof(sound_obj, field_1D_b3d_sound)),
                  .mSfxVol = static_cast<uint32_t>(offsetof(sound_obj, field_24_sfx_vol)),
                  .msQueueSample = static_cast<uint32_t>(offsetof(sound_obj, field_30_sQueueSample)),
                  .mnActiveSampleQueue = static_cast<uint32_t>(offsetof(sound_obj, field_98_nActiveSampleQueue)),
                  .masSamples = static_cast<uint32_t>(offsetof(sound_obj, field_9C_asSamples)),
                  .mabSampleQueueIndexTable =
                      static_cast<uint32_t>(offsetof(sound_obj, field_D9C_abSampleQueueIndexTable)),
                  .mSampleRequestQueuesStatus =
                      static_cast<uint32_t>(offsetof(sound_obj, field_DBC_SampleRequestQueuesStatus)),
                  .mActiveSamples = static_cast<uint32_t>(offsetof(sound_obj, field_DC0_ActiveSamples)),
                  .mUnused1440 = static_cast<uint32_t>(offsetof(sound_obj, field_1440_unused)),
                  .mListenerX = static_cast<uint32_t>(offsetof(sound_obj, field_1468_listener_x)),
                  .mListenerY = static_cast<uint32_t>(offsetof(sound_obj, field_146C_listener_y)),
                  .mType5Idx = static_cast<uint32_t>(offsetof(sound_obj, field_1478_type5Idx)),
                  .mAudioEntities = static_cast<uint32_t>(offsetof(sound_obj, field_147C_audio_entities)),
                  .mAudioEntityOrderList = static_cast<uint32_t>(offsetof(sound_obj, field_444C_AudioEntityOrderList)),
                  .m444CNAudioEntitiesCount =
                      static_cast<uint32_t>(offsetof(sound_obj, field_543C_444C_nAudioEntitiesCount)),
                  .mMFrameCounter = static_cast<uint32_t>(offsetof(sound_obj, field_5448_m_FrameCounter)),
                  .mVocals = static_cast<uint32_t>(offsetof(sound_obj, field_544C_vocals)),
                  .mRadioEmitters = static_cast<uint32_t>(offsetof(sound_obj, field_5468_radio_emitters)),
                  .mbInRadioCar = static_cast<uint32_t>(offsetof(sound_obj, field_54F5_bInRadioCar)),
                  .mActiveEmitterIdx = static_cast<uint32_t>(offsetof(sound_obj, field_54F7_active_emitter_idx)),
                  .mMainVariant = static_cast<uint32_t>(offsetof(sound_obj, field_54FC_main_variant))},
};

const reg2client::GlobalTable kGlobals = {
    .bDo_blood = &bDo_blood_67D5C5,
    .bSkip_ambulance = &bSkip_ambulance_67D6C9,
    .bSkip_buses = &bSkip_buses_67D558,
    .bSkip_dummies = &bSkip_dummies_67D4EF,
    .bSkip_fire_engines = &bSkip_fire_engines_67D53A,
    .bSkip_mission = &bSkip_mission_67D4E5,
    .bSkip_police = &bSkip_police_67D4F9,
    .bSkip_recycling = &bSkip_recycling_67D575,
    .gCarAI_78_Pool = &gCarAI_78_Pool_677CF8,
    .gCarChaseTaskTable = &gCarChaseTaskTable_678E30,
    .gCarManager_6C = &gCarManager_6C_677930,
    .gCar_BC_Pool = &gCar_BC_Pool_67792C,
    .gChar_B4_Pool = &gChar_B4_Pool_6FDB44,
    .gCollisionSoundQueue = &gCollisionSoundQueue_66AFE0,
    .gCrimeReportQueue = &gCrimeReportQueue_67A4B8,
    .gDoor_4D4 = &gDoor_4D4_67BD2C,
    .gExplosionPool_3D4 = &gExplosionPool_3D4_6FD5EC,
    .gExplosionPool_7A8 = &gExplosionPool_7A8_6FD5F0,
    .gGameSession = &gGameSession_67E8E0,
    .gGame_0x40 = &gGame_0x40_67E008,
    .gGangPool_CA8 = &gGangPool_CA8_67E274,
    .gGridCell_Pool = &gGridCell_Pool_679204,
    .gGridSpriteLink_Pool = &gGridSpriteLink_Pool_679200,
    .gGtx_0x106C = &gGtx_0x106C_703DD4,
    .gHud_2B00 = &gHud_2B00_706620,
    .gLightGrid = &gLightGrid_6F5400,
    .gMap_0x370 = &gMap_0x370_6F6268,
    .gNetPlay = &gNetPlay_7071E8,
    .gNumDummyChars = &gNumDummyChars_6787E2,
    .gObj3C_live_count = &gObj3C_live_count_6F8E54,
    .gObjectDefinitions = &gObjectDefinitions_6FCF00,
    .gObject_2C_Pool = &gObject_2C_Pool_6F8F80,
    .gObject_3C_Pool = &gObject_3C_Pool_6F8F7C,
    .gObject_5C = &gObject_5C_6F8F84,
    .gObject_8_Pool = &gObject_8_Pool_6F8F78,
    .gParticle_4C_Pool = &gParticle_4C_Pool_6FD5E4,
    .gParticle_8 = &gParticle_8_6FD5E8,
    .gPedManager = &gPedManager_6787BC,
    .gPedPool = &gPedPool_6787B8,
    .gPedRefTable_7F8 = &gPedRefTable_7F8_703398,
    .gPolice_7B8 = &gPolice_7B8_6FEE40,
    .gPublicTransport_181C = &gPublicTransport_181C_6FF1D4,
    .gRoot_sound = &gRoot_sound_66B038,
    .gSampManager = &gSampManager_6FFF00,
    .gScriptManager = &gScriptManager_6F8060,
    .gSound_obj = &gSound_obj_66F680,
    .gSpriteGrid_1 = &gSpriteGrid_1_679208,
    .gSpriteGrid_2 = &gSpriteGrid_2_67920C,
    .gSpriteGrid_3 = &gSpriteGrid_3_679210,
    .gSpritePool = &gSpritePool_703818,
    .gSpriteShapePool = &gSpriteShapePool_70381C,
    .gStyleMessageFont = &gStyleMessageFont_703D9C,
    .gStyleTextFont = &gStyleTextFont_703BAA,
    .gTagGame = &gTagGame_6F8450,
    .gText_0x14 = &gText_0x14_704DFC,
    .gTrafficLights_194 = &gTrafficLights_194_705958,
    .gTrailerPool = &gTrailerPool_66AC80,
    .gViewCamera = &gViewCamera_676978,
    .gWeapon_30_Pool = &gWeapon_30_Pool_707014,
    .gWeapon_8 = &gWeapon_8_707018,
    .gpMapRenderer = &gpMapRenderer_6F66E4,
    .gpRng = &gpRng_67AB34,
    .miss2_0x11C_Pool = &miss2_0x11C_Pool_6F8064,
    .pgbh_DrawFlatRect = &pgbh_DrawFlatRect,
    .pgbh_DrawQuad = &pgbh_DrawQuad,
};

const reg2client::OpsTable kOps = {
    .ArrowTrace = {},
    .AttachedSprite = {},
    .AudioEntity = {},
    .Camera = {
        .GetFollowedPed = [](reg2client::CameraPtr a0) -> reg2client::PedPtr {
            return reg2client::PedPtr(ToHost<Camera>(a0)->GetFollowedPed_416B70());
        },
        .UpdateBoundaries = [](reg2client::CameraPtr a0) -> void { ToHost<Camera>(a0)->UpdateBoundaries_435B90(); },
        .ResetCameraSmoothing = [](reg2client::CameraPtr a0) -> void {
            ToHost<Camera>(a0)->ResetCameraSmoothing_435DD0();
        },
        .SetScreenSize = [](reg2client::CameraPtr a0, uint32_t a1, uint32_t a2) -> void {
            ToHost<Camera>(a0)->SetScreenSize_4361B0(a1, a2);
        },
        .UpdateFollowPedCamera = [](reg2client::CameraPtr a0, reg2client::PedPtr a1) -> void {
            ToHost<Camera>(a0)->UpdateFollowPedCamera_436540(ToHost<Ped>(a1));
        },
        .ProjectWorldToScreen_4B90E0 = [](reg2client::CameraPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                                          reg2client::Fix16 a3, reg2client::Fix16* a4, reg2client::Fix16* a5) -> void {
            ToHost<Camera>(a0)->ProjectWorldToScreen_4B90E0(CastVal<::Fix16>(a1), CastVal<::Fix16>(a2),
                                                            CastVal<::Fix16>(a3), reinterpret_cast<::Fix16*>(a4),
                                                            reinterpret_cast<::Fix16*>(a5));
        },
        .SetSmoothFollow = [](reg2client::CameraPtr a0) -> void { ToHost<Camera>(a0)->SetSmoothFollow_475B60(); },
        .CommitPendingTarget = [](reg2client::CameraPtr a0) -> void {
            ToHost<Camera>(a0)->CommitPendingTarget_41E410();
        },
    },
    .Car = {
        .SetDriver = [](reg2client::CarPtr a0, reg2client::PedPtr a1) -> void {
            ToHost<Car>(a0)->SetDriver(ToHost<Ped>(a1));
        },
        .CanExitCar = [](reg2client::CarPtr a0) -> bool {
            return static_cast<bool>(ToHost<Car>(a0)->CanExitCar_43AF10());
        },
        .GetDoorWorldPosition = [](reg2client::CarPtr a0, uint8_t a1, reg2client::Fix16* a2,
                                   reg2client::Fix16* a3) -> void {
            ToHost<Car>(a0)->GetDoorWorldPosition_43B5A0(a1, reinterpret_cast<::Fix16*>(a2),
                                                         reinterpret_cast<::Fix16*>(a3));
        },
        .SpawnDamageFireEffect = [](reg2client::CarPtr a0, int32_t a1, const reg2client::Fix16_Point* a2) -> void {
            ToHost<Car>(a0)->SpawnDamageFireEffect_43B870(a1, reinterpret_cast<const ::Fix16_Point*>(a2));
        },
        .SetupCarPhysicsAndSpriteBindingWithTrailer = [](reg2client::CarPtr a0) -> void {
            ToHost<Car>(a0)->SetupCarPhysicsAndSpriteBinding_43BCA0();
        },
        .HandleCarExplosion = [](reg2client::CarPtr a0, int32_t a1) -> void {
            ToHost<Car>(a0)->HandleCarExplosion_43D840(a1);
        },
        .AccumulateDamage = [](reg2client::CarPtr a0, int16_t a1, const reg2client::Fix16_Point* a2) -> int16_t {
            return static_cast<int16_t>(
                ToHost<Car>(a0)->AccumulateDamage_43DA90(a1, reinterpret_cast<const ::Fix16_Point*>(a2)));
        },
        .AccumulateDamage_2 = [](reg2client::CarPtr a0, int16_t a1, const reg2client::Fix16_Point& a2) -> int16_t {
            return ToHost<Car>(a0)->AccumulateDamage_43DA90(a1, *reinterpret_cast<const ::Fix16_Point*>(&a2));
        },
        .SpawnDriverPed = [](reg2client::CarPtr a0) -> void { ToHost<Car>(a0)->SpawnDriverPed(); },
        .AssignDriver = [](reg2client::CarPtr a0, reg2client::PedPtr a1) -> void {
            ToHost<Car>(a0)->AssignDriver_4406E0(ToHost<Ped>(a1));
        },
        .ClearDriver = [](reg2client::CarPtr a0) -> void { ToHost<Car>(a0)->ClearDriver_4407F0(); },
        .TurnToWreck = [](reg2client::CarPtr a0) -> void { ToHost<Car>(a0)->TurnToWreck_4436A0(); },
        .DetachTrailer = [](reg2client::CarPtr a0) -> void { ToHost<Car>(a0)->DetachTrailer_442760(); },
        .AttachTrailer = [](reg2client::CarPtr a0, reg2client::CarPtr a1) -> void {
            ToHost<Car>(a0)->AttachTrailer_4427A0(ToHost<Car>(a1));
        },
        .PoolUpdate = [](reg2client::CarPtr a0) -> bool { return static_cast<bool>(ToHost<Car>(a0)->PoolUpdate()); },
        .IncrementCarStats = [](reg2client::CarPtr a0, int32_t a1) -> void {
            ToHost<Car>(a0)->IncrementCarStats_443D70(a1);
        },
        .IsTrainModel = [](reg2client::CarPtr a0) -> bool {
            return static_cast<bool>(ToHost<Car>(a0)->IsTrainModel_403BA0());
        },
        .TakeShopEvent = [](reg2client::CarPtr a0) -> int32_t {
            return static_cast<int32_t>(ToHost<Car>(a0)->TakeShopEvent_4119D0());
        },
        .TakeSoundEvent = [](reg2client::CarPtr a0) -> int32_t {
            return static_cast<int32_t>(ToHost<Car>(a0)->TakeSoundEvent_411950());
        },
        .HasEmergencyLights = [](reg2client::CarPtr a0) -> bool {
            return static_cast<bool>(ToHost<Car>(a0)->HasEmergencyLights_414F20());
        },
        .IsTrailerInfo = [](reg2client::CarPtr a0) -> bool {
            return static_cast<bool>(ToHost<Car>(a0)->IsTrailerInfo_421640());
        },
        .CancelDespawn = [](reg2client::CarPtr a0) -> void { ToHost<Car>(a0)->CancelDespawn_4215F0(); },
        .SetEngineDamaged = [](reg2client::CarPtr a0) -> void { ToHost<Car>(a0)->SetEngineDamaged_421590(); },
        .DespawnSoon = [](reg2client::CarPtr a0) -> void { ToHost<Car>(a0)->DespawnSoon_421490(); },
        .IsGunJeep = [](reg2client::CarPtr a0) -> bool {
            return static_cast<bool>(ToHost<Car>(a0)->IsGunJeep_411910());
        },
        .IsTank = [](reg2client::CarPtr a0) -> bool { return static_cast<bool>(ToHost<Car>(a0)->IsTank_411900()); },
        .IsFireTruck = [](reg2client::CarPtr a0) -> bool {
            return static_cast<bool>(ToHost<Car>(a0)->IsFireTruck_4118F0());
        },
        .IsDespawning = [](reg2client::CarPtr a0) -> bool {
            return static_cast<bool>(ToHost<Car>(a0)->IsDespawning_4215B0());
        },
        .IsTruckCab = [](reg2client::CarPtr a0) -> bool {
            return static_cast<bool>(ToHost<Car>(a0)->IsTruckCab_421620());
        },
        .GetXYZ = [](reg2client::CarPtr a0, reg2client::Fix16* a1, reg2client::Fix16* a2,
                     reg2client::Fix16* a3) -> void {
            ToHost<Car>(a0)->GetXYZ_416B80(reinterpret_cast<::Fix16*>(a1), reinterpret_cast<::Fix16*>(a2),
                                           reinterpret_cast<::Fix16*>(a3));
        },
    },
    .CarAI =
        {
            .SetCar = [](reg2client::CarAIPtr a0, reg2client::CarPtr a1) -> void {
                ToHost<CarAI>(a0)->SetCar_453BF0(ToHost<Car>(a1));
            },
        },
    .CarAIPool =
        {
            .Allocate = [](reg2client::CarAIPoolPtr a0) -> reg2client::CarAIPtr {
                return reg2client::CarAIPtr(ToHost<CarAIPool>(a0)->Allocate());
            },
        },
    .CarChaseTask = {},
    .CarChaseTaskTable =
        {
            .FreeEntry = [](reg2client::CarChaseTaskTablePtr a0, reg2client::CarChaseTaskPtr a1) -> void {
                ToHost<CarChaseTaskTable>(a0)->FreeEntry_474CC0(ToHost<CarChaseTask>(a1));
            },
        },
    .CarManager = {
        .GetSpareDriver = [](reg2client::CarManagerPtr a0) -> reg2client::PedPtr {
            return reg2client::PedPtr(ToHost<CarManager>(a0)->GetSpareDriver_421960());
        },
        .SpawnCarAt = [](reg2client::CarManagerPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2, reg2client::Fix16 a3,
                         reg2client::Ang16 a4, int32_t a5, reg2client::Fix16 a6) -> reg2client::CarPtr {
            return reg2client::CarPtr(ToHost<CarManager>(a0)->SpawnCarAt_446230(
                CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), CastVal<::Fix16>(a3), CastVal<::Ang16>(a4), a5,
                CastVal<::Fix16>(a6)));
        },
        .SpawnCabAndTrailer = [](reg2client::CarManagerPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                                 reg2client::Ang16 a3, int32_t a4, int32_t a5) -> reg2client::TrailerPtr {
            return reg2client::TrailerPtr(ToHost<CarManager>(a0)->SpawnCabAndTrailer_446530(
                CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), CastVal<::Ang16>(a3), a4, a5));
        },
    },
    .CarPhysics = {
        .SetSprite = [](reg2client::CarPhysicsPtr a0, reg2client::SpritePtr a1) -> void {
            ToHost<CarPhysics>(a0)->SetSprite_563560(ToHost<Sprite>(a1));
        },
        .get_linvel = [](reg2client::CarPhysicsPtr a0) -> reg2client::Fix16_Point {
            return CastVal<reg2client::Fix16_Point>(ToHost<CarPhysics>(a0)->get_linvel_447010());
        },
    },
    .CarPool = {},
    .Char = {
        .SetSpriteNum = [](reg2client::CharPtr a0, int32_t a1) -> void { ToHost<Char>(a0)->SetSpriteNum_4338F0(a1); },
        .Set_F8_ped_state_1_433910 = [](reg2client::CharPtr a0, int32_t a1) -> void {
            ToHost<Char>(a0)->SetPedState1_433910(a1);
        },
        .set_rotation = [](reg2client::CharPtr a0, reg2client::Ang16 a1) -> void {
            ToHost<Char>(a0)->set_rotation_433A30(CastVal<::Ang16>(a1));
        },
        .SetPedState2 = [](reg2client::CharPtr a0, int32_t a1) -> void { ToHost<Char>(a0)->SetPedState2_433A50(a1); },
        .DrownPed = [](reg2client::CharPtr a0) -> void { ToHost<Char>(a0)->DrownPed_5459E0(); },
    },
    .CharPool =
        {
            .DeAllocate = [](reg2client::CharPoolPtr a0, reg2client::CharPtr a1) -> void {
                ToHost<CharPool>(a0)->DeAllocate(ToHost<Char>(a1));
            },
        },
    .CollisionSoundQueue =
        {
            .Reset = [](reg2client::CollisionSoundQueuePtr a0) -> void {
                ToHost<CollisionSoundQueue>(a0)->Reset_40BB90();
            },
        },
    .CrimeReportQueue = {},
    .Door = {},
    .DoorData = {},
    .DoorPool = {},
    .Explosion =
        {
            .IsFireType = [](reg2client::ExplosionPtr a0) -> bool {
                return static_cast<bool>(ToHost<Explosion>(a0)->IsFireType_5435D0());
            },
        },
    .ExplosionPool = {},
    .ExplosionPool_3D4 = {},
    .Frontend =
        {
            .GetMaxTextWidth = [](wchar_t* a0, uint16_t a1) -> int32_t {
                return static_cast<int32_t>(Frontend::GetMaxTextWidth_5D8990(a0, a1));
            },
        },
    .Game = {
        .GetExitType = [](reg2client::GamePtr a0) -> int32_t {
            return static_cast<int32_t>(ToHost<Game>(a0)->GetExitType_4D09C0());
        },
        .GetFrameDurationMs = [](reg2client::GamePtr a0) -> int32_t {
            return static_cast<int32_t>(ToHost<Game>(a0)->GetFrameDurationMs_4B8BB0());
        },
        .ExitGameNoBonus = [](reg2client::GamePtr a0, int32_t a1, int32_t a2) -> void {
            ToHost<Game>(a0)->ExitGameNoBonus_4B8C00(a1, a2);
        },
        .SetScreenSize = [](reg2client::GamePtr a0, uint32_t a1, uint32_t a2) -> void {
            ToHost<Game>(a0)->SetScreenSize_4B8E00(a1, a2);
        },
        .UpdateAllPlayersControls = [](reg2client::GamePtr a0) -> void {
            ToHost<Game>(a0)->UpdateAllPlayersControls_4B9380();
        },
        .UpdateGame = [](reg2client::GamePtr a0) -> void { ToHost<Game>(a0)->UpdateGame_4B9410(); },
        .GetFirstPlayerWithoutPed = [](reg2client::GamePtr a0) -> reg2client::PlayerPtr {
            return reg2client::PlayerPtr(ToHost<Game>(a0)->GetFirstPlayerWithoutPed_4B9750());
        },
        .IterateFirstPlayer = [](reg2client::GamePtr a0) -> reg2client::PlayerPtr {
            return reg2client::PlayerPtr(ToHost<Game>(a0)->IterateFirstPlayer_4B9CD0());
        },
        .IterateNextPlayer = [](reg2client::GamePtr a0) -> reg2client::PlayerPtr {
            return reg2client::PlayerPtr(ToHost<Game>(a0)->IterateNextPlayer_4B9D10());
        },
    },
    .GameSession = {
        .SetMapName = [](reg2client::GameSessionPtr a0, char* a1) -> char* {
            return ToHost<GameSession>(a0)->SetMapName_4C5870(a1);
        },
        .SetStyleName = [](reg2client::GameSessionPtr a0, char* a1) -> char* {
            return ToHost<GameSession>(a0)->SetStyleName_4C5890(a1);
        },
        .SetScriptName = [](reg2client::GameSessionPtr a0, char* a1) -> char* {
            return ToHost<GameSession>(a0)->SetScriptName_4C58B0(a1);
        },
        .GetStyleName = [](reg2client::GameSessionPtr a0) -> char* {
            return ToHost<GameSession>(a0)->GetStyleName_4C5950();
        },
        .GetMultiplayerGamemode = [](reg2client::GameSessionPtr a0) -> uint8_t {
            return static_cast<uint8_t>(ToHost<GameSession>(a0)->GetMultiplayerGamemode_4C5BC0());
        },
        .SetPlayerName = [](reg2client::GameSessionPtr a0, uint16_t a1, wchar_t* a2) -> void {
            ToHost<GameSession>(a0)->SetPlayerName_4C5C30(a1, a2);
        },
    },
    .Gang = {},
    .GangPool = {},
    .GridCell = {},
    .GridCell_Pool = {},
    .GridSpriteLink = {},
    .GridSpriteLink_Pool = {},
    .Hud = {},
    .Hud_Arrow =
        {
            .SetPlayerArrowColour = [](reg2client::Hud_ArrowPtr a0, reg2client::PedPtr a1) -> void {
                ToHost<Hud_Arrow>(a0)->SetPlayerArrowColour_5D0DC0(ToHost<Ped>(a1));
            },
        },
    .Hud_ArrowGangInfo = {},
    .Hud_ArrowTargets = {},
    .Hud_Arrow_7C_Array =
        {
            .CreatePlayerArrows = [](reg2client::Hud_Arrow_7C_ArrayPtr a0) -> void {
                ToHost<Hud_Arrow_7C_Array>(a0)->CreatePlayerArrows_5D1350();
            },
        },
    .Hud_MpMessage =
        {
            .AnnounceKill = [](reg2client::Hud_MpMessagePtr a0, reg2client::PlayerPtr a1, reg2client::PlayerPtr a2)
                -> void { ToHost<Hud_MpMessage>(a0)->AnnounceKill_5D5770(ToHost<Player>(a1), ToHost<Player>(a2)); },
        },
    .Light = {},
    .MapRenderer = {},
    .Map_0x370 = {
        .GetNextZoneOfTypeRoundRobin = [](reg2client::Map_0x370Ptr a0, uint8_t a1) -> reg2client::gmp_map_zone* {
            return reinterpret_cast<reg2client::gmp_map_zone*>(
                ToHost<Map_0x370>(a0)->GetNextZoneOfTypeRoundRobin_4DF0F0(a1));
        },
        .GetZone = [](reg2client::Map_0x370Ptr a0, uint16_t a1) -> reg2client::gmp_map_zone* {
            return reinterpret_cast<reg2client::gmp_map_zone*>(ToHost<Map_0x370>(a0)->GetZone_4DFB30(a1));
        },
        .GetBlock = [](reg2client::Map_0x370Ptr a0, int32_t a1, int32_t a2, int32_t a3) -> reg2client::gmp_block_info* {
            return reinterpret_cast<reg2client::gmp_block_info*>(ToHost<Map_0x370>(a0)->GetBlock_4DFE10(a1, a2, a3));
        },
        .FindHighestBlockForCoord = [](reg2client::Map_0x370Ptr a0, int32_t a1, int32_t a2,
                                       int32_t* a3) -> reg2client::gmp_block_info* {
            return reinterpret_cast<reg2client::gmp_block_info*>(
                ToHost<Map_0x370>(a0)->FindHighestBlockForCoord_4E4C30(a1, a2, a3));
        },
        .FindGroundZForCoord = [](reg2client::Map_0x370Ptr a0, reg2client::Fix16 a1,
                                  reg2client::Fix16 a2) -> reg2client::Fix16 {
            return CastVal<reg2client::Fix16>(
                ToHost<Map_0x370>(a0)->FindGroundZForCoord_4E5B60(CastVal<::Fix16>(a1), CastVal<::Fix16>(a2)));
        },
        .FindRailwayAtCoord = [](reg2client::Map_0x370Ptr a0, int32_t a1, int32_t a2,
                                 int32_t& a3) -> reg2client::gmp_block_info* {
            return reinterpret_cast<reg2client::gmp_block_info*>(
                ToHost<Map_0x370>(a0)->FindRailwayAtCoord_4E62D0(a1, a2, a3));
        },
        .SnapZToRailway = [](reg2client::Map_0x370Ptr a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                             reg2client::Fix16* a3, bool a4, bool a5) -> void {
            ToHost<Map_0x370>(a0)->SnapZToRailway_4E65A0(CastVal<::Fix16>(a1), CastVal<::Fix16>(a2),
                                                         reinterpret_cast<::Fix16*>(a3), a4, a5);
        },
        .AdvanceAlongRailway = [](reg2client::Map_0x370Ptr a0, reg2client::Fix16* a1, reg2client::Fix16* a2,
                                  reg2client::Fix16* a3, reg2client::Fix16 a4) -> int32_t {
            return static_cast<int32_t>(ToHost<Map_0x370>(a0)->AdvanceAlongRailway_4E6660(
                reinterpret_cast<::Fix16*>(a1), reinterpret_cast<::Fix16*>(a2), reinterpret_cast<::Fix16*>(a3),
                CastVal<::Fix16>(a4)));
        },
        .AdvanceAlongRailwayChecked = [](reg2client::Map_0x370Ptr a0, reg2client::Fix16* a1, reg2client::Fix16* a2,
                                         reg2client::Fix16* a3, reg2client::Fix16 a4) -> int32_t {
            return static_cast<int32_t>(ToHost<Map_0x370>(a0)->AdvanceAlongRailwayChecked_4E7190(
                reinterpret_cast<::Fix16*>(a1), reinterpret_cast<::Fix16*>(a2), reinterpret_cast<::Fix16*>(a3),
                CastVal<::Fix16>(a4)));
        },
    },
    .NetPlay = {},
    .NetworkGameSettings = {},
    .Network_Game_Session = {},
    .Network_PlayerInputs = {},
    .Object = {
        .PoolUpdate = [](reg2client::ObjectPtr a0) -> bool {
            return static_cast<bool>(ToHost<Object>(a0)->PoolUpdate());
        },
        .AssignToBucket = [](reg2client::ObjectPtr a0) -> void { ToHost<Object>(a0)->AssignToBucket_527AE0(); },
        .RemoveFromCollisionBuckets = [](reg2client::ObjectPtr a0) -> void {
            ToHost<Object>(a0)->RemoveFromCollisionBuckets_527D00();
        },
        .SetDamageOwner = [](reg2client::ObjectPtr a0, uint8_t a1) -> void {
            ToHost<Object>(a0)->SetDamageOwner_529080(a1);
        },
        .RequestRemoval = [](reg2client::ObjectPtr a0) -> void { ToHost<Object>(a0)->RequestRemoval_5290A0(); },
        .Dealloc = [](reg2client::ObjectPtr a0) -> void { ToHost<Object>(a0)->Dealloc_5291B0(); },
        .IsFireExplosion = [](reg2client::ObjectPtr a0) -> bool {
            return static_cast<bool>(ToHost<Object>(a0)->IsFireExplosion_525AC0());
        },
        .SetO8Timer = [](reg2client::ObjectPtr a0, int16_t a1) -> void { ToHost<Object>(a0)->SetO8Timer_434130(a1); },
        .IsPickup = [](reg2client::ObjectPtr a0) -> bool {
            return static_cast<bool>(ToHost<Object>(a0)->IsPickup_421060());
        },
    },
    .Object_TAny = {},
    .ObjectDefinition = {},
    .ObjectDefinitions = {},
    .Object_3C = {},
    .Object_3C_Pool = {},
    .Object_5C = {
        .NewPhysicsObj = [](reg2client::Object_5CPtr a0, int32_t a1, reg2client::Fix16 a2, reg2client::Fix16 a3,
                            reg2client::Fix16 a4, reg2client::Ang16 a5) -> reg2client::ObjectPtr {
            return reg2client::ObjectPtr(ToHost<Object_5C>(a0)->NewPhysicsObj_5299B0(
                a1, CastVal<::Fix16>(a2), CastVal<::Fix16>(a3), CastVal<::Fix16>(a4), CastVal<::Ang16>(a5)));
        },
        .NewLight = [](reg2client::Object_5CPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2, reg2client::Fix16 a3,
                       int32_t a4, reg2client::Fix16 a5, uint8_t a6) -> reg2client::ObjectPtr {
            return reg2client::ObjectPtr(ToHost<Object_5C>(a0)->NewLight_529A40(
                CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), CastVal<::Fix16>(a3), a4, CastVal<::Fix16>(a5), a6));
        },
        .SetPendingDamageOwner = [](reg2client::Object_5CPtr a0, uint8_t a1) -> uint8_t {
            return static_cast<uint8_t>(ToHost<Object_5C>(a0)->SetPendingDamageOwner_52A210(a1));
        },
        .NewMovingObj = [](reg2client::Object_5CPtr a0, int32_t a1, reg2client::Fix16 a2, reg2client::Fix16 a3,
                           reg2client::Fix16 a4, reg2client::Ang16 a5, reg2client::Ang16 a6, reg2client::Fix16 a7,
                           reg2client::Fix16 a8, reg2client::Fix16 a9) -> reg2client::ObjectPtr {
            return reg2client::ObjectPtr(ToHost<Object_5C>(a0)->NewMovingObj_52A240(
                a1, CastVal<::Fix16>(a2), CastVal<::Fix16>(a3), CastVal<::Fix16>(a4), CastVal<::Ang16>(a5),
                CastVal<::Ang16>(a6), CastVal<::Fix16>(a7), CastVal<::Fix16>(a8), CastVal<::Fix16>(a9)));
        },
        .CreateExplosion = [](reg2client::Object_5CPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                              reg2client::Fix16 a3, reg2client::Ang16 a4, int32_t a5,
                              int32_t a6) -> reg2client::ObjectPtr {
            return reg2client::ObjectPtr(ToHost<Object_5C>(a0)->CreateExplosion_52A3D0(
                CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), CastVal<::Fix16>(a3), CastVal<::Ang16>(a4), a5, a6));
        },
    },
    .Object_8 = {},
    .Object_8_Pool = {},
    .ParticleManager =
        {
            .SpawnBlood = [](reg2client::ParticleManagerPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                             reg2client::Fix16 a3) -> void {
                ToHost<ParticleManager>(a0)->SpawnBlood_53E880(CastVal<::Fix16>(a1), CastVal<::Fix16>(a2),
                                                               CastVal<::Fix16>(a3));
            },
        },
    .Particle_4C = {},
    .Ped = {
        .set_enter_car_as_passenger = [](reg2client::PedPtr a0, int32_t a1) -> void {
            ToHost<Ped>(a0)->set_enter_car_as_passenger_4039B0(a1);
        },
        .set_target_car_door = [](reg2client::PedPtr a0, uint8_t a1) -> void {
            ToHost<Ped>(a0)->set_target_car_door_403A70(a1);
        },
        .IsLawEnforcement = [](reg2client::PedPtr a0) -> bool {
            return static_cast<bool>(ToHost<Ped>(a0)->IsLawEnforcement_45B4E0());
        },
        .SetPlayer = [](reg2client::PedPtr a0, reg2client::PlayerPtr a1, bool a2) -> void {
            ToHost<Ped>(a0)->SetPlayer_45B560(ToHost<Player>(a1), a2);
        },
        .TeleportToCoord = [](reg2client::PedPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2) -> void {
            ToHost<Ped>(a0)->TeleportToCoord_45BC10(CastVal<::Fix16>(a1), CastVal<::Fix16>(a2));
        },
        .SetOnFire = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->SetOnFire(); },
        .PutOutFire = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->PutOutFire(); },
        .SetInvisible = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->SetInvisible(); },
        .SetVisible = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->SetVisible(); },
        .SetInvulnerable = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->SetInvulnerable(); },
        .ClearInvulnerable = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->ClearInvulnerable_45C050(); },
        .RespawnPed = [](reg2client::PedPtr a0, reg2client::gmp_map_zone* a1) -> void {
            ToHost<Ped>(a0)->RespawnPed_45C350(reinterpret_cast<::gmp_map_zone*>(a1));
        },
        .ResetForPlayerRespawn = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->ResetForPlayerRespawn_45C410(); },
        .ChangeNextPedState1 = [](reg2client::PedPtr a0, int32_t a1) -> void {
            ToHost<Ped>(a0)->ChangeNextPedState1_45C500(a1);
        },
        .ChangeNextPedState2 = [](reg2client::PedPtr a0, int32_t a1) -> void {
            ToHost<Ped>(a0)->ChangeNextPedState2_45C540(a1);
        },
        .CancelEnterCarObjective = [](reg2client::PedPtr a0) -> void {
            ToHost<Ped>(a0)->CancelEnterCarObjective_45C5C0();
        },
        .EnterCarAsPassenger = [](reg2client::PedPtr a0, reg2client::CarPtr a1) -> void {
            ToHost<Ped>(a0)->EnterCarAsPassenger_45C7F0(ToHost<Car>(a1));
        },
        .AllocCharB4 = [](reg2client::PedPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                          reg2client::Fix16 a3) -> bool {
            return static_cast<bool>(
                ToHost<Ped>(a0)->AllocCharB4_45C830(CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), CastVal<::Fix16>(a3)));
        },
        .Deallocate = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->Deallocate_45EB60(); },
        .RemovePedWeapons = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->RemovePedWeapons_462510(); },
        .RemoveSecondaryWeapon = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->RemoveSecondaryWeapon_462550(); },
        .SetObjective = [](reg2client::PedPtr a0, int32_t a1, int16_t a2) -> void {
            ToHost<Ped>(a0)->SetObjective(a1, a2);
        },
        .SetObjective2 = [](reg2client::PedPtr a0, int32_t a1, int16_t a2) -> void {
            ToHost<Ped>(a0)->SetObjective2_463830(a1, a2);
        },
        .GetSprite = [](reg2client::PedPtr a0) -> reg2client::SpritePtr {
            return reg2client::SpritePtr(ToHost<Ped>(a0)->GetSprite_46DF50());
        },
        .ForceWeapon = [](reg2client::PedPtr a0, int32_t a1) -> void { ToHost<Ped>(a0)->ForceWeapon_46F600(a1); },
        .GiveWeapon = [](reg2client::PedPtr a0, int32_t a1) -> void { ToHost<Ped>(a0)->GiveWeapon_46F650(a1); },
        .Kill = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->Kill_46F9D0(); },
        .StartPedWalking = [](reg2client::PedPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                              reg2client::Fix16 a3) -> void {
            ToHost<Ped>(a0)->StartPedWalking_470200(CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), CastVal<::Fix16>(a3));
        },
        .SetElectrofingers = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->SetElectrofingers_4A5060(); },
        .ClearElectrofingers = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->ClearElectrofingers_482080(); },
        .IsActive = [](reg2client::PedPtr a0) -> bool { return static_cast<bool>(ToHost<Ped>(a0)->IsActive_433B40()); },
        .reset_ped_group = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->reset_ped_group(); },
        .SetTargetObjectiveCar = [](reg2client::PedPtr a0, reg2client::CarPtr a1) -> void {
            ToHost<Ped>(a0)->SetTargetObjectiveCar(ToHost<Car>(a1));
        },
        .SetPedType = [](reg2client::PedPtr a0, int32_t a1) -> void { ToHost<Ped>(a0)->SetPedType_403920(a1); },
        .get_cam_x = [](reg2client::PedPtr a0) -> reg2client::Fix16 {
            return CastVal<reg2client::Fix16>(ToHost<Ped>(a0)->get_cam_x());
        },
        .get_cam_y = [](reg2client::PedPtr a0) -> reg2client::Fix16 {
            return CastVal<reg2client::Fix16>(ToHost<Ped>(a0)->get_cam_y());
        },
        .get_cam_z = [](reg2client::PedPtr a0) -> reg2client::Fix16 {
            return CastVal<reg2client::Fix16>(ToHost<Ped>(a0)->get_cam_z());
        },
        .get_car = [](reg2client::PedPtr a0) -> reg2client::CarPtr {
            return reg2client::CarPtr(ToHost<Ped>(a0)->get_car_416B60());
        },
        .SetStateInitPending = [](reg2client::PedPtr a0) -> void { ToHost<Ped>(a0)->SetStateInitPending_433B50(); },
        .get_remap = [](reg2client::PedPtr a0) -> int8_t {
            return static_cast<int8_t>(ToHost<Ped>(a0)->get_remap_433BA0());
        },
        .TakeVoiceEvent = [](reg2client::PedPtr a0) -> int32_t {
            return static_cast<int32_t>(ToHost<Ped>(a0)->TakeVoiceEvent_41B0B0());
        },
        .SetVoiceEventIfNotOnFire = [](reg2client::PedPtr a0, int32_t a1) -> void {
            ToHost<Ped>(a0)->SetVoiceEventIfNotOnFire_433DD0(a1);
        },
        .set_health = [](reg2client::PedPtr a0, int16_t a1) -> void { ToHost<Ped>(a0)->set_health_4039A0(a1); },
        .set_occupation = [](reg2client::PedPtr a0, int32_t a1) -> void { ToHost<Ped>(a0)->set_occupation_403970(a1); },
        .SetRemap = [](reg2client::PedPtr a0, const uint8_t& a1) -> void {
            ToHost<Ped>(a0)->SetRemap_433C10(*reinterpret_cast<const ::uint8_t*>(&a1));
        },
        .SetRotation = [](reg2client::PedPtr a0, reg2client::Ang16 a1) -> void {
            ToHost<Ped>(a0)->SetRotation_433C00(CastVal<::Ang16>(a1));
        },
        .IsOnFire = [](reg2client::PedPtr a0) -> bool { return static_cast<bool>(ToHost<Ped>(a0)->IsOnFire_475B50()); },
        .get_objective = [](reg2client::PedPtr a0) -> int32_t {
            return static_cast<int32_t>(ToHost<Ped>(a0)->get_objective_403A80());
        },
        .isDead = [](reg2client::PedPtr a0) -> bool { return static_cast<bool>(ToHost<Ped>(a0)->isDead_403B60()); },
    },
    .PedGroup = {
        .RemovePed = [](reg2client::PedGroupPtr a0, reg2client::PedPtr a1) -> void {
            ToHost<PedGroup>(a0)->RemovePed_4C9970(ToHost<Ped>(a1));
        },
        .add_ped_leader = [](reg2client::PedGroupPtr a0, reg2client::PedPtr a1) -> void {
            ToHost<PedGroup>(a0)->add_ped_leader_4C9B10(ToHost<Ped>(a1));
        },
        .add_ped_to_list = [](reg2client::PedGroupPtr a0, reg2client::PedPtr a1, uint8_t a2) -> void {
            ToHost<PedGroup>(a0)->add_ped_to_list_4C9B30(ToHost<Ped>(a1), a2);
        },
        .New = []() -> reg2client::PedGroupPtr { return reg2client::PedGroupPtr(PedGroup::New_4CB0D0()); },
    },
    .PedListNode = {},
    .PedManager = {
        .SpawnPedAt = [](reg2client::PedManagerPtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2, reg2client::Fix16 a3,
                         uint8_t a4, reg2client::Ang16 a5) -> reg2client::PedPtr {
            return reg2client::PedPtr(ToHost<PedManager>(a0)->SpawnPedAt(
                CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), CastVal<::Fix16>(a3), a4, CastVal<::Ang16>(a5)));
        },
        .SpawnDriver = [](reg2client::PedManagerPtr a0, reg2client::CarPtr a1) -> reg2client::PedPtr {
            return reg2client::PedPtr(ToHost<PedManager>(a0)->SpawnDriver_470B00(ToHost<Car>(a1)));
        },
        .PedById = [](reg2client::PedManagerPtr a0, int32_t a1) -> reg2client::PedPtr {
            return reg2client::PedPtr(ToHost<PedManager>(a0)->PedById(a1));
        },
    },
    .PedPool = {},
    .PedRefTable = {
        .AllocForPed = [](reg2client::PedRefTablePtr a0, int32_t a1) -> uint8_t {
            return static_cast<uint8_t>(ToHost<PedRefTable>(a0)->AllocForPed_59B060(a1));
        },
        .GetPedId = [](reg2client::PedRefTablePtr a0, uint8_t a1) -> int32_t {
            return static_cast<int32_t>(ToHost<PedRefTable>(a0)->GetPedId_420F10(a1));
        },
    },
    .Ped_List =
        {
            .RemovePed_471240 = [](reg2client::Ped_ListPtr a0, reg2client::PedPtr a1) -> void {
                ToHost<Ped_List>(a0)->RemovePed_471240(ToHost<Ped>(a1));
            },
        },
    .Player = {
        .set_in_use = [](reg2client::PlayerPtr a0, bool a1) -> void { ToHost<Player>(a0)->set_in_use_4A5170(a1); },
        .SetDeathType = [](reg2client::PlayerPtr a0, int32_t a1) -> void {
            ToHost<Player>(a0)->SetDeathType_434950(a1);
        },
        .ClearKFWeapon = [](reg2client::PlayerPtr a0) -> void { ToHost<Player>(a0)->ClearKFWeapon_5647D0(); },
        .GetCurrPlayerWeapon = [](reg2client::PlayerPtr a0) -> reg2client::WeaponPtr {
            return reg2client::WeaponPtr(ToHost<Player>(a0)->GetCurrPlayerWeapon_5648F0());
        },
        .AddWeaponWithAmmo = [](reg2client::PlayerPtr a0, int32_t a1, uint8_t a2) -> bool {
            return static_cast<bool>(ToHost<Player>(a0)->AddWeaponWithAmmo_564960(a1, a2));
        },
        .ClearCarWeapons = [](reg2client::PlayerPtr a0) -> void { ToHost<Player>(a0)->ClearCarWeapons_564B60(); },
        .UnloadCarWeapons = [](reg2client::PlayerPtr a0) -> void { ToHost<Player>(a0)->UnloadCarWeapons_564C00(); },
        .RemovePlayerWeapons = [](reg2client::PlayerPtr a0) -> void {
            ToHost<Player>(a0)->RemovePlayerWeapons_564C50();
        },
        .ClearPowerUps = [](reg2client::PlayerPtr a0) -> void { ToHost<Player>(a0)->ClearPowerUps_564CC0(); },
        .ClearPowerUpsExceptJailCard = [](reg2client::PlayerPtr a0) -> void {
            ToHost<Player>(a0)->ClearPowerUpsExceptJailCard_564CF0();
        },
        .CollectPowerUp = [](reg2client::PlayerPtr a0, int32_t a1) -> bool {
            return static_cast<bool>(ToHost<Player>(a0)->CollectPowerUp_564D60(a1));
        },
        .InitPlayerPed = [](reg2client::PlayerPtr a0, reg2client::PedPtr a1) -> void {
            ToHost<Player>(a0)->InitPlayerPed_565490(ToHost<Ped>(a1));
        },
        .SetInputs = [](reg2client::PlayerPtr a0, uint32_t a1) -> void { ToHost<Player>(a0)->SetInputs_565740(a1); },
        .Disconnect = [](reg2client::PlayerPtr a0) -> void { ToHost<Player>(a0)->Disconnect_568730(); },
        .GetPlayerCar = [](reg2client::PlayerPtr a0) -> reg2client::CarPtr {
            return reg2client::CarPtr(ToHost<Player>(a0)->GetPlayerCar_5698E0());
        },
        .IsUser = [](reg2client::PlayerPtr a0) -> bool {
            return static_cast<bool>(ToHost<Player>(a0)->IsUser_41DC70());
        },
        .IsWaitingToRespawn = [](reg2client::PlayerPtr a0, reg2client::PedPtr a1) -> bool {
            auto* self = ToHost<Player>(a0);
            auto* ped = ToHost<Ped>(a1);
            return self->field_28_wasted_or_busted != 0 && self->field_2C8_aux_ped != nullptr &&
                   ped == self->field_2C4_player_ped;
        },
        .get_idx = [](reg2client::PlayerPtr a0) -> uint8_t {
            return static_cast<uint8_t>(ToHost<Player>(a0)->get_idx_4219D0());
        },
    },
    .PlayerScoreTracker =
        {
            .SetMoney = [](reg2client::PlayerScoreTrackerPtr a0, int32_t a1) -> void {
                ToHost<PlayerScoreTracker>(a0)->SetMoney_4A50E0(a1);
            },
        },
    .Police = {},
    .PolicePursuitTarget = {},
    .Pool_Car_306 = {
        .GetFirstUsed = [](reg2client::Pool_Car_306Ptr a0) -> reg2client::CarPtr {
            return reg2client::CarPtr(ToHost<Pool_Car_306>(a0)->field_4_pPrev);
        },
        .PortFree = [](reg2client::Pool_Car_306Ptr a0, int32_t a1) -> int32_t {
            return PoolFreeCount(ToHost<Pool_Car_306>(a0)->field_0_pStart, a1);
        },
        .DeAllocate = [](reg2client::Pool_Car_306Ptr a0, reg2client::CarPtr a1) -> void {
            ToHost<Pool_Car_306>(a0)->DeAllocate(ToHost<Car>(a1));
        },
        .FindAndDeAllocate = [](reg2client::Pool_Car_306Ptr a0, reg2client::CarPtr a1) -> reg2client::CarPtr {
            return reg2client::CarPtr(ToHost<Pool_Car_306>(a0)->FindAndDeAllocate(ToHost<Car>(a1)));
        },
    },
    .Pool_Object_3825 = {
        .GetFirstUsed = [](reg2client::Pool_Object_3825Ptr a0) -> reg2client::ObjectPtr {
            return reg2client::ObjectPtr(ToHost<Pool_Object_3825>(a0)->field_4_pPrev);
        },
        .PortFree = [](reg2client::Pool_Object_3825Ptr a0, int32_t a1) -> int32_t {
            return PoolFreeCount(ToHost<Pool_Object_3825>(a0)->field_0_pStart, a1);
        },
        .DeAllocate = [](reg2client::Pool_Object_3825Ptr a0, reg2client::ObjectPtr a1) -> void {
            ToHost<Pool_Object_3825>(a0)->DeAllocate(ToHost<Object>(a1));
        },
        .FindAndDeAllocate = [](reg2client::Pool_Object_3825Ptr a0, reg2client::ObjectPtr a1) -> reg2client::ObjectPtr {
            return reg2client::ObjectPtr(ToHost<Pool_Object_3825>(a0)->FindAndDeAllocate(ToHost<Object>(a1)));
        },
    },
    .Pool_Particle_4C_500 = {
        .GetFirstUsed = [](reg2client::Pool_Particle_4C_500Ptr a0) -> reg2client::Particle_4CPtr {
            return reg2client::Particle_4CPtr(ToHost<Pool_Particle_4C_500>(a0)->field_4_pPrev);
        },
        .PortFree = [](reg2client::Pool_Particle_4C_500Ptr a0, int32_t a1) -> int32_t {
            return PoolFreeCount(ToHost<Pool_Particle_4C_500>(a0)->field_0_pStart, a1);
        },
        .DeAllocate = [](reg2client::Pool_Particle_4C_500Ptr a0, reg2client::Particle_4CPtr a1) -> void {
            ToHost<Pool_Particle_4C_500>(a0)->DeAllocate(ToHost<Particle_4C>(a1));
        },
        .FindAndDeAllocate = [](reg2client::Pool_Particle_4C_500Ptr a0,
                                reg2client::Particle_4CPtr a1) -> reg2client::Particle_4CPtr {
            return reg2client::Particle_4CPtr(
                ToHost<Pool_Particle_4C_500>(a0)->FindAndDeAllocate(ToHost<Particle_4C>(a1)));
        },
    },
    .Pool_Ped_200 = {
        .GetFirstUsed = [](reg2client::Pool_Ped_200Ptr a0) -> reg2client::PedPtr {
            return reg2client::PedPtr(ToHost<Pool_Ped_200>(a0)->field_4_pPrev);
        },
        .PortFree = [](reg2client::Pool_Ped_200Ptr a0, int32_t a1) -> int32_t {
            return PoolFreeCount(ToHost<Pool_Ped_200>(a0)->field_0_pStart, a1);
        },
        .DeAllocate = [](reg2client::Pool_Ped_200Ptr a0, reg2client::PedPtr a1) -> void {
            ToHost<Pool_Ped_200>(a0)->DeAllocate(ToHost<Ped>(a1));
        },
        .FindAndDeAllocate = [](reg2client::Pool_Ped_200Ptr a0, reg2client::PedPtr a1) -> reg2client::PedPtr {
            return reg2client::PedPtr(ToHost<Pool_Ped_200>(a0)->FindAndDeAllocate(ToHost<Ped>(a1)));
        },
    },
    .Pool_ScriptThread_8 = {
        .GetFirstUsed = [](reg2client::Pool_ScriptThread_8Ptr a0) -> reg2client::ScriptThreadPtr {
            return reg2client::ScriptThreadPtr(ToHost<Pool_ScriptThread_8>(a0)->field_4_pPrev);
        },
        .PortFree = [](reg2client::Pool_ScriptThread_8Ptr a0, int32_t a1) -> int32_t {
            return PoolFreeCount(ToHost<Pool_ScriptThread_8>(a0)->field_0_pStart, a1);
        },
        .DeAllocate = [](reg2client::Pool_ScriptThread_8Ptr a0, reg2client::ScriptThreadPtr a1) -> void {
            auto* pool = ToHost<Pool_ScriptThread_8>(a0);
            auto* item = ToHost<ScriptThread>(a1);
            item->mpNext = pool->field_0_pStart;
            pool->field_0_pStart = item;
        },
        .FindAndDeAllocate = [](reg2client::Pool_ScriptThread_8Ptr a0,
                                reg2client::ScriptThreadPtr a1) -> reg2client::ScriptThreadPtr {
            auto* pool = ToHost<Pool_ScriptThread_8>(a0);
            auto* target = ToHost<ScriptThread>(a1);
            ScriptThread* prev = nullptr;
            for (ScriptThread* cur = pool->field_4_pPrev; cur != nullptr; prev = cur, cur = cur->mpNext)
            {
                if (cur == target)
                {
                    if (prev)
                        prev->mpNext = cur->mpNext;
                    else
                        pool->field_4_pPrev = cur->mpNext;
                    cur->mpNext = pool->field_0_pStart;
                    pool->field_0_pStart = cur;
                    return reg2client::ScriptThreadPtr(cur);
                }
            }
            return reg2client::ScriptThreadPtr(nullptr);
        },
    },
    .Pool_Weapon_255 = {
        .GetFirstUsed = [](reg2client::Pool_Weapon_255Ptr a0) -> reg2client::WeaponPtr {
            return reg2client::WeaponPtr(ToHost<Pool_Weapon_255>(a0)->field_4_pPrev);
        },
        .PortFree = [](reg2client::Pool_Weapon_255Ptr a0, int32_t a1) -> int32_t {
            return PoolFreeCount(ToHost<Pool_Weapon_255>(a0)->field_0_pStart, a1);
        },
        .DeAllocate = [](reg2client::Pool_Weapon_255Ptr a0, reg2client::WeaponPtr a1) -> void {
            ToHost<Pool_Weapon_255>(a0)->DeAllocate(ToHost<Weapon>(a1));
        },
        .FindAndDeAllocate = [](reg2client::Pool_Weapon_255Ptr a0, reg2client::WeaponPtr a1) -> reg2client::WeaponPtr {
            return reg2client::WeaponPtr(ToHost<Pool_Weapon_255>(a0)->FindAndDeAllocate(ToHost<Weapon>(a1)));
        },
    },
    .PoolBasic_Char_400 =
        {
            .PortFree = [](reg2client::PoolBasic_Char_400Ptr a0, int32_t a1) -> int32_t {
                return PoolFreeCount(ToHost<PoolBasic_Char_400>(a0)->field_0_pHead, a1);
            },
        },
    .PoolBasic_GridCell_6000 =
        {
            .PortFree = [](reg2client::PoolBasic_GridCell_6000Ptr a0, int32_t a1) -> int32_t {
                return PoolFreeCount(ToHost<PoolBasic_GridCell_6000>(a0)->field_0_pHead, a1);
            },
        },
    .PoolBasic_GridSpriteLink_4096 =
        {
            .PortFree = [](reg2client::PoolBasic_GridSpriteLink_4096Ptr a0, int32_t a1) -> int32_t {
                return PoolFreeCount(ToHost<PoolBasic_GridSpriteLink_4096>(a0)->field_0_pHead, a1);
            },
        },
    .PoolBasic_Object_3C_385 =
        {
            .PortFree = [](reg2client::PoolBasic_Object_3C_385Ptr a0, int32_t a1) -> int32_t {
                return PoolFreeCount(ToHost<PoolBasic_Object_3C_385>(a0)->field_0_pHead, a1);
            },
        },
    .PoolBasic_Object_8_1101 =
        {
            .PortFree = [](reg2client::PoolBasic_Object_8_1101Ptr a0, int32_t a1) -> int32_t {
                return PoolFreeCount(ToHost<PoolBasic_Object_8_1101>(a0)->field_0_pHead, a1);
            },
        },
    .PoolBasic_Sprite_5031 =
        {
            .PortFree = [](reg2client::PoolBasic_Sprite_5031Ptr a0, int32_t a1) -> int32_t {
                return PoolFreeCount(ToHost<PoolBasic_Sprite_5031>(a0)->field_0_pHead, a1);
            },
        },
    .PoolBasic_SpriteShape_5031 =
        {
            .PortFree = [](reg2client::PoolBasic_SpriteShape_5031Ptr a0, int32_t a1) -> int32_t {
                return PoolFreeCount(ToHost<PoolBasic_SpriteShape_5031>(a0)->field_0_pHead, a1);
            },
        },
    .PoolBasic_Trailer_10 =
        {
            .PortFree = [](reg2client::PoolBasic_Trailer_10Ptr a0, int32_t a1) -> int32_t {
                return PoolFreeCount(ToHost<PoolBasic_Trailer_10>(a0)->field_0_pHead, a1);
            },
        },
    .PublicTransport = {
        .GetTrainSpeed = [](reg2client::PublicTransportPtr a0, reg2client::CarPtr a1, reg2client::Fix16* a2) -> bool {
            return static_cast<bool>(
                ToHost<PublicTransport>(a0)->GetTrainSpeed_579B90(ToHost<Car>(a1), reinterpret_cast<::Fix16*>(a2)));
        },
        .GetTrainFromCarExcludingLeadCar = [](reg2client::PublicTransportPtr a0,
                                              reg2client::CarPtr a1) -> reg2client::TrainPtr {
            return reg2client::TrainPtr(
                ToHost<PublicTransport>(a0)->GetTrainFromCarExcludingLeadCar_57B6A0(ToHost<Car>(a1)));
        },
    },
    .RollingDigitCounter =
        {
            .SetValueClamped = [](reg2client::RollingDigitCounterPtr a0, int32_t a1) -> void {
                ToHost<RollingDigitCounter>(a0)->SetValueClamped_4A50B0(a1);
            },
        },
    .STexture = {},
    .ScriptManager =
        {
            .GetBasePointer = [](reg2client::ScriptManagerPtr a0, uint16_t a1) -> reg2client::SCR_CMD_HEADER* {
                return reinterpret_cast<reg2client::SCR_CMD_HEADER*>(
                    ToHost<ScriptManager>(a0)->GetBasePointer_512770(a1));
            },
        },
    .ScriptThread = {},
    .ScriptThreadPool = {},
    .SoundPosEntry = {},
    .Sprite = {
        .get_remap = [](reg2client::SpritePtr a0) -> int16_t {
            return static_cast<int16_t>(ToHost<Sprite>(a0)->get_remap_41C1F0());
        },
        .SetRemap = [](reg2client::SpritePtr a0, int16_t a1) -> void { ToHost<Sprite>(a0)->SetRemap(a1); },
        .ResolveCollisionWithCarPedOrObject = [](reg2client::SpritePtr a0) -> void {
            ToHost<Sprite>(a0)->ResolveCollisionWithCarPedOrObject_5A2A30();
        },
        .AttachSprite = [](reg2client::SpritePtr a0, reg2client::SpritePtr a1, reg2client::Fix16 a2,
                           reg2client::Fix16 a3, reg2client::Ang16 a4) -> void {
            ToHost<Sprite>(a0)->AttachSprite_5A3100(ToHost<Sprite>(a1), CastVal<::Fix16>(a2), CastVal<::Fix16>(a3),
                                                    CastVal<::Ang16>(a4));
        },
        .SetPaletteSprites = [](reg2client::SpritePtr a0) -> void { ToHost<Sprite>(a0)->SetPaletteSprites_420700(); },
        .GetType = [](reg2client::SpritePtr a0) -> int32_t {
            return static_cast<int32_t>(ToHost<Sprite>(a0)->GetType_416B40());
        },
        .AsCar = [](reg2client::SpritePtr a0) -> reg2client::CarPtr {
            return reg2client::CarPtr(ToHost<Sprite>(a0)->AsCar_40FEB0());
        },
        .AsCharB4 = [](reg2client::SpritePtr a0) -> reg2client::CharPtr {
            return reg2client::CharPtr(ToHost<Sprite>(a0)->AsCharB4_40FEA0());
        },
        .IsObject2CType = [](reg2client::SpritePtr a0) -> bool {
            return static_cast<bool>(ToHost<Sprite>(a0)->IsObject2CType_40FE80());
        },
        .AsObject2C = [](reg2client::SpritePtr a0) -> reg2client::ObjectPtr {
            return reg2client::ObjectPtr(ToHost<Sprite>(a0)->AsObject2C_40FEC0());
        },
        .set_ang_lazy = [](reg2client::SpritePtr a0, reg2client::Ang16 a1) -> void {
            ToHost<Sprite>(a0)->set_ang_lazy_420690(CastVal<::Ang16>(a1));
        },
        .set_xyz_lazy = [](reg2client::SpritePtr a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                           reg2client::Fix16 a3) -> void {
            ToHost<Sprite>(a0)->set_xyz_lazy_420600(CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), CastVal<::Fix16>(a3));
        },
        .set_z_lazy = [](reg2client::SpritePtr a0, reg2client::Fix16 a1) -> void {
            ToHost<Sprite>(a0)->set_z_lazy_420660(CastVal<::Fix16>(a1));
        },
        .SetDrawLayer = [](reg2client::SpritePtr a0, int32_t a1) -> void {
            ToHost<Sprite>(a0)->SetDrawLayer_40F7B0(a1);
        },
    },
    .SpriteGrid = {
        .GetCollideListAt = [](reg2client::SpriteGridPtr a0, int32_t a1, int32_t a2) -> reg2client::GridSpriteLinkPtr {
            return reg2client::GridSpriteLinkPtr(ToHost<SpriteGrid>(a0)->GetCollideListAt_446820(a1, a2));
        },
        .AddToSingleBucket = [](reg2client::SpriteGridPtr a0, reg2client::SpritePtr a1) -> void {
            ToHost<SpriteGrid>(a0)->AddToSingleBucket_477AE0(ToHost<Sprite>(a1));
        },
        .Remove = [](reg2client::SpriteGridPtr a0, reg2client::SpritePtr a1) -> void {
            ToHost<SpriteGrid>(a0)->Remove_477B00(ToHost<Sprite>(a1));
        },
        .AddToRegionBuckets = [](reg2client::SpriteGridPtr a0, reg2client::SpritePtr a1) -> void {
            ToHost<SpriteGrid>(a0)->AddToRegionBuckets_477B20(ToHost<Sprite>(a1));
        },
        .RemoveFromRegionBuckets = [](reg2client::SpriteGridPtr a0, reg2client::SpritePtr a1) -> void {
            ToHost<SpriteGrid>(a0)->RemoveFromRegionBuckets_477B60(ToHost<Sprite>(a1));
        },
    },
    .SpriteList = {
        .GetSpriteForModel = [](reg2client::SpriteListPtr a0, int32_t a1) -> reg2client::AttachedSpritePtr {
            return reg2client::AttachedSpritePtr(ToHost<SpriteList>(a0)->GetSpriteForModel_5A6A50(a1));
        },
        .DestroyAllAttached = [](reg2client::SpriteListPtr a0) -> void {
            ToHost<SpriteList>(a0)->DestroyAllAttached_5A6BB0();
        },
        .DestroyAllSprites = [](reg2client::SpriteListPtr a0) -> void {
            ToHost<SpriteList>(a0)->DestroyAllSprites_5A7010();
        },
        .ExpireAttachedFlames = [](reg2client::SpriteListPtr a0) -> void {
            ToHost<SpriteList>(a0)->ExpireAttachedFlames_5A71F0();
        },
    },
    .SpriteList_4_dtor = {},
    .SpritePool = {},
    .SpriteShape = {},
    .SpriteShapePool =
        {
            .Remove = [](reg2client::SpriteShapePoolPtr a0, reg2client::SpriteShapePtr a1) -> void {
                ToHost<SpriteShapePool>(a0)->Remove(ToHost<SpriteShape>(a1));
            },
        },
    .TagGame = {
        .SetNewFugitive = [](reg2client::TagGamePtr a0, reg2client::PlayerPtr a1) -> void {
            ToHost<TagGame>(a0)->SetNewFugitive_516590(ToHost<Player>(a1));
        },
        .ExecuteGamemodeTick = [](reg2client::TagGamePtr a0) -> void {
            ToHost<TagGame>(a0)->ExecuteGamemodeTick_516660();
        },
        .UpdateFugitive = [](reg2client::TagGamePtr a0, reg2client::PlayerPtr a1, reg2client::PlayerPtr a2) -> void {
            ToHost<TagGame>(a0)->UpdateFugitive_516740(ToHost<Player>(a1), ToHost<Player>(a2));
        },
        .IsTagGame = [](reg2client::TagGamePtr a0) -> bool {
            return static_cast<bool>(ToHost<TagGame>(a0)->IsTagGame_434B20());
        },
    },
    .TextTable =
        {
            .Find = [](reg2client::TextTablePtr a0, const char* a1) -> wchar_t* {
                return ToHost<TextTable>(a0)->Find_5B5F90(a1);
            },
        },
    .TrafficLight =
        {
            .UpdateLightsFromPhase = [](reg2client::TrafficLightPtr a0, uint8_t a1) -> void {
                ToHost<TrafficLight>(a0)->UpdateLightsFromPhase_5C27A0(a1);
            },
        },
    .TrafficLights = {},
    .Trailer = {},
    .TrailerPool = {},
    .Train = {
        .ReassignTrainHead = [](reg2client::TrainPtr a0) -> void { ToHost<Train>(a0)->ReassignTrainHead_578030(); },
        .DecrementState = [](reg2client::TrainPtr a0) -> void { ToHost<Train>(a0)->DecrementState_5781F0(); },
    },
    .TrainStation = {},
    .Weapon = {
        .set_pPed = [](reg2client::WeaponPtr a0, reg2client::PedPtr a1) -> void {
            ToHost<Weapon>(a0)->set_pPed_4CCA10(ToHost<Ped>(a1));
        },
        .TakeShotFired = [](reg2client::WeaponPtr a0) -> bool {
            return static_cast<bool>(ToHost<Weapon>(a0)->TakeShotFired_41CC80());
        },
    },
    .WeaponManager = {
        .find = [](reg2client::WeaponManagerPtr a0, reg2client::CarPtr a1, int32_t a2) -> reg2client::WeaponPtr {
            return reg2client::WeaponPtr(ToHost<WeaponManager>(a0)->find_5E3D20(ToHost<Car>(a1), a2));
        },
        .add_car_weapon = [](reg2client::WeaponManagerPtr a0, int32_t a1, uint8_t a2, reg2client::CarPtr a3) -> bool {
            return ToHost<WeaponManager>(a0)->allocate_5E3D50(a1, a2, ToHost<Car>(a3));
        },
    },
    .WeaponPool = {},
    .cSampleManager = {
        .GetSampleLength = [](reg2client::cSampleManagerPtr a0, int32_t a1) -> int32_t {
            return static_cast<int32_t>(ToHost<cSampleManager>(a0)->GetSampleLength_58DC70(a1));
        },
        .PortBankLoaded = [](reg2client::cSampleManagerPtr a0) -> bool {
            return ToHost<cSampleManager>(a0)->field_A4_bLoaded;
        },
    },
    .gmp_zone_list = {},
    .gtx_0x106C = {
        .IsRemappedWaterTile = [](reg2client::gtx_0x106CPtr a0, uint16_t a1) -> bool {
            return static_cast<bool>(ToHost<gtx_0x106C>(a0)->IsRemappedWaterTile_49E540(a1));
        },
        .get_car_info_5AA3B0 = [](reg2client::gtx_0x106CPtr a0, uint8_t a1) -> reg2client::car_info* {
            return reinterpret_cast<reg2client::car_info*>(ToHost<gtx_0x106C>(a0)->get_car_info_5AA3B0(a1));
        },
        .GetPaletteBaseOfType = [](reg2client::gtx_0x106CPtr a0, int32_t a1) -> int16_t {
            return static_cast<int16_t>(ToHost<gtx_0x106C>(a0)->GetPaletteBaseOfType_5AA560(a1));
        },
        .does_car_exist = [](reg2client::gtx_0x106CPtr a0, uint8_t a1) -> bool {
            return static_cast<bool>(ToHost<gtx_0x106C>(a0)->does_car_exist(a1));
        },
        .get_car_info_4BF1F0 = [](reg2client::gtx_0x106CPtr a0, uint8_t a1) -> reg2client::car_info* {
            return reinterpret_cast<reg2client::car_info*>(ToHost<gtx_0x106C>(a0)->get_car_info_4BF1F0(a1));
        },
    },
    .rng =
        {
            .get_cur_rng = [](reg2client::rngPtr a0) -> int32_t {
                return static_cast<int32_t>(ToHost<rng>(a0)->get_cur_rng_41CFE0());
            },
        },
    .root_sound = {
        .DestroySoundObj = [](reg2client::root_soundPtr a0, reg2client::SoundObject* a1) -> reg2client::SoundObject* {
            return reinterpret_cast<reg2client::SoundObject*>(
                ToHost<root_sound>(a0)->DestroySoundObj_40FE60(reinterpret_cast<::SoundObject*>(a1)));
        },
        .PlayVoice = [](reg2client::root_soundPtr a0, int32_t a1) -> void {
            ToHost<root_sound>(a0)->PlayVoice_40F090(a1);
        },
    },
    .sound_0x68 = {},
    .sound_obj = {
        .ProcessType10_Vocals = [](reg2client::sound_objPtr a0) -> void {
            ToHost<sound_obj>(a0)->ProcessType10_Vocals_418CA0();
        },
        .IncrementAudioEntitiesAge = [](reg2client::sound_objPtr a0) -> void {
            ToHost<sound_obj>(a0)->IncrementAudioEntitiesAge_41A6F0();
        },
        .InterrogateAudioEntities = [](reg2client::sound_objPtr a0) -> void {
            ToHost<sound_obj>(a0)->InterrogateAudioEntities_41A730();
        },
        .AddSampleToRequestedQueue = [](reg2client::sound_objPtr a0) -> void {
            ToHost<sound_obj>(a0)->AddSampleToRequestedQueue_41A850();
        },
        .ClearRequestedQueue = [](reg2client::sound_objPtr a0) -> void {
            ToHost<sound_obj>(a0)->ClearRequestedQueue_41B700();
        },
        .GenerateIntegerRandomNumberTable = [](reg2client::sound_objPtr a0) -> void {
            ToHost<sound_obj>(a0)->GenerateIntegerRandomNumberTable_41BA90();
        },
    },
};

const reg2client::FunctionTable kFunctions = {
    .DrawFigure =
        [](int32_t a0, int16_t a1, reg2client::Fix16 a2, reg2client::Fix16 a3, reg2client::Ang16 a4,
           reg2client::Fix16 a5, const int32_t& a6, int16_t a7, int32_t a8, uint8_t a9, bool a10) {
            DrawFigure_5D7EC0(a0, a1, CastVal<::Fix16>(a2), CastVal<::Fix16>(a3), CastVal<::Ang16>(a4),
                              CastVal<::Fix16>(a5), a6, a7, a8, a9, a10);
        },
    .DrawString =
        [](const wchar_t* a0, reg2client::Fix16 a1, reg2client::Fix16 a2, uint16_t a3, reg2client::Fix16 a4,
           const int32_t& a5, uint16_t a6, int32_t a7, uint8_t a8) {
            DrawText_5D8A10(a0, CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), a3, CastVal<::Fix16>(a4), a5, a6, a7, a8);
        },
    .DrawStringScaled = [](const wchar_t* a0, reg2client::Fix16 a1, reg2client::Fix16 a2,
                           uint16_t a3) { DrawTextScaled_5D77A0(a0, CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), a3); },
    .DrawStringScaledPalette =
        [](const wchar_t* a0, reg2client::Fix16 a1, reg2client::Fix16 a2, uint16_t a3, const int32_t& a4, uint16_t a5,
           int32_t a6,
           uint8_t a7) { DrawText_5D7720(a0, CastVal<::Fix16>(a1), CastVal<::Fix16>(a2), a3, a4, a5, a6, a7); },
    .GetLineSpacingFromFontType = [](uint16_t a0) -> int32_t { return GetLineSpacingFromFontType_5D7700(a0); },
    .PortSetNetworkCameraZoom = [](int32_t /*zoom*/) {},
    .PortUiX = [](reg2client::Fix16 x) -> reg2client::Fix16 { return x; },
    .PortUiY = [](reg2client::Fix16 y) -> reg2client::Fix16 { return y; },
    .ReturnAngleFromRoadDirection = [](int32_t& a0) -> reg2client::Ang16 {
        return CastVal<reg2client::Ang16>(ReturnAngleFromRoadDirection_4F7940(a0));
    },
};

} // namespace

auto BuildReg2Game() -> const reg2client::Game&
{
    static const reg2client::Game kGame = {
        .layouts = kLayouts,
        .ops = kOps,
        .globals = kGlobals,
        .functions = kFunctions,
        .sinTable = reinterpret_cast<const reg2client::Fix16*>(gSin_table_667A80),
        .cosTable = reinterpret_cast<const reg2client::Fix16*>(gCos_table_669260),
        .soundChannels = 16,
    };
    return kGame;
}

} // namespace PortReg2Multiplayer
#pragma clang diagnostic pop
// NOLINTEND
