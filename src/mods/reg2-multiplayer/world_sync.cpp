#include "mods/reg2-multiplayer/world_sync.h"

#include "mods/reg2-multiplayer/client_policy.h"
#include "mods/reg2-multiplayer/reconcile.h"
#include "mods/reg2-multiplayer/session.h"
#include "mods/reg2-multiplayer/types.h"
#if GTA2_RADAR
#include "radar/map/pause_map.h"
#include "radar/radar_layout.h"
#endif
#if GTA2_DUAL_SCREEN
#include "dual-screen/dual_screen.h"
#endif
#include "rendering/frame.h"
#include "rendering/rendering.h"
#include "rendering/view.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wold-style-cast"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wswitch"
#include <reg2_schema/schema.hpp>
#pragma clang diagnostic pop

#include "Car.hpp"
#include "CarPhysics.hpp"
#include "Char_Pool.hpp"
#include "Game.hpp"
#include "GameSession.hpp"
#include "Hud.hpp"
#include "NetPlay.hpp"
#include "NetUi.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "ScriptManager.hpp"
#include "ScriptThread.hpp"
#include "SpriteGrid.hpp"
#include "Weapon.hpp"
#include "char.hpp"
#include "debug.hpp"
#include "input_bits.hpp"
#include "network_data.hpp"
#include "sprite.hpp"

#include <android/log.h>

#include <array>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <optional>
#include <string>
#include <variant>

EXTERN_GLOBAL(u8, gNetworkPlayerIdx_6F56C8);
EXTERN_GLOBAL(Network_PlayerInputs, gCurrentNetInputs_6F57D8);
EXTERN_GLOBAL(NetworkGameSettings, gNetworkGameSettings_707098);

namespace PortMultiplayer {
namespace {

static_assert(kClientAllowedScriptOpcodes[0].raw == SCRCMD_LEVELSTART);
static_assert(kClientAllowedScriptOpcodes[1].raw == SCRCMD_LEVELEND);
static_assert(kClientAllowedScriptOpcodes[2].raw == SCRCMD_START_EXEC);
static_assert(kClientAllowedScriptOpcodes[3].raw == SCRCMD_STOP_EXEC);
static_assert(kClientAllowedScriptOpcodes[4].raw == SCRCMD_SET_AMBIENT);
static_assert(kClientAllowedScriptOpcodes[5].raw == SCRCMD_PUT_CAR_ON_TRAILER);
static_assert(kClientAllowedScriptOpcodes[6].raw == SCRCMD_CREATE_SOUND);
static_assert(kClientAllowedScriptOpcodes[7].raw == SCRCMD_SET_SHADING_LEV);

bool IsLevelStartRunning() {
    if (miss2_0x11C_Pool_6F8064 == nullptr || gScriptManager_6F8060 == nullptr) {
        return false;
    }
    for (ScriptThread* t = miss2_0x11C_Pool_6F8064->field_0_pool.field_4_pPrev; t != nullptr; t = t->mpNext) {
        const SCR_CMD_HEADER* next = gScriptManager_6F8060->GetBasePointer_512770(t->field_4_next_cmd);
        if (t->field_118_in_level_start ||
            (next != nullptr && next->field_2_type == SCRCMD_LEVELSTART && t->field_10_stopped != 1)) {
            return true;
        }
    }
    return false;
}

void ApplySkipFlags(ClientSkipFlags flags) {
    bSkip_recycling_67D575 = flags.skipRecycling;
    bSkip_dummies_67D4EF = flags.skipDummies;
    bSkip_mission_67D4E5 = flags.skipMission;
    bSkip_police_67D4F9 = flags.skipPolice;
    bSkip_fire_engines_67D53A = flags.skipFireEngines;
    bSkip_ambulance_67D6C9 = flags.skipAmbulance;
    bSkip_buses_67D558 = flags.skipBuses;
}

void ProtectPlayerCars() {
    if (gGame_0x40_67E008 == nullptr) {
        return;
    }
    for (u8 i = 0; i < MAX_PLAYERS; ++i) {
        Player* player = gGame_0x40_67E008->GetPlayer_4219E0(i);
        Ped* ped = player != nullptr ? player->field_2C4_player_ped : nullptr;
        if (ped == nullptr) {
            continue;
        }
        const std::array<Car*, 2> cars{ped->field_16C_car, ped->field_150_target_objective_car};
        for (Car* car : cars) {
            if (car != nullptr && car->field_88_despawn_status != car_despawn_status::active_1) {
                car->field_88_despawn_status = car_despawn_status::active_1;
            }
        }
    }
}

struct ReplicaCar {
    uint32_t netId = 0;
    Car* car = nullptr;
    s32 carId = 0;
    uint32_t lastSeenTick = 0;
};

struct ReplicaPed {
    uint32_t netId = 0;
    Ped* ped = nullptr;
    u32 pedId = 0;
    uint32_t lastSeenTick = 0;
};

std::array<std::optional<ReplicaCar>, kMaxNetCars> g_replica_cars{};
std::array<std::optional<ReplicaPed>, kMaxNetPeds> g_replica_peds{};
std::array<PredictedSample, kPredictionRingSize> g_pred_history{};
std::array<std::optional<uint8_t>, net::kMaxPlayers> g_last_death_events{};
SnapshotJitterBuffer g_jitter_buffer{};
std::optional<SlotMap> g_slot_map{};
CommandClock g_cmd_clock{};
double g_render_tick = 0.0;
uint32_t g_last_reconciled_tick = 0;
uint32_t g_ignore_reconcile_until_tick = 0;
uint32_t g_car_mismatch_ticks = 0;
uint32_t g_sync_log_frames = 0;
uint32_t g_phantom_sweep_frames = 0;
uint32_t g_dbg_nudges = 0;
uint32_t g_dbg_shifts = 0;
uint32_t g_dbg_teleports = 0;
uint32_t g_dbg_pred_misses = 0;
bool g_announced_objective = false;
bool g_allow_player_kill = false;
bool g_allow_kill_notice = false;
std::atomic<bool> g_overlay_open{false};

void CopyAsciiToWide(const char* src, wchar_t* dst, size_t dstCount) {
    if (dstCount == 0) {
        return;
    }
    size_t i = 0;
    for (; i + 1 < dstCount && src[i] != '\0'; ++i) {
        dst[i] = static_cast<wchar_t>(static_cast<unsigned char>(src[i]));
    }
    dst[i] = L'\0';
}

void KeepPlayerArrows(Player* localPlayer) {
    if (gHud_2B00_706620 == nullptr || gGame_0x40_67E008 == nullptr) {
        return;
    }
    Hud_Arrow_7C_Array& arrows = gHud_2B00_706620->field_1F18_arrows;
    bool missing = false;
    for (u8 i = 0; i < MAX_PLAYERS; ++i) {
        Player* p = gGame_0x40_67E008->GetPlayer_4219E0(i);
        if (p == nullptr || p == localPlayer || p->field_2C4_player_ped == nullptr) {
            continue;
        }
        bool found = false;
        for (Hud_Arrow& a : arrows.field_0_array) {
            const ArrowTrace& t = a.field_18_targets.field_18_primary_target;
            const bool mine = a.field_18_targets.field_10_gang_info.field_6_in_use &&
                              t.field_10_target_type == ArrowTargetType::Player_6 && t.field_C_player == p;
            if (mine) {
                found = true;
                if (a.field_18_targets.field_2C_arrow_sprt_idx == 0) {
                    a.SetPlayerArrowColour_5D0DC0(p->field_2C4_player_ped);
                }
                break;
            }
        }
        if (!found) {
            missing = true;
        }
    }
    if (missing) {
        arrows.CreatePlayerArrows_5D1350();
    }
}

void MovePedInGrid(Ped* ped, Fix16 x, Fix16 y, Fix16 z, Ang16 rot) {
    if (ped == nullptr || ped->field_168_game_object == nullptr) {
        return;
    }
    Sprite* s = ped->field_168_game_object->field_80_sprite_ptr;
    if (s == nullptr) {
        return;
    }
    if (s->field_14_xy.x == x && s->field_14_xy.y == y && s->field_1C_zpos == z && s->field_0_rotation == rot) {
        return;
    }
    if (gSpriteGrid_1_679208 != nullptr) {
        gSpriteGrid_1_679208->RemoveFromRegionBuckets_477B60(s);
    }
    s->set_xyz_lazy_420600(x, y, z);
    s->set_ang_lazy_420690(rot);
    ped->SetRotation_433C00(rot);
    if (gSpriteGrid_1_679208 != nullptr) {
        gSpriteGrid_1_679208->AddToRegionBuckets_477B20(s);
    }
    ped->field_1AC_cam.x = x;
    ped->field_1AC_cam.y = y;
    ped->field_1AC_cam.z = z;
}

void MoveCarInGrid(Car* car, Fix16 x, Fix16 y, Fix16 z, Ang16 rot) {
    if (car == nullptr || car->field_50_car_sprite == nullptr) {
        return;
    }
    if (car->field_88_despawn_status >= car_despawn_status::despawning_5) {
        return;
    }
    Sprite* s = car->field_50_car_sprite;
    if (s->field_14_xy.x == x && s->field_14_xy.y == y && s->field_1C_zpos == z && s->field_0_rotation == rot) {
        return;
    }
    if (gSpriteGrid_1_679208 != nullptr) {
        gSpriteGrid_1_679208->RemoveFromRegionBuckets_477B60(s);
    }
    s->set_xyz_lazy_420600(x, y, z);
    s->set_ang_lazy_420690(rot);
    if (CarPhysics* m = car->field_58_physics) {
        const Fix16 steer = m->field_78_pointing_ang_rad;
        m->SetSprite_563560(s);
        m->field_78_pointing_ang_rad = steer;
    }
    if (gSpriteGrid_1_679208 != nullptr) {
        gSpriteGrid_1_679208->AddToRegionBuckets_477B20(s);
    }
}

bool IsTrainModelId(uint8_t model) {
    return model == car_model_enum::TRAIN || model == car_model_enum::TRAINCAB ||
           model == car_model_enum::TRAINFB || model == car_model_enum::boxcar;
}

bool IsCarMapped(const Car* car) {
    for (const auto& slot : g_replica_cars) {
        if (slot.has_value() && slot->car == car && slot->car->field_6C_car_id == slot->carId) {
            return true;
        }
    }
    return false;
}

Car* AdoptNearbyCar(const NetCarState& cs) {
    if (gCar_BC_Pool_67792C == nullptr) {
        return nullptr;
    }
    constexpr int32_t kAdoptRadiusRaw = 4 << 14;
    for (Car* c = gCar_BC_Pool_67792C->field_0_pool.field_4_pPrev; c != nullptr; c = c->mpNext) {
        if (c->field_50_car_sprite == nullptr || c->field_88_despawn_status >= car_despawn_status::despawning_5 ||
            c->field_84_car_info_idx != static_cast<s32>(cs.model) || IsCarMapped(c)) {
            continue;
        }
        const Sprite* sp = c->field_50_car_sprite;
        if (AbsDiff(sp->field_14_xy.x.mValue, cs.pose.pos.x) <= kAdoptRadiusRaw &&
            AbsDiff(sp->field_14_xy.y.mValue, cs.pose.pos.y) <= kAdoptRadiusRaw) {
            c->CancelDespawn_4215F0();
            return c;
        }
    }
    return nullptr;
}

void SyncPlayerPowerUps(Player* p, Ped* ped, const NetPlayerState& ps) {
    static_assert(kPowerUpCount == GTA2_COUNTOF(p->field_6F4_power_up_timers));
    for (size_t k = 0; k < kPowerUpCount; ++k) {
        const u16 now = ps.powerUpTimers[k];
        if ((p->field_6F4_power_up_timers[k] == 0) != (now == 0)) {
            if (k == static_cast<size_t>(power_up_indices::Electrofingers_9)) {
                if (now != 0) {
                    ped->SetElectrofingers_4A5060();
                } else {
                    ped->ClearElectrofingers_482080();
                }
            } else if (k == static_cast<size_t>(power_up_indices::Invisibility_11)) {
                if (now != 0) {
                    ped->SetInvisible();
                } else {
                    ped->SetVisible();
                }
            } else if (k == static_cast<size_t>(power_up_indices::Invulnerability_6)) {
                if (now != 0) {
                    ped->SetInvulnerable();
                } else {
                    ped->ClearInvulnerable_45C050();
                }
            }
        }
        p->field_6F4_power_up_timers[k] = now;
    }
}

void SyncPlayerWeapon(Player* p, Ped* ped, const NetPlayerState& ps, bool isLocal) {
    if (p == nullptr || ped == nullptr) {
        return;
    }
    SyncPlayerPowerUps(p, ped, ps);
    ped->field_20A_wanted_points = ps.wantedPoints;
    if ((ps.state & reg2_schema::kPlayerOnFire) == 0 && ped->field_21C_bf.bOnFire) {
        ped->PutOutFire();
    }
    if (isLocal) {
        // Avoid ammo rubber-banding while firing: only sync crate pickups (ammo increased),
        // empty weapon, or large drift (> 15 rounds), and never clobber local reload timer.
        const int idx = static_cast<int>(ps.weapon) - 1;
        if (ps.weapon >= 1 && idx >= 0 && idx < 28 && p->field_718_weapons[idx] != nullptr) {
            Weapon* w = p->field_718_weapons[idx];
            const int32_t diff = static_cast<int32_t>(ps.weaponAmmo) - static_cast<int32_t>(w->field_0_ammo);
            if (ps.weaponAmmo == 0 || diff > 0 || diff < -15) {
                w->field_0_ammo = ps.weaponAmmo;
            }
            if (p->field_788_curr_weapon_idx < 0 && ps.weaponAmmo > 0) {
                p->field_788_curr_weapon_idx = static_cast<s16>(idx);
                ped->field_170_selected_weapon = w;
            }
        }
        return;
    }
    if (ps.weapon == 0) {
        p->field_788_curr_weapon_idx = -1;
        ped->field_170_selected_weapon = nullptr;
        return;
    }
    const int idx = static_cast<int>(ps.weapon) - 1;
    if (idx >= 0 && idx < 28 && p->field_718_weapons[idx] != nullptr) {
        Weapon* w = p->field_718_weapons[idx];
        w->field_0_ammo = ps.weaponAmmo > 0 ? ps.weaponAmmo : 1;
        if ((ps.buttons & input_bit::Attack) == 0) {
            w->field_2_reload_timer = ps.reloadTimer;
        }
        p->field_788_curr_weapon_idx = static_cast<s16>(idx);
        ped->field_170_selected_weapon = w;
    }
}

void SyncPlayerScores(Player* p, const NetPlayerState& ps) {
    if (p == nullptr) {
        return;
    }
    const s32 fragDiff = static_cast<s32>(ps.frags) - p->field_2D4_scores.GetFrags_5935C0();
    if (fragDiff != 0) {
        p->field_2D4_scores.ChangeFragsByAmount_5935D0(fragDiff);
    }
    const s32 cashDiff = ps.money - p->field_2D4_scores.GetScore_592370();
    if (cashDiff != 0) {
        p->field_2D4_scores.AddCash_592620(cashDiff);
    }
}

Player* ResolveServerKiller(Player* victim, uint8_t killerField) {
    constexpr uint8_t kKillerLaw = 63;
    if (killerField == kKillerLaw || gGame_0x40_67E008 == nullptr || !g_slot_map.has_value()) {
        return nullptr;
    }
    if (killerField >= 1 && killerField <= net::kMaxPlayers) {
        const auto localKillerIdx = (*g_slot_map)[static_cast<size_t>(killerField - 1)];
        if (localKillerIdx.has_value()) {
            if (Player* found = gGame_0x40_67E008->GetPlayer_4219E0(*localKillerIdx)) {
                return found;
            }
        }
    }
    return victim;
}

bool ConsumeServerDeathEvent(uint8_t serverSlot, const NetPlayerState& ps) {
    if (serverSlot >= net::kMaxPlayers) {
        return false;
    }
    std::optional<uint8_t>& prev = g_last_death_events[serverSlot];
    if (!prev.has_value()) {
        prev = ps.deathEvents;
        return false;
    }
    if (*prev == ps.deathEvents) {
        return false;
    }
    prev = ps.deathEvents;
    return true;
}

void ForcePedOutOfCar(Ped* ped, Fix16 x, Fix16 y, Fix16 z, Ang16 rot, bool clearPred);

void KillPlayerAuthoritative(Player* victim, Ped* ped, const NetPlayerState& ps, bool announce) {
    constexpr uint8_t kKillerLaw = 63;
    Player* killer = ResolveServerKiller(victim, ps.killer);
    if (!ped->isDead_403B60() && !victim->field_28_wasted_or_busted) {
        const Fix16 sx(ps.pose.pos.x, 0);
        const Fix16 sy(ps.pose.pos.y, 0);
        const Fix16 sz(ps.pose.pos.z, 0);
        const Ang16 srot(static_cast<u16>(ps.pose.rot));
        ped->field_150_target_objective_car = nullptr;
        ped->SetObjective(objectives_enum::no_obj_0, 9999);
        ped->SetObjective2_463830(objectives_enum::no_obj_0);
        if (ped->field_16C_car != nullptr) {
            Sprite* cs = ped->field_16C_car->field_50_car_sprite;
            const Fix16 x = cs != nullptr ? cs->field_14_xy.x : sx;
            const Fix16 y = cs != nullptr ? cs->field_14_xy.y : sy;
            const Fix16 z = cs != nullptr ? cs->field_1C_zpos : sz;
            const Ang16 rot = cs != nullptr ? cs->field_0_rotation : srot;
            ForcePedOutOfCar(ped, x, y, z, rot, false);
        } else if (ped->field_168_game_object == nullptr) {
            // Mid-car-entry transitions can detach Char before field_16C_car is set; restore walking Char so Kill_46F9D0 runs.
            ped->StartPedWalking_470200(sx, sy, sz);
            MovePedInGrid(ped, sx, sy, sz, srot);
        }
        if (ped->field_168_game_object != nullptr) {
            ped->field_1A8_ped_killer =
                (killer != nullptr && killer != victim) ? killer->field_2C4_player_ped : nullptr;
            ped->field_208_invulnerability = 0;
            ped->field_216_health = 0;
            g_allow_player_kill = true;
            ped->Kill_46F9D0();
            g_allow_player_kill = false;
        }
    }
    if (gHud_2B00_706620 != nullptr) {
        if (announce && ps.killer != kKillerLaw && killer != nullptr) {
            g_allow_kill_notice = true;
            gHud_2B00_706620->field_12F0_mp_message.AnnounceKill_5D5770(killer, victim);
            g_allow_kill_notice = false;
        } else if (ps.killer == kKillerLaw) {
            gHud_2B00_706620->field_12F0_mp_message.field_0_timer = 0;
        }
    }
}

void ApplyCorrectionToLocal(Ped* ped, Sprite* sp, Car* car, const NetCarState* srvCar, Camera* cam, uint32_t snapTick,
                            const Correction& corr) {
    std::visit(
        [&](const auto& c) {
            using T = std::decay_t<decltype(c)>;
            if constexpr (std::is_same_v<T, NoCorrection>) {
                (void)c;
            } else if constexpr (std::is_same_v<T, SmoothNudge>) {
                ++g_dbg_nudges;
                const Fix16 nx(sp->field_14_xy.x.mValue + c.dx, 0);
                const Fix16 ny(sp->field_14_xy.y.mValue + c.dy, 0);
                const Fix16 nz = c.z > 0 ? Fix16(c.z, 0) : sp->field_1C_zpos;
                const Ang16 nrot(static_cast<u16>(
                    WrapAngle(static_cast<int32_t>(sp->field_0_rotation.rValue) + static_cast<int32_t>(c.dRot))));
                if (car != nullptr) {
                    MoveCarInGrid(car, nx, ny, nz, nrot);
                } else {
                    MovePedInGrid(ped, nx, ny, nz, nrot);
                }
                ShiftPredictionHistory(g_pred_history, snapTick, c.dx, c.dy, c.dRot);
            } else if constexpr (std::is_same_v<T, DeltaShift>) {
                ++g_dbg_shifts;
                const Fix16 nx(sp->field_14_xy.x.mValue + c.dx, 0);
                const Fix16 ny(sp->field_14_xy.y.mValue + c.dy, 0);
                const Fix16 nz(c.z, 0);
                const Ang16 nrot(static_cast<u16>(
                    WrapAngle(static_cast<int32_t>(sp->field_0_rotation.rValue) + static_cast<int32_t>(c.dRot))));
                if (car != nullptr) {
                    MoveCarInGrid(car, nx, ny, nz, nrot);
                    if (srvCar != nullptr && srvCar->hasPhysics && car->field_58_physics != nullptr) {
                        car->field_58_physics->field_40_linvel_1.x = Fix16(srvCar->linvelX, 0);
                        car->field_58_physics->field_40_linvel_1.y = Fix16(srvCar->linvelY, 0);
                    }
                } else {
                    if (ped != nullptr && ped->field_278_ped_state_1 == ped_state_1::immobilized_8 &&
                        ped->field_168_game_object != nullptr) {
                        ped->field_278_ped_state_1 = ped_state_1::walking_0;
                        ped->field_27C_ped_state_2 = ped_state_2::ped2_walking_0;
                        ped->field_168_game_object->Set_F8_ped_state_1_433910(ped_state_1::walking_0);
                        ped->field_168_game_object->field_C_ped_state_2 = ped_state_2::ped2_walking_0;
                    }
                    MovePedInGrid(ped, nx, ny, nz, nrot);
                }
                ShiftPredictionHistory(g_pred_history, snapTick, c.dx, c.dy, c.dRot);
            } else if constexpr (std::is_same_v<T, HardTeleport>) {
                ++g_dbg_teleports;
                const Fix16 nx(c.pos.x, 0);
                const Fix16 ny(c.pos.y, 0);
                const Fix16 nz(c.pos.z, 0);
                const Ang16 nrot(static_cast<u16>(c.rot));
                if (car != nullptr) {
                    MoveCarInGrid(car, nx, ny, nz, nrot);
                    if (srvCar != nullptr && srvCar->hasPhysics && car->field_58_physics != nullptr) {
                        car->field_58_physics->field_40_linvel_1.x = Fix16(srvCar->linvelX, 0);
                        car->field_58_physics->field_40_linvel_1.y = Fix16(srvCar->linvelY, 0);
                    }
                } else {
                    if (ped != nullptr && ped->field_278_ped_state_1 == ped_state_1::immobilized_8 &&
                        ped->field_168_game_object != nullptr) {
                        ped->field_278_ped_state_1 = ped_state_1::walking_0;
                        ped->field_27C_ped_state_2 = ped_state_2::ped2_walking_0;
                        ped->field_168_game_object->Set_F8_ped_state_1_433910(ped_state_1::walking_0);
                        ped->field_168_game_object->field_C_ped_state_2 = ped_state_2::ped2_walking_0;
                    }
                    MovePedInGrid(ped, nx, ny, nz, nrot);
                }
                ClearPredictionHistory(g_pred_history);
                g_ignore_reconcile_until_tick = g_cmd_clock.tick;
                if (cam != nullptr) {
                    cam->field_0_target_pos.field_0_x = nx;
                    cam->field_0_target_pos.field_4_y = ny;
                    cam->field_10_pending_target_pos.field_0_x = nx;
                    cam->field_10_pending_target_pos.field_4_y = ny;
                    cam->ResetCameraSmoothing_435DD0();
                }
            }
        },
        corr);
}

std::optional<Pose> FindPredictedAt(uint32_t tick) {
    const PredictedSample& s = g_pred_history[tick % kPredictionRingSize];
    if (s.tick == tick) {
        return s.pose;
    }
    return std::nullopt;
}

void RecordLocalPrediction(uint32_t cmdTick) {
    if (gGame_0x40_67E008 == nullptr || cmdTick == 0) {
        return;
    }
    Player* localPlayer = gGame_0x40_67E008->field_38_local_player;
    if (localPlayer == nullptr || localPlayer->field_2C4_player_ped == nullptr ||
        localPlayer->field_28_wasted_or_busted || localPlayer->field_2C4_player_ped->isDead_403B60()) {
        return;
    }
    Ped* ped = localPlayer->field_2C4_player_ped;
    Sprite* sp = nullptr;
    if (ped->field_16C_car != nullptr && ped->field_16C_car->field_50_car_sprite != nullptr) {
        sp = ped->field_16C_car->field_50_car_sprite;
    } else if (ped->field_168_game_object != nullptr && ped->field_168_game_object->field_80_sprite_ptr != nullptr) {
        sp = ped->field_168_game_object->field_80_sprite_ptr;
    }
    if (sp != nullptr) {
        g_pred_history[cmdTick % kPredictionRingSize] = PredictedSample{
            cmdTick,
            Pose{Vec3Raw{sp->field_14_xy.x.mValue, sp->field_14_xy.y.mValue, sp->field_1C_zpos.mValue},
                 static_cast<int16_t>(sp->field_0_rotation.rValue)}};
    }
}

std::optional<ReplicaCar>* FindOrAllocCarSlot(uint32_t netId) {
    std::optional<ReplicaCar>* freeSlot = nullptr;
    for (auto& slot : g_replica_cars) {
        if (slot.has_value() && slot->netId == netId && slot->car != nullptr &&
            slot->car->field_6C_car_id == slot->carId) {
            return &slot;
        }
        if (!slot.has_value() && freeSlot == nullptr) {
            freeSlot = &slot;
        }
    }
    return freeSlot;
}

std::optional<ReplicaPed>* FindOrAllocPedSlot(uint32_t netId) {
    std::optional<ReplicaPed>* freeSlot = nullptr;
    for (auto& slot : g_replica_peds) {
        if (slot.has_value() && slot->netId == netId && slot->ped != nullptr &&
            slot->ped->field_200_id == slot->pedId) {
            return &slot;
        }
        if (!slot.has_value() && freeSlot == nullptr) {
            freeSlot = &slot;
        }
    }
    return freeSlot;
}

const NetCarState* FindCarInFrame(const WorldFrame& frame, uint32_t netId) {
    for (uint16_t i = 0; i < frame.carCount; ++i) {
        if (frame.cars[i].netId == netId) {
            return &frame.cars[i];
        }
    }
    return nullptr;
}

const NetPedState* FindPedInFrame(const WorldFrame& frame, uint32_t netId) {
    for (uint16_t i = 0; i < frame.pedCount; ++i) {
        if (frame.peds[i].netId == netId) {
            return &frame.peds[i];
        }
    }
    return nullptr;
}

template <typename Node>
bool HasFreeSlots(const Node* head, size_t minFree) {
    size_t n = 0;
    for (const Node* cur = head; cur != nullptr; cur = cur->mpNext) {
        if (++n > minFree) {
            return true;
        }
    }
    return false;
}

bool RoomForCar() {
    return gCar_BC_Pool_67792C != nullptr && gSpritePool_703818 != nullptr &&
           HasFreeSlots(gCar_BC_Pool_67792C->field_0_pool.field_0_pStart, 16) &&
           HasFreeSlots(gSpritePool_703818->field_0_pool.field_0_pHead, 32);
}

bool RoomForPed() {
    return gPedPool_6787B8 != nullptr && gChar_B4_Pool_6FDB44 != nullptr && gSpritePool_703818 != nullptr &&
           HasFreeSlots(gPedPool_6787B8->field_0_pool.field_0_pStart, 16) &&
           HasFreeSlots(gChar_B4_Pool_6FDB44->field_0_pool.field_0_pHead, 16) &&
           HasFreeSlots(gSpritePool_703818->field_0_pool.field_0_pHead, 32);
}

bool IsCarTransition(const Ped* ped) {
    if (ped == nullptr) {
        return false;
    }
    const s32 s1 = ped->field_278_ped_state_1;
    const s32 s2 = ped->field_27C_ped_state_2;
    const s32 obj = ped->field_258_objective;
    return s1 == ped_state_1::entering_car_3 || s1 == ped_state_1::exiting_car_4 ||
           s2 == ped_state_2::ped2_entering_a_car_6 || s2 == ped_state_2::ped2_getting_out_a_car_7 ||
           obj == objectives_enum::enter_car_as_driver_35 || obj == objectives_enum::leave_car_36;
}

Car* FindReplicaCar(uint32_t netId) {
    for (const auto& slot : g_replica_cars) {
        if (slot.has_value() && slot->netId == netId && slot->car != nullptr &&
            slot->car->field_6C_car_id == slot->carId && slot->car->field_50_car_sprite != nullptr &&
            slot->car->field_88_despawn_status < car_despawn_status::despawning_5) {
            return slot->car;
        }
    }
    return nullptr;
}

void ForcePedOutOfCar(Ped* ped, Fix16 x, Fix16 y, Fix16 z, Ang16 rot, bool clearPred) {
    Car* car = ped->field_16C_car;
    if (car == nullptr) {
        return;
    }
    ped->SetObjective(objectives_enum::no_obj_0, 9999);
    ped->SetObjective2_463830(objectives_enum::no_obj_0);
    if (car->field_54_driver == ped) {
        car->SetDriver(nullptr);
    }
    ped->field_16C_car = nullptr;
    ped->StartPedWalking_470200(x, y, z);
    MovePedInGrid(ped, x, y, z, rot);
    if (clearPred) {
        ClearPredictionHistory(g_pred_history);
    }
}

void ForcePedIntoCar(Ped* ped, Car* car, bool clearPred) {
    if (car == nullptr || car->field_50_car_sprite == nullptr || ped->field_16C_car == car) {
        return;
    }
    if (ped->field_16C_car != nullptr) {
        Sprite* cs = car->field_50_car_sprite;
        ForcePedOutOfCar(ped, cs->field_14_xy.x, cs->field_14_xy.y, cs->field_1C_zpos, cs->field_0_rotation, clearPred);
    }
    if (car->field_54_driver != nullptr && car->field_54_driver != ped) {
        car->SetDriver(nullptr);
    }
    if (Char* c = ped->field_168_game_object) {
        if (gChar_B4_Pool_6FDB44 != nullptr) {
            gChar_B4_Pool_6FDB44->DeAllocate(c);
        }
        ped->field_168_game_object = nullptr;
    }
    ped->field_16C_car = car;
    ped->SetObjective(objectives_enum::no_obj_0, 9999);
    ped->SetObjective2_463830(objectives_enum::no_obj_0);
    ped->field_278_ped_state_1 = ped_state_1::in_car_10;
    ped->field_27C_ped_state_2 = ped_state_2::ped2_driving_10;
    car->CancelDespawn_4215F0();
    car->AssignDriver_4406E0(ped);
    if (clearPred) {
        ClearPredictionHistory(g_pred_history);
    }
}

void ReconcileLocal(const WorldFrame& latest, Player* localPlayer, uint8_t localServerSlot) {
    if (localPlayer == nullptr || localPlayer->field_2C4_player_ped == nullptr) {
        return;
    }
    const auto& psOpt = latest.players[localServerSlot];
    if (!psOpt.has_value()) {
        return;
    }
    const NetPlayerState& ps = *psOpt;
    Ped* ped = localPlayer->field_2C4_player_ped;
    CopyAsciiToWide(ps.name.data(), localPlayer->field_83C_player_name, kPlayerNameCapacity);
    SyncPlayerScores(localPlayer, ps);
    const bool diedNow = ConsumeServerDeathEvent(localServerSlot, ps);
    if (diedNow) {
        KillPlayerAuthoritative(localPlayer, ped, ps, true);
        ClearPredictionHistory(g_pred_history);
        return;
    }
    if (localPlayer->field_28_wasted_or_busted || ped->isDead_403B60()) {
        return;
    }
    if ((ps.state & reg2_schema::kPlayerDead) != 0) {
        return;
    }
    ped->field_216_health = ps.health > 0 ? ps.health : 1;
    SyncPlayerWeapon(localPlayer, ped, ps, true);

    if (latest.tick < g_ignore_reconcile_until_tick) {
        return;
    }

    const bool serverInTransition = (ps.state & reg2_schema::kPlayerTransition) != 0;
    const bool localInTransition = IsCarTransition(ped);

    constexpr uint32_t kMaxCarMismatchTicks = 12u;
    if (ps.carNetId.has_value()) {
        g_car_mismatch_ticks = 0;
        if (ped->field_16C_car == nullptr && !serverInTransition && !localInTransition) {
            if (Car* srvCarObj = FindReplicaCar(*ps.carNetId)) {
                ForcePedIntoCar(ped, srvCarObj, true);
            }
        }
        if (ped->field_16C_car != nullptr && ped->field_16C_car->field_50_car_sprite != nullptr) {
            const NetCarState* srvCar = FindCarInFrame(latest, *ps.carNetId);
            if (srvCar != nullptr) {
                Sprite* carSp = ped->field_16C_car->field_50_car_sprite;
                const Pose curPose{Vec3Raw{carSp->field_14_xy.x.mValue, carSp->field_14_xy.y.mValue,
                                           carSp->field_1C_zpos.mValue},
                                   static_cast<int16_t>(carSp->field_0_rotation.rValue)};
                const auto pred = FindPredictedAt(latest.tick);
                if (!pred.has_value()) {
                    ++g_dbg_pred_misses;
                }
                const Correction corr = EvaluateReconcile(curPose, pred, srvCar->pose);
                ApplyCorrectionToLocal(ped, carSp, ped->field_16C_car, srvCar, &localPlayer->field_90_game_camera,
                                       latest.tick, corr);
            }
        }
        return;
    }

    if (ped->field_16C_car != nullptr) {
        ++g_car_mismatch_ticks;
        const bool stolenByOther =
            ped->field_16C_car->field_54_driver != nullptr && ped->field_16C_car->field_54_driver != ped;
        const bool timedOut = !serverInTransition && g_car_mismatch_ticks >= kMaxCarMismatchTicks;
        if ((!serverInTransition && !localInTransition) || stolenByOther || timedOut) {
            if (ps.pose.pos.x != 0 || ps.pose.pos.y != 0) {
                ForcePedOutOfCar(ped, Fix16(ps.pose.pos.x, 0), Fix16(ps.pose.pos.y, 0), Fix16(ps.pose.pos.z, 0),
                                 Ang16(static_cast<u16>(ps.pose.rot)), true);
                g_car_mismatch_ticks = 0;
            }
        }
        return;
    }

    // Allow a brief grace window for local car-door entry; if the server never entered a transition, cancel it.
    if (localInTransition) {
        if (serverInTransition) {
            g_car_mismatch_ticks = 0;
            return;
        }
        if (++g_car_mismatch_ticks < kMaxCarMismatchTicks) {
            return;
        }
        g_car_mismatch_ticks = 0;
        ped->field_150_target_objective_car = nullptr;
        ped->SetObjective(objectives_enum::no_obj_0, 9999);
        ped->SetObjective2_463830(objectives_enum::no_obj_0);
    } else {
        g_car_mismatch_ticks = 0;
    }

    const bool hasValidPos =
        (ps.pose.pos.x != 0 || ps.pose.pos.y != 0) && ps.pose.pos.z > 0 &&
        (ps.state & reg2_schema::kPlayerDead) == 0;
    if (hasValidPos && ped->field_168_game_object != nullptr &&
        ped->field_168_game_object->field_80_sprite_ptr != nullptr) {
        Sprite* sp = ped->field_168_game_object->field_80_sprite_ptr;
        const Pose curPose{Vec3Raw{sp->field_14_xy.x.mValue, sp->field_14_xy.y.mValue, sp->field_1C_zpos.mValue},
                           static_cast<int16_t>(sp->field_0_rotation.rValue)};
        const auto pred = FindPredictedAt(latest.tick);
        if (!pred.has_value()) {
            ++g_dbg_pred_misses;
        }
        const Correction corr = EvaluateReconcile(curPose, pred, ps.pose);
        ApplyCorrectionToLocal(ped, sp, nullptr, nullptr, &localPlayer->field_90_game_camera, latest.tick, corr);
    }
}

void SyncWorldReplicas(const SnapshotJitterBuffer::Bracket& br, Player* localPlayer,
                       std::optional<uint32_t> localCarNetId) {
    const WorldFrame& from = *br.from;
    const WorldFrame& to = *br.to;
    const float alpha = br.alpha;

    constexpr uint32_t kReplicaGraceTicks = 30u;
    Car* localCar = (localPlayer != nullptr && localPlayer->field_2C4_player_ped != nullptr)
                        ? localPlayer->field_2C4_player_ped->field_16C_car
                        : nullptr;
    for (uint16_t i = 0; i < to.carCount; ++i) {
        const NetCarState& cs = to.cars[i];
        if (IsTrainModelId(cs.model)) {
            continue;
        }
        std::optional<ReplicaCar>* slot = FindOrAllocCarSlot(cs.netId);
        if (slot == nullptr) {
            continue;
        }
        if (localCarNetId.has_value() && cs.netId == *localCarNetId) {
            if (localCar != nullptr) {
                localCar->CancelDespawn_4215F0();
                slot->emplace(ReplicaCar{cs.netId, localCar, localCar->field_6C_car_id, to.tick});
            } else if (slot->has_value()) {
                (*slot)->lastSeenTick = to.tick;
            }
            continue;
        }
        if (!slot->has_value()) {
            Car* car = AdoptNearbyCar(cs);
            if (car == nullptr && gCarManager_6C_677930 != nullptr && RoomForCar()) {
                car = gCarManager_6C_677930->SpawnCarAt_446230(
                    Fix16(cs.pose.pos.x, 0), Fix16(cs.pose.pos.y, 0), Fix16(cs.pose.pos.z, 0),
                    Ang16(static_cast<u16>(cs.pose.rot)), static_cast<s32>(cs.model), kFpOne_6F77C4);
            }
            if (car != nullptr) {
                if (cs.remap.has_value() && car->field_50_car_sprite != nullptr) {
                    car->field_50_car_sprite->SetRemap(*cs.remap);
                }
                slot->emplace(ReplicaCar{cs.netId, car, car->field_6C_car_id, to.tick});
            }
        }
        if (slot->has_value() && (*slot)->car != nullptr && (*slot)->car->field_6C_car_id == (*slot)->carId &&
            (*slot)->car->field_50_car_sprite != nullptr) {
            (*slot)->lastSeenTick = to.tick;
            (*slot)->car->CancelDespawn_4215F0();
            if ((*slot)->car->field_5C_AI != nullptr) {
                (*slot)->car->DeAllocateAI_4446E0();
            }
            const NetCarState* fromCar = FindCarInFrame(from, cs.netId);
            const Pose pose = fromCar != nullptr ? InterpolatePose(fromCar->pose, cs.pose, alpha) : cs.pose;
            MoveCarInGrid((*slot)->car, Fix16(pose.pos.x, 0), Fix16(pose.pos.y, 0), Fix16(pose.pos.z, 0),
                          Ang16(static_cast<u16>(pose.rot)));
            // Keep replica car physics velocity and steering zeroed so local integration never fights interpolation.
            if ((*slot)->car->field_58_physics != nullptr) {
                (*slot)->car->field_58_physics->field_40_linvel_1.x = Fix16(0);
                (*slot)->car->field_58_physics->field_40_linvel_1.y = Fix16(0);
                (*slot)->car->field_58_physics->field_74_ang_vel_rad = Fix16(0);
                (*slot)->car->field_58_physics->field_78_pointing_ang_rad = Fix16(0);
            }
            (*slot)->car->field_74_damage = cs.wrecked != 0 ? static_cast<s16>(32001) : static_cast<s16>(cs.damage);
        }
    }
    for (auto& slot : g_replica_cars) {
        if (slot.has_value() && to.tick > slot->lastSeenTick && (to.tick - slot->lastSeenTick) > kReplicaGraceTicks) {
            if (slot->car != nullptr && slot->car->field_6C_car_id == slot->carId && slot->car != localCar &&
                slot->car->field_54_driver == nullptr && !slot->car->IsTrainModel_403BA0()) {
                slot->car->DespawnSoon_421490();
            }
            slot.reset();
        }
    }

    // Periodically sweep phantom local script/map cars that do not exist on the server.
    if (++g_phantom_sweep_frames >= 30u && gCar_BC_Pool_67792C != nullptr) {
        g_phantom_sweep_frames = 0;
        for (Car* c = gCar_BC_Pool_67792C->field_0_pool.field_4_pPrev; c != nullptr; c = c->mpNext) {
            if (c == localCar || c->field_54_driver != nullptr || c->IsTrainModel_403BA0() ||
                c->field_88_despawn_status >= car_despawn_status::despawning_5 || IsCarMapped(c)) {
                continue;
            }
            c->DespawnSoon_421490();
        }
    }

    for (uint16_t i = 0; i < to.pedCount; ++i) {
        const NetPedState& ps = to.peds[i];
        if (ps.carNetId.has_value() || (ps.pose.pos.x == 0 && ps.pose.pos.y == 0)) {
            continue;
        }
        std::optional<ReplicaPed>* slot = FindOrAllocPedSlot(ps.netId);
        if (slot == nullptr) {
            continue;
        }
        if (!slot->has_value() && gPedManager_6787BC != nullptr && RoomForPed()) {
            Ped* spawned = gPedManager_6787BC->SpawnPedAt(
                Fix16(ps.pose.pos.x, 0), Fix16(ps.pose.pos.y, 0), Fix16(ps.pose.pos.z, 0), ps.remap,
                Ang16(static_cast<u16>(ps.pose.rot)));
            if (spawned != nullptr) {
                slot->emplace(ReplicaPed{ps.netId, spawned, spawned->field_200_id, to.tick});
            }
        }
        if (slot->has_value() && (*slot)->ped != nullptr && (*slot)->ped->field_200_id == (*slot)->pedId &&
            (*slot)->ped->field_168_game_object != nullptr &&
            (*slot)->ped->field_168_game_object->field_80_sprite_ptr != nullptr) {
            (*slot)->lastSeenTick = to.tick;
            const NetPedState* fromPed = FindPedInFrame(from, ps.netId);
            const Pose pose = fromPed != nullptr ? InterpolatePose(fromPed->pose, ps.pose, alpha) : ps.pose;
            MovePedInGrid((*slot)->ped, Fix16(pose.pos.x, 0), Fix16(pose.pos.y, 0), Fix16(pose.pos.z, 0),
                          Ang16(static_cast<u16>(pose.rot)));
        }
    }
    for (auto& slot : g_replica_peds) {
        if (slot.has_value() && to.tick > slot->lastSeenTick && (to.tick - slot->lastSeenTick) > kReplicaGraceTicks) {
            if (slot->ped != nullptr && slot->ped->field_200_id == slot->pedId &&
                slot->ped->field_15C_player == nullptr && slot->ped->field_16C_car == nullptr &&
                slot->ped->IsActive_433B40()) {
                slot->ped->Deallocate_45EB60();
            }
            slot.reset();
        }
    }
}

void SyncRemotePlayers(const SnapshotJitterBuffer::Bracket& br, const WorldFrame* latest, Player* localPlayer) {
    const WorldFrame& from = *br.from;
    const WorldFrame& to = *br.to;
    const float alpha = br.alpha;

    constexpr u32 kDriveInputMask = input_bit::Forward | input_bit::Backward | input_bit::Left | input_bit::Right |
                                    input_bit::HandbrakeJump | input_bit::EnterExit;
    for (uint8_t s = 0; s < net::kMaxPlayers; ++s) {
        const auto& toOpt = to.players[s];
        const auto& localIdxOpt = (*g_slot_map)[s];
        if (!toOpt.has_value() || !localIdxOpt.has_value()) {
            continue;
        }
        const uint8_t localIdx = *localIdxOpt;
        assert(localIdx < MAX_PLAYERS);
        Player* p = gGame_0x40_67E008->GetPlayer_4219E0(localIdx);
        if (p == nullptr || p == localPlayer) {
            continue;
        }
        const NetPlayerState& psTo = *toOpt;
        const NetPlayerState& psCombat =
            (latest != nullptr && latest->players[s].has_value()) ? *latest->players[s] : psTo;
        CopyAsciiToWide(psTo.name.data(), p->field_83C_player_name, kPlayerNameCapacity);
        SyncPlayerScores(p, psCombat);
        const bool diedNow = ConsumeServerDeathEvent(s, psCombat);
        // Mask out enter/exit for all remote players, and mask out driving/steering when in a replica car
        // so local CarPhysics never fights jitter-buffer interpolation.
        const u32 mask = psTo.carNetId.has_value() ? kDriveInputMask : static_cast<u32>(input_bit::EnterExit);
        gCurrentNetInputs_6F57D8.field_0_inputs[localIdx].field_0_Inputs = psCombat.buttons & ~mask;
        if (p->field_2C4_player_ped == nullptr) {
            continue;
        }
        Ped* ped = p->field_2C4_player_ped;
        if (diedNow) {
            KillPlayerAuthoritative(p, ped, psCombat, true);
            continue;
        }
        if (p->field_28_wasted_or_busted || ped->isDead_403B60() || (psCombat.state & reg2_schema::kPlayerDead) != 0) {
            continue;
        }
        ped->field_216_health = psCombat.health > 0 ? psCombat.health : 1;
        SyncPlayerWeapon(p, ped, psCombat, false);
        const bool remoteTransition = (psTo.state & reg2_schema::kPlayerTransition) != 0;
        if (psTo.carNetId.has_value()) {
            if (!remoteTransition) {
                if (Car* srvCarObj = FindReplicaCar(*psTo.carNetId)) {
                    if (ped->field_16C_car != srvCarObj) {
                        ForcePedIntoCar(ped, srvCarObj, false);
                    }
                }
            }
            continue;
        }
        if (ped->field_16C_car != nullptr && !remoteTransition && (psTo.pose.pos.x != 0 || psTo.pose.pos.y != 0)) {
            ForcePedOutOfCar(ped, Fix16(psTo.pose.pos.x, 0), Fix16(psTo.pose.pos.y, 0), Fix16(psTo.pose.pos.z, 0),
                             Ang16(static_cast<u16>(psTo.pose.rot)), false);
        }
        const bool hasValidPos =
            (psTo.pose.pos.x != 0 || psTo.pose.pos.y != 0) && psTo.pose.pos.z > 0 && ped->field_16C_car == nullptr;
        if (hasValidPos && ped->field_168_game_object != nullptr &&
            ped->field_168_game_object->field_80_sprite_ptr != nullptr) {
            Pose pose = from.players[s].has_value()
                            ? InterpolatePose(from.players[s]->pose, psTo.pose, alpha)
                            : psTo.pose;
            // While firing, use latest aim rotation so shots visually point at their real target immediately.
            if ((psCombat.buttons & input_bit::Attack) != 0) {
                pose.rot = psCombat.pose.rot;
            }
            MovePedInGrid(ped, Fix16(pose.pos.x, 0), Fix16(pose.pos.y, 0), Fix16(pose.pos.z, 0),
                          Ang16(static_cast<u16>(pose.rot)));
        }
    }
}

void ConfigureMapSession(const std::string& gmp, const std::string& sty, const std::string& scr, uint8_t rawSlot,
                         uint8_t rawPlayers, uint8_t gameType, uint32_t fragLimit, uint16_t timeLimitMin,
                         uint8_t police) {
    char path[260];
    std::snprintf(path, sizeof(path), "data\\%s", gmp.c_str());
    gGameSession_67E8E0.SetMapName_4C5870(path);
    std::snprintf(path, sizeof(path), "data\\%s", sty.c_str());
    gGameSession_67E8E0.SetStyleName_4C5890(path);
    std::snprintf(path, sizeof(path), "data\\%s", scr.c_str());
    gGameSession_67E8E0.SetScriptName_4C58B0(path);

    const u32 max_players = static_cast<u32>(GTA2_COUNTOF(gNetPlay_7071E8.field_758_n2.field_10_players));
    const u32 players = (rawPlayers > 0 && rawPlayers <= max_players) ? rawPlayers : max_players;
    const u32 slot = rawSlot < players ? rawSlot : (players - 1);
    gGameSession_67E8E0.SetMultiplayerParams_4C5B80(
        static_cast<char_type>(gameType), static_cast<s32>(fragLimit), static_cast<char_type>(slot),
        static_cast<char_type>(players), static_cast<s32>(timeLimitMin));

    gNetworkGameSettings_707098.field_20190_game_speed = 2;
    gNetworkGameSettings_707098.field_20194_frag_limit = static_cast<u32>(fragLimit);
    gNetworkGameSettings_707098.field_20198_game_type = static_cast<u32>(gameType);
    gNetworkGameSettings_707098.field_201A0_police_on = (police != 0) ? 1 : 0;
    gNetworkGameSettings_707098.field_201A4_game_time_limit = static_cast<u32>(timeLimitMin);
    gNetPlay_7071E8.field_5D4_player_idx = static_cast<s32>(slot);
    gNetPlay_7071E8.field_758_n2.field_4_players_count = static_cast<u8>(players);
    for (u32 i = 0; i < max_players; ++i) {
        gNetPlay_7071E8.field_758_n2.field_10_players[i].field_0_in_use = (i < players) ? 1 : 0;
    }
    ResetWorldSync();
}

}  // namespace

void ApplyPendingWelcome() {
    net::Welcome w{};
    if (!TakePendingWelcome(w)) {
        return;
    }
    __android_log_print(ANDROID_LOG_INFO, "gta2_mp", "ApplyPendingWelcome gmp=%s sty=%s scr=%s slot=%u players=%u",
                        w.gmp.c_str(), w.sty.c_str(), w.scr.c_str(), w.slot, w.players);
    ConfigureMapSession(w.gmp, w.sty, w.scr, w.slot, w.players, w.gameType, w.fragLimit, w.timeLimitMin, w.police);
}

void ApplyPendingMapChange() {
    net::MapChange mc{};
    if (!TakePendingMapChange(mc)) {
        return;
    }
    __android_log_print(ANDROID_LOG_INFO, "gta2_mp",
                        "ApplyPendingMapChange gmp=%s sty=%s scr=%s game=%u slot=%u players=%u", mc.gmp.c_str(),
                        mc.sty.c_str(), mc.scr.c_str(), static_cast<unsigned>(mc.game), mc.slot, mc.players);
    ConfigureMapSession(mc.gmp, mc.sty, mc.scr, mc.slot, mc.players, GameType(), FragLimit(), TimeLimitMin(),
                        PoliceEnabled());
}

void PollFrame(uint32_t localButtons) {
    if (CurrentPhase() != SessionPhase::Welcomed || HasPendingMapChange()) {
        return;
    }

    // Record the post-simulation pose of the tick ExecuteGame_4DA780() just finished.
    if (g_cmd_clock.tick > 0) {
        RecordLocalPrediction(g_cmd_clock.tick);
    }

    ProtectPlayerCars();
    ApplySkipFlags(ComputeClientSkipFlags(IsLevelStartRunning()));

    WorldFrame popped{};
    while (PopWorld(popped)) {
        g_jitter_buffer.Push(popped);
    }

    if (gGame_0x40_67E008 != nullptr) {
        if (!g_slot_map.has_value()) {
            g_slot_map = BuildSlotMap(LocalSlot(), gGame_0x40_67E008->field_24_local_player_idx);
        }
        Player* localPlayer = gGame_0x40_67E008->field_38_local_player;

        std::optional<uint32_t> localCarNetId{};
        const WorldFrame* latest = g_jitter_buffer.Latest();
        if (latest != nullptr) {
            if (const auto& localState = latest->players[LocalSlot()]; localState.has_value()) {
                localCarNetId = localState->carNetId;
            }
        }

        // Advance continuous render clock smoothly behind latestTick for sub-tick interpolation.
        const uint32_t latestTick = g_jitter_buffer.LatestTick();
        if (latestTick > 0) {
            const double targetRender =
                latestTick > kInterpDelayTicks ? static_cast<double>(latestTick - kInterpDelayTicks)
                                               : static_cast<double>(latestTick);
            if (g_render_tick <= 0.0 || std::abs(targetRender - g_render_tick) > 6.0) {
                g_render_tick = targetRender;
            } else {
                const double err = targetRender - g_render_tick;
                g_render_tick += 1.0 + std::clamp(err * 0.15, -0.25, 0.25);
            }
        }

        // Sync replica cars & peds BEFORE players so FindReplicaCar() resolves newly-entered cars immediately.
        const auto bracket = g_jitter_buffer.SampleBracket(g_render_tick);
        if (bracket.has_value()) {
            SyncWorldReplicas(*bracket, localPlayer, localCarNetId);
        }
        if (latest != nullptr && latest->tick != g_last_reconciled_tick) {
            g_last_reconciled_tick = latest->tick;
            ReconcileLocal(*latest, localPlayer, LocalSlot());
        }
        if (bracket.has_value()) {
            SyncRemotePlayers(*bracket, latest, localPlayer);
        }

        KeepPlayerArrows(localPlayer);
        if (!g_announced_objective && gHud_2B00_706620 != nullptr) {
            g_announced_objective = true;
            char obj[64];
            GameObjective(obj, sizeof(obj));
            wchar_t wideObj[64];
            CopyAsciiToWide(obj, wideObj, sizeof(wideObj) / sizeof(wideObj[0]));
            gHud_2B00_706620->field_12F0_mp_message.ShowText_5D5730(wideObj);
        }
    }

    // Advance command tick for localButtons, which Net_Set_Local_Player_Inputs_4DAD50() applies to the NEXT tick.
    const uint32_t latestSnap = LatestSnapTick();
    const uint32_t ackCmd = LastAckedCmdTick();
    const uint32_t rttMs = CurrentRttMs();
    const uint32_t lead = ComputeLeadTicks(rttMs);
    if (latestSnap > 0) {
        const uint32_t nextTick = g_cmd_clock.Step(latestSnap, ackCmd, lead);
        EnqueueLocalInput(nextTick, localButtons);
    }

    if (++g_sync_log_frames >= 90u) {
        g_sync_log_frames = 0;
        const int32_t slack =
            (ackCmd > 0 && latestSnap > 0) ? (static_cast<int32_t>(ackCmd) - static_cast<int32_t>(latestSnap + 1u)) : -99;
        __android_log_print(ANDROID_LOG_INFO, "gta2_mp",
                            "sync cmd=%u snap=%u ack=%u slack=%d rtt=%ums lead=%u nudge=%u shift=%u tp=%u miss=%u",
                            g_cmd_clock.tick, latestSnap, ackCmd, slack, rttMs, lead, g_dbg_nudges, g_dbg_shifts,
                            g_dbg_teleports, g_dbg_pred_misses);
        g_dbg_nudges = 0;
        g_dbg_shifts = 0;
        g_dbg_teleports = 0;
        g_dbg_pred_misses = 0;
    }
}

void OnExitGame() {
    StopSession();
    ResetWorldSync();
}

bool AllowPlayerKill() {
    return g_allow_player_kill;
}

bool AllowKillNotice() {
    return g_allow_kill_notice;
}

bool ShouldRunScriptCommand(uint16_t opcode) {
    if (CurrentPhase() != SessionPhase::Welcomed) {
        return true;
    }
    return DecideScriptCommand(ScriptOpcode{opcode}) == ScriptCommandDecision::Run;
}

void ResetWorldSync() {
    for (auto& slot : g_replica_cars) {
        slot.reset();
    }
    for (auto& slot : g_replica_peds) {
        slot.reset();
    }
    for (auto& ev : g_last_death_events) {
        ev.reset();
    }
    g_pred_history.fill(PredictedSample{});
    g_jitter_buffer.Reset();
    g_slot_map.reset();
    g_cmd_clock.Reset();
    g_render_tick = 0.0;
    g_last_reconciled_tick = 0;
    g_ignore_reconcile_until_tick = 0;
    g_car_mismatch_ticks = 0;
    g_sync_log_frames = 0;
    g_phantom_sweep_frames = 0;
    g_announced_objective = false;
    SetOverlayOpen(false);
    ApplySkipFlags(SingleplayerDefaultSkipFlags());
}

void SetOverlayOpen(bool open) {
    g_overlay_open.store(open, std::memory_order_release);
#if GTA2_RADAR
    PortRadarMap::SetForcedOpen(open);
#endif
}

void DrawOverlay() {
    if (CurrentPhase() != SessionPhase::Welcomed || gGame_0x40_67E008 == nullptr ||
        gGame_0x40_67E008->field_38_local_player == nullptr) {
        return;
    }

    const Camera& cam = gGame_0x40_67E008->field_38_local_player->field_14C_view_camera;
    const float width = static_cast<float>(cam.field_68_screen_px_width);
    const float uiScale = cam.field_A8_ui_scale.ToFloat();
    float left = 0.0F;
    float top = 0.0F;
    float right = width;
    float bottom = static_cast<float>(cam.field_6C_screen_px_height);
#if GTA2_DUAL_SCREEN
    if (PortDualScreen::Active()) {
        left = -PortDualScreen::ViewportHudRightGap();
        top = -PortDualScreen::ViewportHudTopLift();
        right = width + PortDualScreen::ViewportHudRightGap();
        bottom = static_cast<float>(kRefRows) + PortDualScreen::ViewportHudBottomGap();
    }
#endif

    const u16 font = static_cast<u16>(gStyleTextFont_703BAA);
    wchar_t wide[112];

    if (!g_overlay_open.load(std::memory_order_acquire)) {
        // Chat & server notices to the right of the small radar in un-anchored reference space.
        ChatSnapshot chat{};
        SnapshotChat(chat);
        if (chat.lineCount == 0) {
            return;
        }
#if GTA2_RADAR
        const float radarSide = PortRadar::kDualScreenSide * uiScale;
        const float radarMargin = PortRadar::kMargin * uiScale;
#else
        const float radarSide = 110.0F * uiScale;
        const float radarMargin = 8.0F * uiScale;
#endif
        const float chatX = left + radarMargin + radarSide + 6.0F;
        const float lineStep = 14.0F * uiScale;
        const float totalH = static_cast<float>(chat.lineCount) * lineStep;
        // Leave room at the bottom of the chat area for the inline typing box.
        const float chatBottom = bottom - radarMargin - 22.0F * uiScale;
        float y = chatBottom - totalH;
        const Fix16 scaleFp = cam.field_A8_ui_scale;
        for (size_t i = 0; i < chat.lineCount; ++i) {
            const ChatLine& line = chat.lines[i];
            CopyAsciiToWide(line.text, wide, sizeof(wide) / sizeof(wide[0]));
            s32 palType = palette_types_enum::font_remaps_8;
            u16 pal = line.isNotice ? 5u : 0u;
            if (!line.isNotice && line.senderSlot < net::kMaxPlayers && g_slot_map.has_value()) {
                const auto localIdx = (*g_slot_map)[line.senderSlot];
                if (localIdx.has_value()) {
                    if (Player* sender = gGame_0x40_67E008->GetPlayer_4219E0(*localIdx)) {
                        palType = sender->field_78C_hud_palette_type != palette_types_enum::user_remaps_7
                                      ? palette_types_enum::sprites_2
                                      : palette_types_enum::font_remaps_8;
                        pal = static_cast<u16>(sender->field_790_hud_palette - 1);
                    }
                } else {
                    pal = static_cast<u16>(line.senderSlot % 6u);
                }
            }
            DrawText_5D8A10(wide, Fix16(chatX), Fix16(y), font, scaleFp, palType, pal, 0, 0);
            y += lineStep;
        }
        return;
    }

    ScoreboardSnapshot snap{};
    SnapshotScoreboard(snap);
    if (snap.headerLeft[0] == '\0') {
        return;
    }
    const float midY = top + (bottom - top) * 0.50F;
    const float panelL = left + 8.0F;
    const float panelR = right - 8.0F;
    const float panelT = top + 6.0F;
    const float panelB = midY - 4.0F;

    auto drawRect = [](float x0, float y0, float x1, float y1, uint32_t rgba) {
        const std::array<FrameVertex, 6> q{{
            {x0, y0, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
            {x1, y0, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
            {x1, y1, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
            {x0, y0, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
            {x1, y1, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
            {x0, y1, 1.0F, 0.0F, 0.0F, rgba, 0.0F, 0.0F, 0.0F, LitKind::Unlit},
        }};
        PortRendering::DrawTriangles(std::nullopt, Blend::Alpha, q);
    };

    // Dark translucent scoreboard backdrop + border in the top half of the viewport.
    drawRect(panelL - 2.0F, panelT - 2.0F, panelR + 2.0F, panelB + 2.0F, 0xC8000000U);
    drawRect(panelL, panelT, panelR, panelB, 0xD810141CU);

    const float panelW = panelR - panelL;
    const s32 xName = static_cast<s32>(panelL + 8.0F);
    const s32 xFrags = static_cast<s32>(panelL + panelW * 0.40F);
    const s32 xMoney = static_cast<s32>(panelL + panelW * 0.54F);
    const s32 xStatus = static_cast<s32>(panelL + panelW * 0.78F);
    const s32 xTimer = static_cast<s32>(panelR - 56.0F);

    const s32 yHeader = static_cast<s32>(panelT + 8.0F);
    CopyAsciiToWide(snap.headerLeft, wide, sizeof(wide) / sizeof(wide[0]));
    DrawText_5D7720(wide, xName, yHeader, font, palette_types_enum::font_remaps_8, 5, 0, 0);
    CopyAsciiToWide(snap.headerRight, wide, sizeof(wide) / sizeof(wide[0]));
    DrawText_5D7720(wide, xTimer, yHeader, font, palette_types_enum::font_remaps_8, 5, 0, 0);

    const s32 yCols = yHeader + 20;
    DrawText_5D7720(L"PLAYER", xName, yCols, font, palette_types_enum::font_remaps_8, 3, 0, 0);
    DrawText_5D7720(L"KILLS", xFrags, yCols, font, palette_types_enum::font_remaps_8, 3, 0, 0);
    DrawText_5D7720(L"CASH", xMoney, yCols, font, palette_types_enum::font_remaps_8, 3, 0, 0);
    DrawText_5D7720(L"PING", xStatus, yCols, font, palette_types_enum::font_remaps_8, 3, 0, 0);

    const s32 yStart = yCols + 18;
    const s32 availH = static_cast<s32>(panelB) - yStart - 6;
    const s32 rowStep = (snap.rowCount > 0 && availH > 0)
                            ? std::clamp(availH / static_cast<s32>(snap.rowCount), 14, 18)
                            : 16;
    s32 y = yStart;
    for (size_t i = 0; i < snap.rowCount && y + 12 < static_cast<s32>(panelB); ++i) {
        const ScoreboardRow& r = snap.rows[i];
        const u16 remap = r.isLocal ? 5 : (r.isDead ? 2 : 0);
        CopyAsciiToWide(r.name, wide, sizeof(wide) / sizeof(wide[0]));
        DrawText_5D7720(wide, xName, y, font, palette_types_enum::font_remaps_8, remap, 0, 0);
        CopyAsciiToWide(r.frags, wide, sizeof(wide) / sizeof(wide[0]));
        DrawText_5D7720(wide, xFrags, y, font, palette_types_enum::font_remaps_8, remap, 0, 0);
        CopyAsciiToWide(r.money, wide, sizeof(wide) / sizeof(wide[0]));
        DrawText_5D7720(wide, xMoney, y, font, palette_types_enum::font_remaps_8, remap, 0, 0);
        if (r.status[0] != '\0') {
            CopyAsciiToWide(r.status, wide, sizeof(wide) / sizeof(wide[0]));
            DrawText_5D7720(wide, xStatus, y, font, palette_types_enum::font_remaps_8, remap, 0, 0);
        }
        y += rowStep;
    }
}

}  // namespace PortMultiplayer
