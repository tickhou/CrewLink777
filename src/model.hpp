#pragma once
#include "link.hpp"
#include <cstdio>
#include <deque>
#include <functional>
namespace crew {
struct Identity {
    string model, version;
    int xp = 0;
    void validate() const {
        check((xp == 11 || xp == 12) && (model == "B772" || (model == "B77W" && xp == 12)),
              "Load FF B772 or XP12 B77W");
        check(version.size() == 6 && version[0] == '0' && version[1] == '2' &&
                  version.find_first_not_of("0123456789") == string::npos,
              "FF777 v2 version unavailable");
    }
    void compatible(const Identity &peer) const {
        validate();
        peer.validate();
        check(model == peer.model, "Different airframes. Match 772 or 77W");
        check(version == peer.version, "Different FF builds. Match versions");
    }
};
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
        return call + (mode == 1 ? " PILOT" : " OBS");
    }
};
inline string networkWarning(const Pilot &c, const Pilot &f) {
    if (f.mode == 1)
        return "FO: disconnect xPilot and select Observer";
    if (c.mode == 2)
        return "CAPT: use Pilot mode in xPilot";
    if (c.mode == 1 && f.mode == 2) {
        if (c.call.empty() || f.call.size() != c.call.size() + 1 ||
            f.call.compare(0, c.call.size(), c.call) != 0 || f.call.back() < 'A' || f.call.back() > 'Z')
            return "FO: use CAPT callsign plus a letter";
        return "Pilot + Observer / check voice locally";
    }
    if (c.mode == 1)
        return "FO: Observer mode / e.g. " + c.call + "A";
    if (f.mode == 2)
        return "CAPT: connect xPilot in Pilot mode";
    return "xPilot: CAPT Pilot / FO Observer";
}
struct Motion {
    double lat = 0, lon = 0, alt = 0;
    std::array<float, 3> vel{}, rates{}, stick{};
    std::array<float, 4> q{1, 0, 0, 0};
    std::array<float, 2> thrust{}, brakes{};
    // Standard dial indications are telemetry only. FF owns the autopilot.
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
        m.trim = r.f(-1, 1);
        m.mass = r.f(0, 600000);
        m.ground = r.u8() != 0;
        m.paused = r.u8() != 0;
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
        v.push_back({name, string("1-sim/ckpt/") + name + "/stat", "", -1, 10, 0, true});
    for (auto name :
         {"beacon_on", "navigation_lights_on", "strobe_lights_on", "taxi_light_on", "fasten_seat_belts"})
        v.push_back({name, string("sim/cockpit2/switches/") + name, "", 0, 1, 0, true});
    return v;
}
struct Action {
    string label, path, button;
};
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
