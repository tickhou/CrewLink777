#pragma once
#include <string>
#include <string_view>
#include <unordered_map>

namespace crew {
// Maintained FF cockpit selectors only. These are bounds for physical
// positions, not a request to mirror arbitrary FF datarefs. A known stem in
// an OBJ does not establish whether a command or a writable /stat exists.
struct FFSelector {
    const char *name;
    int first, last;
    bool steps = false;  // try the native _switch+/- command pair if no value binding
    const char *xp = ""; // secondary XP state for the same physical selector
};
inline constexpr FFSelector ffSelectors[] = {
    {"landingLightLeftSwitch", 0, 1},
    {"landingLightNoseSwitch", 0, 1},
    {"landingLightRightSwitch", 0, 1},
    {"taxiLightSwitch", 0, 1, false, "taxi_light_on"},
    {"strobeLightSwitch", 0, 1, false, "strobe_lights_on"},
    {"beaconLightSwitch", 0, 1, false, "beacon_on"},
    {"navLightSwitch", 0, 1, false, "navigation_lights_on"},
    {"wingLightSwitch", 0, 1},
    {"logoLightSwitch", 0, 1},
    {"runwayTurnoffLeftSwitch", 0, 1},
    {"runwayTurnoffRightSwitch", 0, 1},
    {"passSignsSeatbeltsSwitch", 0, 2, true, "fasten_seat_belts"},
    {"mcpFdLSwitch", 0, 1},
    {"mcpFdRSwitch", 0, 1},
    {"mcpAtSwitchL", 0, 1},
    {"mcpAtSwitchR", 0, 1},
    {"mcpApDiscSwitch", 0, 1},
    {"mcpBankAngleSwitch", 0, 5, true},
    {"mcpAltModeSwitch", 0, 1, true},
    {"autobrakeSwitch", 0, 7, true},
    {"leftWiperSwitch", 0, 3, true},
    {"rightWiperSwitch", 0, 3, true},
    {"antiiceEngLeftSwitch", 0, 2, true},
    {"antiiceEngRightSwitch", 0, 2, true},
    {"antiiceWingsSwitch", 0, 2, true},
    {"fuelCenterLPumpSwitch", 0, 1},
    {"fuelCenterRPumpSwitch", 0, 1},
    {"fuelLeftFwdPumpSwitch", 0, 1},
    {"fuelLeftAftPumpSwitch", 0, 1},
    {"fuelRightFwdPumpSwitch", 0, 1},
    {"fuelRightAftPumpSwitch", 0, 1},
    {"hydAirC1Switch", 0, 2, true},
    {"hydAirC2Switch", 0, 2, true},
    {"hydElecLeftSwitch", 0, 2, true},
    {"hydElecRightSwitch", 0, 2, true},
    {"fuelAuxPumpSwitch", 0, 1},
    {"fuelCenterCrossAftSwitch", 0, 1},
    {"fuelCenterCrossFwdSwitch", 0, 1},
    {"startAutostartSwitch", 0, 1},
    {"windowFwdLeftSwitch", 0, 1},
    {"windowFwdRightSwitch", 0, 1},
    {"windowSideLeftSwitch", 0, 1},
    {"windowSideRightSwitch", 0, 1},
    {"passSignsNosmockingSwitch", 0, 2, true},
    {"stormLightSwitch", 0, 1},
    {"floorLgtSwitch", -1, 1, true},
    {"cargoTempSelLSwitch", 0, 2, true},
    {"cargoTempSelRSwitch", 0, 2, true},
    {"fmcModeSwitch", 0, 2, true},
    {"xpndrAltSourceSwitch", 0, 1},
    {"xpndrActiveSwitch", 0, 1},
    {"xpndrLtcasAirspaceSwitch", 0, 2, true},
    {"xpndrLtcasRefSwitch", 0, 1},
    {"xpndrRtcasAirspaceSwitch", 0, 2, true},
    {"xpndrRtcasRefSwitch", 0, 1},
    {"cptHsiModeSwitch", 0, 3, true, "CAPT MAP MODE"},
    {"foHsiModeSwitch", 0, 3, true, "FO MAP MODE"},
    {"cptHsiRangeSwitch", 0, 6, true, "CAPT MAP RANGE"},
    {"foHsiRangeSwitch", 0, 6, true, "FO MAP RANGE"},
    {"cptHsiVorLSwitch", -1, 1, true},
    {"cptHsiVorRSwitch", -1, 1, true},
    {"foHsiVorLSwitch", -1, 1, true},
    {"foHsiVorRSwitch", -1, 1, true},
    {"cptInbrdDspNormSwitch", 0, 3, true},
    {"foInbrdDspNormSwitch", 0, 3, true},
    {"cptHsiBaroModeRotary", 0, 1, true},
    {"foHsiBaroModeRotary", 0, 1, true},
    {"cptHsiMinsModeRotary", 0, 1, true},
    {"foHsiMinsModeRotary", 0, 1, true},
    {"cptHeaterFootRotary", 0, 2, true},
    {"foHeaterFootRotary", 0, 2, true},
    {"efisCtrlSwitchL", 0, 1, true},
    {"efisCtrlSwitchR", 0, 1, true},
    {"atcAntSwitch", 0, 1, true},
    {"mdFlowSwitch", 0, 1, true},
};
inline const FFSelector *ffSelector(std::string_view label) {
    for (auto &s : ffSelectors)
        if (label == s.name)
            return &s;
    return nullptr;
}

// Maintained pushbuttons, including the fuel panel which FF calls Switch.
// Prefer position feedback on both seats over a blind button replay.
inline constexpr const char *ffLatches[] = {
    "batteryButton", "apuGenButton", "leftGenButton", "rightGenButton",
    "leftBusTieButton", "rightBusTieButton", "leftBackupGenButton", "rightBackupGenButton",
    "cabinUtilButton", "cabinPassButton", "hydEngLeftButton", "hydEngRightButton",
    "hydElecC1Button", "hydElecC2Button", "leftPackButton", "rightPackButton",
    "leftEngBleedButton", "rightEngBleedButton", "apuEngBleedButton", "leftBleedIslnButton",
    "centerBleedIslnButton", "rightBleedIslnButton", "leftTrimAirButton", "rightTrimAirButton",
    "recircFansButton", "recircFansLowerButton", "gasperButton", "humidButton", "equipCoolButton",
    "fwdOutflowButton", "aftOutflowButton",
    "fuelCenterLPumpSwitch", "fuelCenterRPumpSwitch", "fuelLeftFwdPumpSwitch", "fuelLeftAftPumpSwitch",
    "fuelRightFwdPumpSwitch", "fuelRightAftPumpSwitch", "fuelAuxPumpSwitch",
    "fuelCenterCrossAftSwitch", "fuelCenterCrossFwdSwitch"};
inline bool ffLatch(std::string_view label) {
    for (auto stem : ffLatches)
        if (label == stem)
            return true;
    return false;
}
inline bool ffLatchAnimation(std::string_view path) {
    constexpr std::string_view prefix = "1-sim/ckpt/", suffix = "/anim";
    return path.size() > prefix.size() + suffix.size() && path.substr(0, prefix.size()) == prefix &&
           path.substr(path.size() - suffix.size()) == suffix &&
           ffLatch(path.substr(prefix.size(), path.size() - prefix.size() - suffix.size()));
}
inline constexpr const char *ffTemperatures[] = {
    "ckptTempSwitch", "lwrFwdTempSwitch", "lwrFwtTempSwitch", "mainFwdCargoTempSwitch", "mainAftCargoTempSwitch"};
inline constexpr const char *ffNavKeys[] = {"Menu", "Prev", "PgUp", "PgDown", "Up", "Down", "Left", "Right"};

// These keys may select a page action. Independent, short-lived permission
// is required, in addition to ordinary navigation. No arbitrary key codes.
inline constexpr const char *ffEfbActions[] = {
    "L1", "L2", "L3", "L4", "L5", "L6", "L7", "L8",
    "R1", "R2", "R3", "R4", "R5", "R6", "R7", "R8",
    "Ent", "Xfr", "Less", "More", "On"};

// Explicit local pairs, with the physical cover before the guarded switch.
// They never participate in initial state transfer or relative commands.
struct FFGuard {
    const char *cover, *selector;
    int hi = 1;
};
inline constexpr FFGuard ffGuards[]{
    {"backupWindowHeatLCover", "backupWindowHeatLSwitch"},
    {"backupWindowHeatRCover", "backupWindowHeatRSwitch"},
    {"fltControlTailHydValvePowerLCover", "fltControlTailHydValvePowerLSwitch"},
    {"fltControlTailHydValvePowerCCover", "fltControlTailHydValvePowerCSwitch"},
    {"fltControlTailHydValvePowerRCover", "fltControlTailHydValvePowerRSwitch"},
    {"fltControlWingHydValvePowerLCover", "fltControlWingHydValvePowerLSwitch"},
    {"fltControlWingHydValvePowerCCover", "fltControlWingHydValvePowerCSwitch"},
    {"fltControlWingHydValvePowerRCover", "fltControlWingHydValvePowerRSwitch"},
    {"eecModeLSwitchCover", "eecModeLSwitch"}, {"eecModeRSwitchCover", "eecModeRSwitch"},
    {"stabLeftCutoutCover", "stabLeftCutoutSwitch"}, {"stabRightCutoutCover", "stabRightCutoutSwitch"},
    {"emerLightCover", "emerLightSwitch", 2}
};

// Simultaneous operations on opposite sides have different fields. These
// continuous controls require writable /stat; /anim is never written.
inline constexpr const char *ffPanelRotaries[] = {
    "backMonitorBrtRotary",    "cbLightRotary",          "cptMapLightRotary",     "foMapLightRotary",
    "cptChartLgtRotary",       "foChartLgtRotary",       "cptWorktableLgtRotary", "foWorktableLgtRotary",
    "cptHeaterShoulderRotary", "foHeaterShoulderRotary", "radLhfSensRotary",      "radRhfSensRotary",
    "radBhfSensRotary"};

// Both directions must bind. Command-only controls capture XPLM commands,
// not arbitrary mouse drags. No attempt to derive clicks from a cyclic angle.
template <class Add> inline void ffStepPairs(Add add) {
    for (auto &s : ffSelectors)
        if (s.steps)
            add(s.name, "_switch", s.name, s.xp);
    for (auto name : ffTemperatures)
        add(name, "_switch", name, "");
    for (auto name : ffPanelRotaries)
        add(name, "_rotary", name, "");
    for (auto name :
         {"domeLightRotary", "ovhdLightRotary", "glareshieldFloodRotary", "glareshieldPanelRotary",
          "aisleStandFloodRotary", "aisleStandPnlRotary", "masterBrightLightRotary", "lwrDspBrtLargeRotary",
          "lwrDspBrtSmallRotary", "uprDsplBrtRotary", "wxrFoTiltRotary", "wxrCptTiltRotary",
          "wxrFoGearRotary", "wxrCptGearRotary"})
        add(name, "_rotary", name, "");
    for (auto side : {"cpt", "fo"}) {
        for (auto part : {"Flood", "Pnl", "InbdDspl", "OutbdDspl", "Wxr"}) {
            auto name = std::string(side) + "FwdPanelBrt" + part + "Rotary";
            add(name, "_rotary", name, "");
        }
        auto label = std::string(side) == "fo" ? std::string("FO ") : std::string("CAPT ");
        add(std::string(side) + "HsiBaroRotary", "_rotary", label + "BARO", "");
        add(std::string(side) + "HsiMinsRotary", "_rotary", label + "RA MIN", label + "BARO MIN");
    }
    add("stbyAltRotary", "_rotary", "STBY BARO", "");
    add("stbyAsiRotary", "_rotary", "", "");
    add("landAltRotary", "_rotary", "", "");
}

// Apply after intersecting capabilities, identically at each end. Never
// issue a relative command on top of an absolute or XP state change.
template <class Fields, class Actions, class Mask>
inline void preferFFControls(const Fields &fields, const Actions &actions, Mask &common) {
    std::unordered_map<std::string, size_t> ids;
    for (size_t i = 0; i < fields.size(); ++i)
        ids.emplace(fields[i].label, i);
    for (size_t i = 0; i < actions.size(); ++i)
        ids.emplace(actions[i].path, fields.size() + i);
    auto enabled = [&](const std::string &id) {
        auto entry = ids.find(id);
        return entry != ids.end() && common.at(entry->second);
    };
    auto disable = [&](const std::string &id) {
        auto entry = ids.find(id);
        if (entry != ids.end())
            common.at(entry->second) = 0;
    };
    for (auto stem : ffLatches)
        if (enabled(stem))
            disable(std::string("1-sim/command/") + stem + "_button");
    for (auto &s : ffSelectors)
        if (*s.xp && enabled(s.name))
            disable(s.xp);
    ffStepPairs([&](const std::string &name, const char *kind, const std::string &primary,
                    const std::string &secondary) {
        auto prefix = "1-sim/command/" + name + kind;
        if (enabled(primary) || enabled(secondary) || !enabled(prefix + "+") || !enabled(prefix + "-")) {
            disable(prefix + "+");
            disable(prefix + "-");
        }
    });
    // Older candidates and the native push-rotary command share one animation.
    for (auto knob : {"Spd", "Alt"}) {
        auto prefix = std::string("1-sim/command/mcp") + knob;
        if (enabled(prefix + "Rotary_push"))
            disable(prefix + "Push_button");
    }
}
} // namespace crew
