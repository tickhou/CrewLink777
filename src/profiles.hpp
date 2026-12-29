#pragma once
#include "laminar.hpp"

namespace crew {
// These are fixed local lists. The peer cannot submit a command, dataref,
// executable config, path, or unbounded array index.
inline std::vector<Datum> aircraftFields(const Identity &id) {
    const bool generic = id.generic();
    if (!generic && id.ff())
        return fields();
    const auto base = fields();
    std::vector<Datum> v(base.begin(), base.begin() + 5); // COM1/2, squawk
    auto add = [&](string label, string path, float lo = 0, float hi = 1, float eps = 0) {
        v.push_back({label, path, "", lo, hi, eps, eps == 0});
    };
    const bool ga = id.model == "C172" || id.model == "BE58" || id.stockGlassSingle();
    if (generic) {
        // Require the XP12 handle itself. Never substitute a flap surface,
        // guess a gear type or inherit controls from an ICAO lookalike.
        add("FLAPS XP", "sim/cockpit2/controls/flap_handle_request_ratio", 0, 1, .005f);
    } else {
        if (id.model != "C172" && !id.stockGlassSingle())
            v.push_back(base.at(5));
        v.push_back(base.at(8)); // X-Plane flap handle with XP11 fallback
        if (!ga)
            v.push_back(base.at(9));
        v.push_back(base.at(10));
    }
    for (string i : {"1", "2"}) {
        auto p = "sim/cockpit2/radios/actuators/nav" + i;
        add("NAV" + i, p + "_frequency_hz", 10800, 11795);
        add("NAV" + i + " STBY", p + "_standby_frequency_hz", 10800, 11795);
    }
    for (string name :
         {"navigation_lights_on", "beacon_on", "strobe_lights_on", "taxi_light_on", "landing_lights_on"})
        add(name, "sim/cockpit2/switches/" + name);
    if (generic)
        return v;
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
    if (id.generic()) {
        // Share selector turns only. Keep AP readouts out of the writable
        // field list so one turn cannot cause a second dial write.
        std::vector<Action> out;
        auto steps = [&](const string &label, const string &path) {
            out.push_back({label + " -", "sim/" + path + "_down", ""});
            out.push_back({label + " +", "sim/" + path + "_up", ""});
        };
        steps("AP HDG", "autopilot/heading");
        steps("AP ALT", "autopilot/altitude");
        steps("AP SPD", "autopilot/airspeed");
        steps("AP V/S", "autopilot/vertical_speed");
        steps("CRS L", "radios/obs_HSI");
        steps("CRS R", "radios/copilot_obs_HSI");
        steps("BARO L", "instruments/barometer");
        steps("BARO R", "instruments/barometer_copilot");
        steps("MIN L", "instruments/minimum");
        steps("MIN R", "instruments/minimum_copilot");
        return out;
    }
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
        w.u8(f.guard);
    }
    w.u16(uint16_t(buttons.size()));
    for (const auto &b : buttons) {
        w.str(b.label);
        w.str(b.path);
        w.str(b.button);
        w.u8(b.groundHold);
        w.u8(b.efbNav);
        w.u8(b.efbAction);
    }
    for (auto p : breakerNames)
        w.str(p);
    for (auto p : failureKeys)
        w.str(p);
    for (auto p : groundPaths)
        w.str(p);
    for (auto p : cautionNames)
        w.str(p);
    for (auto i : serviceMeshes)
        w.u8(uint8_t(i));
    for (auto p : tugModels)
        w.str(p);
    for (auto p : damageNames)
        w.str(p);
    for (auto p : overheadNames)
        w.str(p);
    for (const auto &s : systemReadingSpecs) {
        w.str(s.label);
        w.str(s.path);
    }
    for (auto p : modePaths)
        w.str(p);
    for (auto &event : engineFaults) {
        w.str(event.xp);
        for (auto name : event.ff) w.str(name);
    }
    for (auto p : afdsPaths)
        w.str(p);
    return fingerprint(w.b);
}
} // namespace crew
