#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace PortMultiplayer {

struct ScriptOpcode {
    uint16_t raw = 0;

    constexpr bool operator==(const ScriptOpcode&) const = default;
};

enum class ScriptCommandDecision : uint8_t {
    Run,
    Skip,
};

// Map-script opcodes a multiplayer client still runs during LEVELSTART: level-start
// control and client-local visuals/audio. Commands that spawn or mutate replicated
// entities (cars, peds, weapons, generators, cranes) are owned by the server.
constexpr std::array<ScriptOpcode, 8> kClientAllowedScriptOpcodes{{
    ScriptOpcode{59},   // SCRCMD_LEVELSTART
    ScriptOpcode{60},   // SCRCMD_LEVELEND
    ScriptOpcode{63},   // SCRCMD_START_EXEC
    ScriptOpcode{64},   // SCRCMD_STOP_EXEC
    ScriptOpcode{226},  // SCRCMD_SET_AMBIENT
    ScriptOpcode{316},  // SCRCMD_PUT_CAR_ON_TRAILER
    ScriptOpcode{328},  // SCRCMD_CREATE_SOUND
    ScriptOpcode{373},  // SCRCMD_SET_SHADING_LEV
}};

constexpr ScriptCommandDecision DecideScriptCommand(ScriptOpcode opcode) {
    const bool allowed =
        std::ranges::any_of(kClientAllowedScriptOpcodes, [opcode](ScriptOpcode entry) { return entry == opcode; });
    return allowed ? ScriptCommandDecision::Run : ScriptCommandDecision::Skip;
}

struct ClientSkipFlags {
    bool skipRecycling = false;
    bool skipDummies = false;
    bool skipMission = false;
    bool skipPolice = false;
    bool skipFireEngines = false;
    bool skipAmbulance = false;
    bool skipBuses = false;

    constexpr bool operator==(const ClientSkipFlags&) const = default;
};

constexpr ClientSkipFlags ComputeClientSkipFlags(bool levelStartRunning) {
    return ClientSkipFlags{
        .skipRecycling = true,
        .skipDummies = true,
        .skipMission = !levelStartRunning,
        .skipPolice = true,
        .skipFireEngines = true,
        .skipAmbulance = true,
        .skipBuses = true,
    };
}

constexpr ClientSkipFlags SingleplayerDefaultSkipFlags() {
    return ClientSkipFlags{};
}

}  // namespace PortMultiplayer
