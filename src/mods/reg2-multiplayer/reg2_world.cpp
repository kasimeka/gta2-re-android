#include "mods/reg2-multiplayer/reg2_world.h"

#include <cassert>
#include <cstdlib>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wold-style-cast"
#pragma clang diagnostic ignored "-Wunused-parameter"
#pragma clang diagnostic ignored "-Wunused-variable"
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wswitch"
#include <reg2_net/snapshot.hpp>
#include <reg2_schema/schema.hpp>
#pragma clang diagnostic pop

#include "Car.hpp"
#include "Game.hpp"
#include "Hud.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "debug.hpp"
#include "network_data.hpp"
#include "sprite.hpp"

EXTERN_GLOBAL(u8, gNetworkPlayerIdx_6F56C8);
EXTERN_GLOBAL(Network_PlayerInputs, gCurrentNetInputs_6F57D8);

namespace PortMultiplayer {
namespace {

struct ReplicaCar {
    uint32_t netId = 0;
    Car* car = nullptr;
    s32 carId = 0;
    uint32_t lastSeenTick = 0;
};

using SlotMap = std::array<std::optional<uint8_t>, net::kMaxPlayers>;

std::array<std::optional<ReplicaCar>, kMaxNetCars> g_replica_cars{};
std::optional<SlotMap> g_slot_map{};

auto BuildSlotMap(uint8_t localServerSlot, uint8_t localEngineIdx) -> SlotMap {
    SlotMap map{};
    if (localServerSlot < net::kMaxPlayers) {
        map[localServerSlot] = localEngineIdx;
    }
    uint8_t nextLocal = 0;
    for (uint8_t s = 0; s < net::kMaxPlayers; ++s) {
        if (s == localServerSlot) {
            continue;
        }
        while (nextLocal < MAX_PLAYERS && nextLocal == localEngineIdx) {
            ++nextLocal;
        }
        if (nextLocal >= MAX_PLAYERS) {
            break;
        }
        map[s] = nextLocal++;
    }
    return map;
}

constexpr auto NeedsPositionSnap(int32_t curX, int32_t curY, int32_t srvX, int32_t srvY) -> bool {
    const int32_t dx = curX >= srvX ? (curX - srvX) : (srvX - curX);
    const int32_t dy = curY >= srvY ? (curY - srvY) : (srvY - curY);
    return dx > kReconcileThresholdRaw || dy > kReconcileThresholdRaw;
}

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

}  // namespace

void ExtractWorldState(const net::Snapshot& snap, NetWorldState& out) {
    out.tick = snap.tick;
    out.secondsLeft = 0;
    out.round = 0;
    out.playerCount = 0;
    out.carCount = 0;
    for (auto& p : out.players) {
        p.reset();
    }

    for (const net::EntityState& e : snap.entities) {
        if (e.type == reg2_schema::kEntityWorld) {
            out.secondsLeft = static_cast<uint32_t>(e.f[reg2_schema::kWorldSecondsLeft]);
            out.round = static_cast<uint16_t>(e.f[reg2_schema::kWorldRound]);
        } else if (e.type == reg2_schema::kEntityPlayer && e.id >= 1 && e.id <= net::kMaxPlayers) {
            const uint8_t slot = static_cast<uint8_t>(e.id - 1);
            NetPlayerState& p = out.players[slot].emplace();
            p.serverSlot = slot;
            p.x = e.f[reg2_schema::kPlayerX];
            p.y = e.f[reg2_schema::kPlayerY];
            p.z = e.f[reg2_schema::kPlayerZ];
            p.rot = static_cast<int16_t>(e.f[reg2_schema::kPlayerRot]);
            p.buttons = static_cast<uint32_t>(e.f[reg2_schema::kPlayerButtons]);
            p.health = static_cast<int16_t>(e.f[reg2_schema::kPlayerHealth]);
            p.weapon = static_cast<uint8_t>(e.f[reg2_schema::kPlayerWeapon]);
            p.frags = static_cast<int16_t>(e.f[reg2_schema::kPlayerFrags]);
            p.points = e.f[reg2_schema::kPlayerPoints];
            p.money = e.f[reg2_schema::kPlayerMoney];
            p.state = static_cast<uint8_t>(e.f[reg2_schema::kPlayerState]);
            p.deaths = static_cast<uint8_t>(e.f[reg2_schema::kPlayerDeaths]);
            p.carRef = static_cast<uint32_t>(e.f[reg2_schema::kPlayerCar]);
            size_t pos = 0;
            for (int w = reg2_schema::kPlayerName; w < reg2_schema::kPlayerNameEnd; ++w) {
                const uint32_t packed = static_cast<uint32_t>(e.f[w]);
                for (int b = 0; b < 4 && pos < kPlayerNameCapacity; ++b) {
                    const char ch = static_cast<char>((packed >> (b * 8)) & 0xFFu);
                    if (ch == '\0') {
                        pos = kPlayerNameCapacity;
                        break;
                    }
                    p.name[pos++] = ch;
                }
            }
            p.name[kPlayerNameCapacity] = '\0';
            ++out.playerCount;
        } else if (e.type == reg2_schema::kEntityCar && out.carCount < kMaxNetCars) {
            NetCarState& c = out.cars[out.carCount++];
            c.netId = e.id;
            c.x = e.f[reg2_schema::kCarX];
            c.y = e.f[reg2_schema::kCarY];
            c.z = e.f[reg2_schema::kCarZ];
            c.rot = static_cast<int16_t>(e.f[reg2_schema::kCarRot]);
            c.model = static_cast<uint8_t>(e.f[reg2_schema::kCarModel]);
            c.damage = static_cast<uint16_t>(e.f[reg2_schema::kCarDamage]);
            if (e.f[reg2_schema::kCarRemap] >= 0) {
                c.remap = static_cast<int16_t>(e.f[reg2_schema::kCarRemap]);
            } else {
                c.remap.reset();
            }
            c.wrecked = static_cast<uint8_t>(e.f[reg2_schema::kCarWrecked]);
            c.flags = static_cast<uint16_t>(e.f[reg2_schema::kCarFlags]);
        }
    }
}

void ApplyWorldFrame(const NetWorldState* latest, uint8_t localServerSlot, uint8_t policeOn) {
    bSkip_recycling_67D575 = true;
    bSkip_dummies_67D4EF = true;
    bSkip_police_67D4F9 = (policeOn == 0);

    if (gGame_0x40_67E008 == nullptr) {
        return;
    }
    if (!g_slot_map.has_value()) {
        g_slot_map = BuildSlotMap(localServerSlot, gGame_0x40_67E008->field_24_local_player_idx);
    }
    Player* localPlayer = gGame_0x40_67E008->field_38_local_player;

    if (latest != nullptr) {
        assert(latest->carCount <= kMaxNetCars);
        for (uint8_t s = 0; s < net::kMaxPlayers; ++s) {
            const auto& psOpt = latest->players[s];
            const auto& localIdxOpt = (*g_slot_map)[s];
            if (!psOpt.has_value() || !localIdxOpt.has_value()) {
                continue;
            }
            const uint8_t localIdx = *localIdxOpt;
            assert(localIdx < MAX_PLAYERS);
            const NetPlayerState& ps = *psOpt;
            Player* p = gGame_0x40_67E008->GetPlayer_4219E0(localIdx);
            if (p == nullptr) {
                continue;
            }
            CopyAsciiToWide(ps.name.data(), p->field_83C_player_name, kPlayerNameCapacity);

            const bool hasValidPos =
                (ps.x != 0 || ps.y != 0) && (ps.state & reg2_schema::kPlayerDead) == 0 && ps.carRef == 0;
            if (p == localPlayer) {
                if (p->field_2C4_player_ped != nullptr) {
                    p->field_2C4_player_ped->field_216_health = ps.health;
                    if (hasValidPos && p->field_2C4_player_ped->field_168_game_object != nullptr &&
                        p->field_2C4_player_ped->field_168_game_object->field_80_sprite_ptr != nullptr) {
                        Sprite* sp = p->field_2C4_player_ped->field_168_game_object->field_80_sprite_ptr;
                        if (NeedsPositionSnap(sp->field_14_xy.x.mValue, sp->field_14_xy.y.mValue, ps.x, ps.y)) {
                            sp->set_xyz_lazy_420600(Fix16(ps.x, 0), Fix16(ps.y, 0), Fix16(ps.z, 0));
                            sp->set_ang_lazy_420690(Ang16(static_cast<u16>(ps.rot)));
                        }
                    }
                }
            } else {
                gCurrentNetInputs_6F57D8.field_0_inputs[localIdx].field_0_Inputs = ps.buttons;
                if (p->field_2C4_player_ped != nullptr) {
                    p->field_2C4_player_ped->field_216_health = ps.health;
                    if (hasValidPos && p->field_2C4_player_ped->field_168_game_object != nullptr &&
                        p->field_2C4_player_ped->field_168_game_object->field_80_sprite_ptr != nullptr) {
                        Sprite* sp = p->field_2C4_player_ped->field_168_game_object->field_80_sprite_ptr;
                        sp->set_xyz_lazy_420600(Fix16(ps.x, 0), Fix16(ps.y, 0), Fix16(ps.z, 0));
                        sp->set_ang_lazy_420690(Ang16(static_cast<u16>(ps.rot)));
                    }
                }
            }
        }

        for (uint16_t i = 0; i < latest->carCount; ++i) {
            const NetCarState& cs = latest->cars[i];
            std::optional<ReplicaCar>* slot = FindOrAllocCarSlot(cs.netId);
            if (slot == nullptr) {
                continue;
            }
            if (!slot->has_value() && gCarManager_6C_677930 != nullptr) {
                Car* spawned = gCarManager_6C_677930->SpawnCarAt_446230(
                    Fix16(cs.x, 0), Fix16(cs.y, 0), Fix16(cs.z, 0),
                    Ang16(static_cast<u16>(cs.rot)), static_cast<s32>(cs.model), kFpOne_6F77C4);
                if (spawned != nullptr) {
                    slot->emplace(ReplicaCar{cs.netId, spawned, spawned->field_6C_car_id, latest->tick});
                }
            }
            if (slot->has_value() && (*slot)->car != nullptr && (*slot)->car->field_50_car_sprite != nullptr) {
                (*slot)->lastSeenTick = latest->tick;
                (*slot)->car->field_50_car_sprite->set_xyz_lazy_420600(
                    Fix16(cs.x, 0), Fix16(cs.y, 0), Fix16(cs.z, 0));
                (*slot)->car->field_50_car_sprite->set_ang_lazy_420690(Ang16(static_cast<u16>(cs.rot)));
                (*slot)->car->field_74_damage = static_cast<s16>(cs.damage);
            }
        }

        for (auto& slot : g_replica_cars) {
            if (slot.has_value() && slot->lastSeenTick != latest->tick) {
                slot.reset();
            }
        }
    }

    KeepPlayerArrows(localPlayer);
}

void ResetWorldState() {
    for (auto& slot : g_replica_cars) {
        slot.reset();
    }
    g_slot_map.reset();
    bSkip_recycling_67D575 = false;
    bSkip_dummies_67D4EF = false;
}

}  // namespace PortMultiplayer
