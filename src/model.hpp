#pragma once
#include "mcp.hpp"
#include "shared_systems.hpp"
#include "ff_controls.hpp"
#include "identity.hpp"
#include "load.hpp"
#include <cstdio>
#include <deque>
#include <functional>
namespace crew {
struct Pilot {
    int mode = -1;
    string call;
    void encode(Writer &w) const {
        w.u8(uint8_t(mode + 1));
        w.str(call);
    }
    static Pilot read(Reader &r) {
        Pilot p{int(r.u8()) - 1, r.str()};
        check(p.mode >= -1 && p.mode <= 2 && p.call.size() <= 12 &&
              p.call.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == string::npos);
        return p;
    }
    string display() const {
        if (mode < 0)
            return "NO XPILOT";
        if (!mode)
            return "OFFLINE";
        return (call.empty() ? "HIDDEN" : call) + (mode == 1 ? " PILOT" : " OBS");
    }
};
inline string networkWarning(const Pilot &c, const Pilot &f) {
    if (f.mode == 1)
        return "FO: disconnect xPilot and select Observer";
    if (c.mode == 2)
        return "CAPT: use Pilot mode in xPilot";
    if (c.mode == 1 && f.mode == 2) {
        if (c.call.empty() || f.call.empty())
            return "Pilot + Observer / verify callsigns in xPilot";
        if (f.call.size() != c.call.size() + 1 || f.call.compare(0, c.call.size(), c.call) != 0 ||
            f.call.back() < 'A' || f.call.back() > 'Z')
            return "FO: use CAPT callsign plus a letter";
        return "Pilot + Observer / check voice locally";
    }
    if (c.mode == 1)
        return c.call.empty() ? "FO: select Observer in xPilot" : "FO: Observer mode / e.g. " + c.call + "A";
    if (f.mode == 2)
        return "CAPT: connect xPilot in Pilot mode";
    return "xPilot: CAPT Pilot / FO Observer";
}
// FF uses separate animation channels for each column and its reflection.
// Preserve the native animation units instead of assuming a stick-to-angle scale.
inline constexpr const char *columnPaths[] = {"leftYokePitch",  "leftYokeRoll",  "leftYokePitchRef",
                                              "rightYokePitch", "rightYokeRoll", "rightYokePitchRef"};
struct Columns {
    std::array<float, 6> value{};
    uint8_t mask = 0;
    void write(Writer &w) const {
        w.u8(mask);
        for (unsigned i = 0; i < value.size(); i++)
            if (mask & (1u << i))
                w.f(value[i]);
    }
    static Columns read(Reader &r) {
        Columns c;
        c.mask = uint8_t(r.u8());
        check(c.mask < 64);
        for (unsigned i = 0; i < c.value.size(); i++)
            if (c.mask & (1u << i))
                c.value[i] = r.f(-180, 180);
        return c;
    }
};
// Discrepancy checks for systems that FF calculates locally.
inline constexpr const char *systemLamps[] = {"batteryOFF",
                                              "apuGenOFF",
                                              "leftGenOFF",
                                              "rightGenOFF",
                                              "leftBackupGenOFF",
                                              "rightBackupGenOFF",
                                              "airLeftPackOFF",
                                              "airRightPackOFF",
                                              "airLeftEngOFF",
                                              "airRightEngOFF",
                                              "airApuOFF",
                                              "leftEngFAULT",
                                              "rightEngFAULT",
                                              "leftElecFAULT",
                                              "rightElecFAULT",
                                              "autostartOFF",
                                              "fuelLeftPumpAftPRESS",
                                              "fuelRightPumpAftPRESS",
                                              "fuelLeftPumpFwdPRESS",
                                              "fuelRightPumpFwdPRESS",
                                              "fuelCenterPumpLeftPRESS",
                                              "fuelCenterPumpRightPRESS"};
// Compare the page title and scratchpad independently on the corresponding
// unit. Ignore the live data rows, e.g. fuel predictions and changing ETAs.
struct CduCheck {
    uint8_t power = unknown;
    uint32_t title = 0, scratch = 0, fixes = 0;
    // Local snapshot only. Send the selected prompt with the physical key,
    // never the screen text. Slot order is L1..L6, R1..R6.
    std::array<uint32_t, 12> uplink{};
    void readPrompts(const char *screen, int h, int w, bool center = false) {
        uplink = {};
        fixes = 0;
        if (h != 14 || w < 20 || w > 64)
            return;
        auto clean = [](const char *p, int size) {
            string value;
            for (int i = 0; i < size; i++) {
                char ch = p[i];
                if (ch >= 'a' && ch <= 'z')
                    ch = char(ch - 'a' + 'A');
                if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))
                    value += ch;
            }
            return value;
        };
        auto page = clean(screen, w);
        // Match the title, adjacent row label, and selected side of a service
        // line. Only this short tag crosses the wire, never the text itself.
        if (center && w == 24) {
            for (const char *tag : {"CABINT", "CABIN", "INTERPHONE", "COMM", "GROUND", "PURSER", "SERVIC",
                                    "DOOR", "MAINT", "PUSHBACK", "REFUEL", "BOARDING", "DEICE"}) {
                if (page.find(tag) == string::npos)
                    continue;
                for (int i = 0; i < 12; ++i) {
                    auto line = screen + w * (2 + 2 * (i % 6)) + (i / 6) * (w / 2);
                    auto choice = page + "|" + clean(line - w, w / 2) + "|" + clean(line, w / 2);
                    uplink[i] = 0x80000000u | checksum(choice.data(), int(choice.size()));
                }
                return;
            }
        }
        bool active = page.rfind("ACT", 0) == 0 || page.rfind("MOD", 0) == 0;
        if (active)
            page.erase(0, 3);
        unsigned route = page.rfind("RTE1", 0) == 0 ? 1 : page.rfind("RTE2", 0) == 0 ? 2 : 0;
        // Only compare the five visible left-hand fix identifiers on a
        // recognized LEGS page. Predictions, scratchpad and coordinates are
        // separate. Never reconstruct, inject or execute a route from this.
        if (w == 24 && (page.rfind("RTE1LEGS", 0) == 0 || page.rfind("RTE2LEGS", 0) == 0 ||
                        page.rfind("LEGS", 0) == 0)) {
            string list;
            int count = 0;
            for (int row : {2, 4, 6, 8, 10}) {
                const char *line = screen + row * w;
                int start = 0;
                while (start < 3 && (line[start] == ' ' || line[start] == '<' || line[start] == '>'))
                    ++start;
                int end = start;
                while (end < 10 &&
                       ((line[end] >= 'A' && line[end] <= 'Z') || (line[end] >= '0' && line[end] <= '9')))
                    ++end;
                if (end - start >= 2 && end - start <= 7 && (line[end] == ' ' || line[end] == 0)) {
                    list.append(line + start, end - start);
                    count++;
                }
                list += '|';
            }
            if (count)
                fixes = checksum(list.data(), int(list.size()));
            return;
        }
        if (!route || page.find("LEGS") != string::npos || page.find("DATA") != string::npos)
            return;
        for (int i = 0; i < 12; i++) {
            auto value = clean(screen + w * (2 + 2 * (i % 6)) + (i / 6) * (w / 2), w / 2);
            int action = value == "REQUEST" || value == "RTEREQUEST" ? 1
                         : value == "LOAD" || value == "RTELOAD"     ? 2
                                                                     : 0;
            if (action)
                uplink[i] = uint8_t(active ? 5 : (route - 1) * 2 + action);
        }
    }
    static uint32_t checksum(const char *bytes, int width) {
        // Non-security checksum. Zero denotes a missing or partial read.
        uint32_t sum = 2166136261u;
        for (int i = 0; i < width; i++)
            sum = (sum ^ uint8_t(bytes[i])) * 16777619u;
        return sum ? sum : 1;
    }
    void write(Writer &w) const {
        w.u8(power);
        w.u32(title);
        w.u32(scratch);
        w.u32(fixes);
    }
    static CduCheck read(Reader &r) {
        auto power = r.u8();
        check(power <= 1 || power == unknown, "Invalid CDU status");
        return {uint8_t(power), r.u32(), r.u32(), r.u32()};
    }
    string compare(const CduCheck &p) const {
        if (power == unknown || p.power == unknown)
            return {};
        if (power != p.power)
            return "POWER";
        if (!power)
            return {};
        if (title && p.title && title != p.title)
            return "PAGE";
        if (fixes && p.fixes && fixes != p.fixes)
            return "LEGS FIXES";
        if (scratch && p.scratch && scratch != p.scratch)
            return "SCRATCHPAD";
        return {};
    }
};
struct Systems {
    std::array<CduCheck, 3> cdu{};
    uint32_t lamps = 0, available = 0;
    std::array<float, 2> n1{-1, -1};
    float fuel = -1;
    void write(Writer &w) const {
        w.u32(lamps);
        w.u32(available);
        for (auto n : n1)
            w.f(n);
        w.f(fuel);
        for (auto &c : cdu)
            c.write(w);
    }
    static Systems read(Reader &r) {
        Systems x;
        x.lamps = r.u32();
        x.available = r.u32();
        check(x.available < (1u << std::size(systemLamps)) && !(x.lamps & ~x.available),
              "Invalid systems status");
        for (auto &n : x.n1)
            n = r.f(-1, 200);
        x.fuel = r.f(-1, 300000);
        for (auto &c : x.cdu)
            c = CduCheck::read(r);
        return x;
    }
    string compare(const Systems &other) const {
        unsigned mismatches = (lamps ^ other.lamps) & available & other.available;
        for (unsigned i = 0; i < std::size(systemLamps); i++)
            if (mismatches & (1u << i))
                return systemLamps[i];
        for (unsigned i = 0; i < 2; i++)
            if (n1[i] >= 0 && other.n1[i] >= 0 && std::abs(n1[i] - other.n1[i]) > 8)
                return i ? "RIGHT ENGINE N1" : "LEFT ENGINE N1";
        if (fuel >= 0 && other.fuel >= 0 && std::abs(fuel - other.fuel) > 500)
            return "FUEL / >500 KG";
        for (unsigned i = 0; i < cdu.size(); i++) {
            auto issue = cdu[i].compare(other.cdu[i]);
            if (!issue.empty())
                return string("CDU ") + "LRC"[i] + " " + issue;
        }
        return {};
    }
};
struct Motion {
    Load load;
    Systems systems;
    ExtraSystems extra;
    Columns columns;
    double lat = 0, lon = 0, alt = 0;
    std::array<float, 3> vel{}, rates{}, stick{};
    std::array<float, 4> q{1, 0, 0, 0};
    std::array<float, 2> thrust{}, brakes{};
    Deck deck;
    std::array<float, 4> dials{};
    float trim = 0, mass = 0;
    bool ground = true, paused = false;
    void write(Writer &w) const {
        w.d(lat);
        w.d(lon);
        w.d(alt);
        for (auto x : vel)
            w.f(x);
        for (auto x : rates)
            w.f(x);
        for (auto x : q)
            w.f(x);
        for (auto x : stick)
            w.f(x);
        for (auto x : thrust)
            w.f(x);
        for (auto x : brakes)
            w.f(x);
        for (auto x : dials)
            w.f(x);
        load.write(w);
        systems.write(w);
        extra.write(w);
        columns.write(w);
        deck.write(w);
        w.f(trim);
        w.f(mass);
        w.u8(ground);
        w.u8(paused);
    }
    static Motion read(Reader &r) {
        Motion m;
        m.lat = r.d(-90, 90);
        m.lon = r.d(-180, 180);
        m.alt = r.d(-1000, 25000);
        for (auto &x : m.vel)
            x = r.f(-650, 650);
        for (auto &x : m.rates)
            x = r.f(-360, 360);
        float norm = 0;
        for (auto &x : m.q) {
            x = r.f(-1.01f, 1.01f);
            norm += x * x;
        }
        check(norm > .98 && norm < 1.02, "Bad attitude");
        for (auto &x : m.q)
            x /= std::sqrt(norm);
        for (auto &x : m.stick)
            x = r.f(-1, 1);
        for (auto &x : m.thrust)
            x = r.f(-1, 1.5);
        for (auto &x : m.brakes)
            x = r.f(0, 1);
        for (auto &x : m.dials)
            x = r.f(-100000, 100000);
        m.load = Load::read(r);
        m.systems = Systems::read(r);
        m.extra.read(r);
        m.columns = Columns::read(r);
        m.deck = Deck::read(r);
        m.trim = r.f(-1, 1);
        m.mass = r.f(0, 600000);
        unsigned ground = r.u8(), paused = r.u8();
        check(ground <= 1 && paused <= 1, "Invalid motion flags");
        m.ground = ground;
        m.paused = paused;
        return m;
    }
    double distance(const Motion &other) const {
        const double k = 3.141592653589793 / 180;
        double dx = std::remainder(lon - other.lon, 360) * cos(lat * k) * 111320;
        return std::hypot(dx, (lat - other.lat) * 111320, alt - other.alt);
    }
    void checkDistance(const Motion &p, bool start) const {
        check(distance(p) < (start ? 45 : 350),
              start ? "Start at the same stand (within 45 m)" : "Position gap too large. Link stopped");
        if (start)
            check(ground && p.ground && std::hypot(vel[0], vel[2]) < 1.5 &&
                      std::hypot(p.vel[0], p.vel[2]) < 1.5,
                  "Pair while parked");
    }
};
// A change is sent once on reliable TCP. The Captain wins concurrent edits
// of one value. Independent changes on different controls never conflict.
struct Datum {
    string label, path, alternate;
    float lo, hi, eps;
    bool discrete;
    bool valid(float v) const {
        if (!(v >= lo && v <= hi) || (discrete && std::round(v) != v))
            return false;
        if (label == "SQUAWK") {
            int code = int(v);
            for (int i = 0; i < 4; i++, code /= 10)
                if (code % 10 > 7)
                    return false;
        }
        return true;
    }
};
inline std::vector<Datum> fields() {
    std::vector<Datum> v;
    auto radio = [&](string label, string path, int lo, int hi) {
        v.push_back({label, "sim/cockpit2/radios/actuators/" + path, "", float(lo), float(hi), 0, true});
    };
    radio("COM1", "com1_frequency_hz_833", 118000, 136990);
    radio("COM1 STBY", "com1_standby_frequency_hz_833", 118000, 136990);
    radio("COM2", "com2_frequency_hz_833", 118000, 136990);
    radio("COM2 STBY", "com2_standby_frequency_hz_833", 118000, 136990);
    radio("SQUAWK", "transponder_code", 0, 7777);
    string ctrl = "sim/cockpit2/controls/";
    v.push_back({"GEAR", ctrl + "gear_handle_down", "", 0, 1, 0, true});
    v.push_back({"FLAPS", "1-sim/ckpt/flapLever/stat", "", 0, 6, .01f, false});
    v.push_back({"SPOILER", "1-sim/ckpt/spoilerLever/stat", "", 0, 2, .005f, false});
    v.push_back({"FLAPS XP", ctrl + "flap_handle_request_ratio", ctrl + "flap_ratio", 0, 1, .005f, false});
    v.push_back({"SPOILER XP", ctrl + "speedbrake_ratio", "", -.5f, 1, .005f, false});
    v.push_back({"PARK BRAKE", ctrl + "parking_brake_ratio", "", 0, 1, .02f, false});
    auto panel = [&](const string &name, float hi = 1, bool discrete = false, float lo = 0) {
        if (auto selector = ffSelector(name)) {
            lo = float(selector->first);
            hi = float(selector->last);
            discrete = true;
        }
        v.push_back({name, "1-sim/ckpt/" + name + "/stat", "", lo, hi, discrete ? 0.f : .002f, discrete});
    };
    auto overhead = [&](const string &name) {
        // Direct-only controls include spring returns and guarded switches.
        bool three = name == "apuSwitch" || name == "eecStartLeftSwitch" || name == "eecStartRightSwitch" ||
                     name == "standbyPowerSwitch" || name == "indLightTestSwitch";
        panel(name, three ? 2 : 1, name != "ckptTempSwitch");
    };
    for (auto name : {"landingLightLeftSwitch",
                      "landingLightNoseSwitch",
                      "landingLightRightSwitch",
                      "taxiLightSwitch",
                      "strobeLightSwitch",
                      "beaconLightSwitch",
                      "navLightSwitch",
                      "wingLightSwitch",
                      "logoLightSwitch",
                      "runwayTurnoffLeftSwitch",
                      "runwayTurnoffRightSwitch",
                      "passSignsSeatbeltsSwitch",
                      "mcpFdLSwitch",
                      "mcpFdRSwitch",
                      "mcpAtSwitchL",
                      "mcpAtSwitchR",
                      "mcpApDiscSwitch",
                      "mcpBankAngleSwitch",
                      "mcpAltModeSwitch",
                      "autobrakeSwitch",
                      "leftWiperSwitch",
                      "rightWiperSwitch",
                      "antiiceEngLeftSwitch",
                      "antiiceEngRightSwitch",
                      "antiiceWingsSwitch",
                      "apuSwitch",
                      "eecStartLeftSwitch",
                      "eecStartRightSwitch",
                      "fuelCenterLPumpSwitch",
                      "fuelCenterRPumpSwitch",
                      "fuelLeftFwdPumpSwitch",
                      "fuelLeftAftPumpSwitch",
                      "fuelRightFwdPumpSwitch",
                      "fuelRightAftPumpSwitch",
                      "cutoffLeftLever",
                      "cutoffRightLever"})
        overhead(name);
    // Only use those selectors that the running FF build exposes. Skip
    // guarded emergency actions, services, account operations and local audio.
    for (auto name : {"adiruSwitch",
                      "hydAirC1Switch",
                      "hydAirC2Switch",
                      "hydElecLeftSwitch",
                      "hydElecRightSwitch",
                      "fuelAuxPumpSwitch",
                      "fuelCenterCrossAftSwitch",
                      "fuelCenterCrossFwdSwitch",
                      "startAutostartSwitch",
                      "windowFwdLeftSwitch",
                      "windowFwdRightSwitch",
                      "windowSideLeftSwitch",
                      "windowSideRightSwitch",
                      "passSignsNosmockingSwitch",
                      "stormLightSwitch",
                      "floorLgtSwitch",
                      "indLightTestSwitch",
                      "ckptTempSwitch",
                      "cargoTempSelLSwitch",
                      "cargoTempSelRSwitch",
                      "standbyPowerSwitch",
                      "fmcModeSwitch",
                      "xpndrAltSourceSwitch",
                      "xpndrActiveSwitch",
                      "xpndrLtcasAirspaceSwitch",
                      "xpndrLtcasRefSwitch",
                      "xpndrRtcasAirspaceSwitch",
                      "xpndrRtcasRefSwitch"}) {
        overhead(name);
    }
    for (auto side : {"cpt", "fo"}) {
        for (auto part : {"HsiModeSwitch", "HsiRangeSwitch", "HsiVorLSwitch", "HsiVorRSwitch",
                          "InbrdDspNormSwitch", "TimerRunSwitch", "TimerDateSwitch"}) {
            string base = string(side) + part;
            panel(base, std::string_view(part) == "TimerRunSwitch" ? 3 : 1, true);
        }
        const bool right = string(side) == "fo";
        string suffix = right ? "copilot" : "pilot", label = right ? "FO " : "CAPT ";
        string gauge = "sim/cockpit2/gauges/actuators/";
        v.push_back({label + "BARO", gauge + "barometer_setting_in_hg_" + suffix, "", 22, 33, .0005f, false});
        v.push_back(
            {label + "RA MIN", gauge + "radio_altimeter_bug_ft_" + suffix, "", -100, 5000, .1f, false});
        string efis = "sim/cockpit2/EFIS/";
        v.push_back({label + "MAP MODE", efis + "map_mode" + (right ? "_copilot" : ""), "", 0, 4, 0, true});
        v.push_back({label + "MAP RANGE", efis + "map_range" + (right ? "_copilot" : ""), "", 1, 6, 0, true});
    }
    for (auto name :
         {"domeLightRotary", "ovhdLightRotary", "glareshieldFloodRotary", "glareshieldPanelRotary",
          "aisleStandFloodRotary", "aisleStandPnlRotary", "masterBrightLightRotary", "lwrDspBrtLargeRotary",
          "lwrDspBrtSmallRotary", "uprDsplBrtRotary", "wxrFoTiltRotary", "wxrCptTiltRotary",
          "wxrFoGearRotary", "wxrCptGearRotary", "cptHsiBaroModeRotary", "foHsiBaroModeRotary",
          "cptHsiMinsModeRotary", "foHsiMinsModeRotary"}) {
        panel(name, 360, false, -360);
    }
    for (auto side : {"cpt", "fo"}) {
        for (auto part : {"Flood", "Pnl", "InbdDspl", "OutbdDspl", "Wxr"}) {
            string base = string(side) + "FwdPanelBrt" + part + "Rotary";
            panel(base, 360, false, -360);
        }
    }
    v.push_back({"RUDDER TRIM", ctrl + "rudder_trim", "", -1, 1, .001f, false});
    v.push_back({"AILERON TRIM", ctrl + "aileron_trim", "", -1, 1, .001f, false});
    for (auto name : ffPanelRotaries)
        panel(name);
    for (auto side : {"cpt", "fo"}) {
        panel(string(side) + "HeaterFootRotary", 2, true);
        panel(string(side) + "TimerSetSwitch", 2, true);
        panel(string(side) + "MapLightPush", 1, true);
    }
    // The window tracks have different animation scales in XP11/12.
    // Mirror only the lock handles, never an inferred window position.
    for (auto name : {"windowHandleLeft", "windowHandleRight", "landAltPull", "cameraLtsSwitch"})
        panel(name, 1, true);
    for (auto name : {"leftMapLightX", "leftMapLightY", "rightMapLightX", "rightMapLightY", "leftVentX",
                      "leftVentY", "rightVentX", "rightVentY", "lwrFwdTempSwitch", "lwrFwtTempSwitch"})
        panel(name);
    const string gauge = "sim/cockpit2/gauges/actuators/";
    v.push_back({"STBY BARO", gauge + "barometer_setting_in_hg_stby", "", 22, 33, .0005f, false});
    v.push_back({"CAPT BARO MIN", gauge + "baro_altimeter_bug_ft_pilot", "", -1000, 16000, .1f, false});
    v.push_back({"FO BARO MIN", gauge + "baro_altimeter_bug_ft_copilot", "", -1000, 16000, .1f, false});
    for (auto name :
         {"beacon_on", "navigation_lights_on", "strobe_lights_on", "taxi_light_on", "fasten_seat_belts"})
        v.push_back({name, string("sim/cockpit2/switches/") + name, "", 0, 1, 0, true});
    return v;
}
struct Action {
    string label, path, button;
    bool groundHold = false;
};
inline int cduSlot(const string &label) {
    if (label.size() != 9 || label.compare(0, 4, "CDU ") || label[5] != ' ' || label[7] != 'K' ||
        label[8] < '1' || label[8] > '6')
        return -1;
    auto unit = string("LRB").find(label[4]);
    if (unit == string::npos || (label[6] != 'L' && label[6] != 'R'))
        return -1;
    return int(unit) * 12 + (label[6] == 'R' ? 6 : 0) + int(label[8] - '1');
}
inline std::vector<Action> actions() {
    std::vector<Action> v;
    auto push = [&](string label, string base) {
        v.push_back({label, "1-sim/command/" + base + "_button", "1-sim/ckpt/" + base + "/anim"});
    };
    for (auto name : {"Lnav", "Vnav", "Flch", "Loc", "App", "AltHold", "ApL", "ApR", "At", "Clb", "HdgCel",
                      "HdgHold", "HdgTrk", "IasMach", "Vs", "VsFpa"})
        push(string("MCP ") + name, string("mcp") + name + "Button");
    for (auto name : {"Hdg", "Alt", "Spd", "Vs"})
        for (auto dir : {"+", "-"})
            v.push_back({string("MCP ") + name + " " + dir,
                         string("1-sim/command/mcp") + name + "Rotary_rotary" + dir, ""});
    for (auto name :
         {"battery",     "apuGen",    "primExtPwr",  "seconExtPwr",  "leftGen",       "rightGen",
          "leftPack",    "rightPack", "apuEngBleed", "leftEngBleed", "rightEngBleed", "hydEngLeft",
          "hydEngRight", "hydElecC1", "hydElecC2",   "togaLeft",     "togaRight",     "apDiscLeft",
          "apDiscRight", "cptMaster", "foMaster"})
        push(name, string(name) + "Button");
    push("MCP speed intervention", "mcpSpdPush");
    push("MCP altitude intervention", "mcpAltPush");
    for (auto side : {"L", "R", "B"}) {
        string prefix = string("cdu") + side, label = string("CDU ") + side + " ";
        for (auto key :
             {"altn", "clr", "dep",  "del", "dot",  "exec", "fix", "fmcComm", "hold", "init", "legs",
              "menu", "nav", "next", "pm",  "prev", "prog", "rte", "slash",   "sp",   "vnav"})
            push(label + key, prefix + key + "Button");
        for (char key : string("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"))
            push(label + key, prefix + key + "Button");
        for (auto col : {"LK", "RK"})
            for (char n = '1'; n <= '6'; n++)
                push(label + col + n, prefix + col + n);
    }
    for (auto side : {"L", "R", "B"})
        for (auto dir : {"+", "-"})
            v.push_back({string("BRIGHTNESS CDU ") + side + " " + dir,
                         string("1-sim/command/cdu") + side + "BrtRotary_rotary" + dir, ""});
    for (auto base : {"leftBackupGenButton",   "rightBackupGenButton",    "leftBusTieButton",
                      "rightBusTieButton",     "leftBleedIslnButton",     "rightBleedIslnButton",
                      "centerBleedIslnButton", "leftTrimAirButton",       "rightTrimAirButton",
                      "recircFansButton",      "recircFansLowerButton",   "gasperButton",
                      "humidButton",           "equipCoolButton",         "aftOutflowButton",
                      "fwdOutflowButton",      "cabinPassButton",         "cabinUtilButton",
                      "thrustAsymCompButton",  "masterBrightLightButton", "rudderTrimCancleButton",
                      "stbyAppButton",         "stbyHpInButton",          "stbyMinusButton",
                      "stbyPlusButton",        "stbyRstButton",           "bottomDsplCtrlButton",
                      "mfdCContButton",        "mfdLContButton",          "mfdRContButton",
                      "mfdRclButton",          "wxrAutoButton",           "wxrLrButton",
                      "wxrTestButton",         "padLInbdButton",          "padLLwrCtrButton",
                      "padRInbdButton",        "padRLwrCtrButton"})
        push(base, base);
    for (auto page :
         {"Air", "Cam", "Chkl", "Comm", "Door", "Elec", "Eng", "Fctl", "Fuel", "Gear", "Hyd", "Nav", "Stat"})
        push(string("MFD ") + page, string("mfdPage") + page + "Buttom");
    for (auto side : {"cpt", "fo"}) {
        for (auto function :
             {"Arpt", "Ctr", "Data", "Fpv", "Mtrs", "Pos", "Rst", "Sta", "Std", "Terr", "Tfc", "Wpt", "Wxr"})
            push(string(side) + " EFIS " + function, string(side) + "Hsi" + function + "Button");
        for (auto function : {"AirData", "Clock", "DsplCtrl", "Nav", "TimerChr"})
            push(string(side) + " " + function, string(side) + function + "Button");
    }
    for (auto side : {"Cpt", "Fo"})
        for (auto function : {"Gc", "Map", "Tfr", "Wx", "Wxt"})
            push(string(side) + " WXR " + function, string("wxr") + side + function + "Button");
    for (auto side : {"L", "R", "B"})
        for (auto key : {"Cvhf", "Lhf", "Lvhf", "Rhf", "Rvhf", "am", "off"})
            push(string("RAD ") + side + " " + key, string("rad") + side + key + "Button");
    push("CAPT YOKE AP DISC", "leftYokeApDiscButton");
    push("FO YOKE AP DISC", "rightYokeApDiscButton");
    push("AIR COND RESET", "airCondReset");
    auto rotaryPush = [&](string label, string name, string anim) {
        v.push_back({label, "1-sim/command/" + name + "_push", "1-sim/ckpt/" + anim + "/anim"});
    };
    rotaryPush("MCP SPD INTV", "mcpSpdRotary", "mcpSpdPush");
    rotaryPush("MCP ALT INTV", "mcpAltRotary", "mcpAltPush");
    rotaryPush("STBY ALT STD", "stbyAltRotary", "stbyAltRotaryStd");
    rotaryPush("STBY ASI PUSH", "stbyAsiRotary", "stbyAsiRotaryPush");
    for (auto side : {"cpt", "fo"})
        rotaryPush(string(side) + " CLOCK DATE", string(side) + "TimerDateSwitch",
                   string(side) + "TimerDatePush");
    ffStepPairs([&](const string &name, const char *kind, const string &, const string &) {
        for (auto dir : {"+", "-"})
            v.push_back({name + " " + dir, "1-sim/command/" + name + kind + dir, ""});
    });
    // Published FF hold commands only. Do not derive deployment from a
    // transitional animation or from a negative throttle value.
    v.push_back({"REV L IDLE", "1-sim/comm/thrustReverseHoldRegular1", "", true});
    v.push_back({"REV R IDLE", "1-sim/comm/thrustReverseHoldRegular2", "", true});
    return v;
}
struct Register {
    uint32_t revision = 0;
    float observed = 0;
    double quietUntil = 0;
    bool initialized = false;
    bool edit(bool host, float value, double t, const Datum &d) {
        bool changed = initialized && std::abs(value - observed) > d.eps;
        if (!initialized || changed || t < quietUntil)
            observed = value;
        initialized = true;
        if (!changed || t < quietUntil || !d.valid(value))
            return false;
        revision = ((revision >> 1) + 1) * 2 + unsigned(host);
        return true;
    }
    bool receive(uint32_t stamp, float value, double t) {
        if (stamp <= revision)
            return false;
        revision = stamp;
        observed = value;
        initialized = true;
        quietUntil = t + .28;
        return true;
    }
};
struct Authority {
    bool fo = false;
    uint32_t epoch = 0;
    double requestedUntil = 0;
    bool flying(bool host) const { return host != fo; }
    void request(double t) { requestedUntil = t + 12; }
    void transfer(bool toFO, double t) {
        check(toFO != fo && (!toFO || requestedUntil > t), "FO must request control first");
        fo = toFO;
        epoch++;
        requestedUntil = 0;
    }
    void observe(bool toFO, uint32_t next) {
        check((next == epoch && toFO == fo) || (next == epoch + 1 && toFO != fo),
              "Control handoff out of sync");
        if (next != epoch)
            requestedUntil = 0;
        epoch = next;
        fo = toFO;
    }
};
struct Timing {
    double last = -1, rtt = 0, jitter = 0, remoteTime = -1, minOffset = 1e30, lag = 0;
    void sample(double t, double sent, double echo) {
        check(sent >= 0 && sent > remoteTime && echo <= t + .001, "Clock out of sequence");
        if (echo > 0) {
            double observed = t - echo;
            check(observed < 2, "VPN delay too high");
            jitter = .88 * jitter + .12 * std::abs(observed - (rtt ? rtt : observed));
            rtt = rtt ? .85 * rtt + .15 * observed : observed;
        }
        minOffset = std::min(t - sent, minOffset + .00006);
        lag = std::max(0., t - sent - minOffset);
        check(lag < .8, "Stale packets. Re-pair");
        last = t;
        remoteTime = sent;
    }
    bool fresh(double t) const { return last >= 0 && t - last + lag < .35 && rtt < .65; }
};
} // namespace crew
