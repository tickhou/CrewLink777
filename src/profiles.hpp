#pragma once
#include "laminar.hpp"

namespace crew {
// These are fixed local lists. The peer cannot submit a command, dataref,
// executable config, path, or unbounded array index.
inline std::vector<Datum> aircraftFields(const Identity &id) {
    if (id.ff())
        return fields();
    const auto base = fields();
    std::vector<Datum> v(base.begin(), base.begin() + 5); // COM1/2, squawk
    const bool ga = id.model == "C172" || id.model == "BE58";
    if (id.model != "C172")
        v.push_back(base.at(5));
    v.push_back(base.at(8)); // X-Plane flap handle with XP11 fallback
    if (!ga)
        v.push_back(base.at(9));
    v.push_back(base.at(10));
    auto add = [&](string label, string path, float lo = 0, float hi = 1, float eps = 0) {
        v.push_back({label, path, "", lo, hi, eps, eps == 0});
    };
    for (string i : {"1", "2"}) {
        auto p = "sim/cockpit2/radios/actuators/nav" + i;
        add("NAV" + i, p + "_frequency_hz", 10800, 11795);
        add("NAV" + i + " STBY", p + "_standby_frequency_hz", 10800, 11795);
    }
    for (string name :
         {"navigation_lights_on", "beacon_on", "strobe_lights_on", "taxi_light_on", "landing_lights_on"})
        add(name, "sim/cockpit2/switches/" + name);
    if (ga) {
        auto engines = string("sim/cockpit2/engine/actuators/");
        for (int i = 0; i < id.engineCount(); i++) {
            const string suffix = "[" + std::to_string(i) + "]";
            add("MIX " + std::to_string(i + 1), engines + "mixture_ratio" + suffix, 0, 1, .005f);
            if (id.model == "BE58")
                add("PROP " + std::to_string(i + 1), engines + "prop_ratio" + suffix, 0, 1, .005f);
        }
    }
    if (id.xp == 12 && (id.model == "B738" || id.model == "A333")) {
        const float high = id.model == "A333" ? 5.f : 7.f;
        add("CAPT RANGE", "sim/cockpit2/EFIS/map_range", 0, high);
        add("FO RANGE", "sim/cockpit2/EFIS/map_range_copilot", 0, high);
    }
    if (id.model != "A321")
        return v;
    // ToLiss FCU: sync absolute selector targets where exposed. Speed steps
    // and push/pull gestures are commands, never duplicate the same knob.
    const string ap = "sim/cockpit2/autopilot/";
    add("FCU HDG", ap + dialPaths[0], 0, 360, .05f);
    add("FCU ALT", ap + dialPaths[1], 0, 50000, .5f);
    add("FCU V/S", ap + dialPaths[3], -9900, 9900, .5f);
    auto airbus = [&](string name, int high = 1) { add(name, "AirbusFBW/" + name, 0, float(high)); };
    for (string side : {"Capt", "FO"}) {
        airbus("NDmode" + side, 4);
        airbus("NDrange" + side, 5);
        for (string control : {"BaroStd", "BaroUnit", "ILSon", "NDShowARPT", "NDShowWPT", "NDShowCSTR",
                               "NDShowNDB", "NDShowVORD"})
            airbus(control + side);
    }
    for (string name :
         {"FD1Engage",       "FD2Engage",          "MetricAlt",          "ALT100_1000",     "HDGTRKmode",
          "ISILSSelection",  "TerrainSelectedND1", "TerrainSelectedND2", "TCASSelectedND1", "TCASSelectedND2",
          "ENG1BleedSwitch", "ENG2BleedSwitch",    "APUBleedSwitch",     "Pack1Switch",     "Pack2Switch",
          "HotAirSwitch",    "ProbeHeatSwitch",    "WAISwitch",          "ENG1AISwitch",    "ENG2AISwitch",
          "BrakeFan",        "CabinFanSwitch",     "CargoHotAir",        "PFDNDToggleCapt", "PFDNDToggleCo"})
        airbus(name);
    for (string name : {"PackFlowSel", "XBleedSwitch", "LeftWiperSwitch", "RightWiperSwitch"})
        airbus(name, 2);
    return v;
}
inline std::vector<Action> aircraftActions(const Identity &id) {
    if (id.ff())
        return actions();
    if (id.model != "A321")
        return laminarActions(id);
    std::vector<Action> out;
    for (string name :
         {"PushSPDSel", "PullSPDSel", "PushHDGSel", "PullHDGSel", "PushAltitude", "PullAltitude", "PushVSSel",
          "PullVSSel", "LOCbutton", "APPRbutton", "ATHRbutton", "EXPEDbutton"})
        out.push_back({name, "AirbusFBW/" + name, ""});
    for (string name : {"airspeed_up", "airspeed_down", "knots_mach_toggle"})
        out.push_back({name, "sim/autopilot/" + name, ""});
    for (string name : {"AbrkLo", "AbrkMed", "AbrkMax", "TOConfigPress", "CaptChronoButton", "CoChronoButton",
                        "ISIBrightnessUp", "ISIBrightnessDown", "CaptTableIn", "CaptTableOut",
                        "CopilotTableIn", "CopilotTableOut", "CheckCabin", "MCDU1KeyClear", "MCDU2KeyClear"})
        out.push_back({name, "AirbusFBW/" + name, ""});
    return out;
}

// Encrypted handshake compares ordered semantics, not just the table length.
inline Bytes mappingId(const std::vector<Datum> &specs, const std::vector<Action> &buttons) {
    Writer w;
    w.u16(uint16_t(specs.size()));
    for (const auto &f : specs) {
        w.str(f.label);
        w.str(f.path);
        w.str(f.alternate);
        w.f(f.lo);
        w.f(f.hi);
        w.f(f.eps);
        w.u8(f.discrete);
    }
    w.u16(uint16_t(buttons.size()));
    for (const auto &b : buttons) {
        w.str(b.label);
        w.str(b.path);
        w.str(b.button);
        w.u8(b.groundHold);
    }
    for (auto p : breakerNames)
        w.str(p);
    for (auto p : failureKeys)
        w.str(p);
    for (auto p : groundPaths)
        w.str(p);
    for (auto p : cautionNames)
        w.str(p);
    for (auto p : modePaths)
        w.str(p);
    return fingerprint(w.b);
}
} // namespace crew
