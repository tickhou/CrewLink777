#pragma once
#include "session.hpp"
#include <XPLMPlugin.h>
#include <XPLMProcessing.h>
#include <XPLMDisplay.h>
#include <XPLMGraphics.h>
#include <XPLMUtilities.h>
#include <XPLMPlanes.h>
#include <XPLMDataAccess.h>
#include <XPLMMenus.h>
#include <filesystem>
#include <fstream>
#include <map>

namespace crew {
struct Ref {
    XPLMDataRef h = nullptr;
    int type = 0;
    bool writable = false;
    Ref() = default;
    explicit Ref(const string &name) {
        h = XPLMFindDataRef(name.c_str());
        if (h) {
            type = XPLMGetDataRefTypes(h);
            writable = XPLMCanWriteDataRef(h);
        }
    }
    bool scalar() const { return type & (xplmType_Int | xplmType_Float | xplmType_Double); }
    double get() const {
        if (type & xplmType_Double)
            return XPLMGetDatad(h);
        if (type & xplmType_Float)
            return XPLMGetDataf(h);
        if (type & xplmType_Int)
            return XPLMGetDatai(h);
        return 0;
    }
    void set(double v) const {
        if (!writable)
            return;
        if (type & xplmType_Double)
            XPLMSetDatad(h, v);
        else if (type & xplmType_Float)
            XPLMSetDataf(h, float(v));
        else if (type & xplmType_Int)
            XPLMSetDatai(h, int(std::round(v)));
    }
    string text() const {
        if (!(type & xplmType_Data))
            return {};
        char buf[512]{};
        int n = XPLMGetDatab(h, buf, 0, 511);
        if (n <= 0)
            return {};
        buf[std::min(511, n)] = 0;
        return buf;
    }
    template <size_t N> void array(std::array<float, N> &v) const {
        check((type & xplmType_FloatArray) && XPLMGetDatavf(h, v.data(), 0, int(N)) == int(N),
              "Missing flight array");
    }
};
inline Identity aircraft() {
    int version = 0, sdk = 0;
    XPLMHostApplicationID id;
    XPLMGetVersions(&version, &sdk, &id);
    check(version >= 11500, "Requires XP 11.50+");
    string author = Ref("sim/aircraft/view/acf_author").text();
    check(author.find("FlightFactor") != string::npos, "Select FlightFactor 777 v2");
    char file[512]{}, path[4096]{};
    XPLMGetNthAircraftModel(0, file, path);
    auto folder = std::filesystem::u8path(path).parent_path();
    std::ifstream ver(folder / "version-777.txt");
    string build;
    ver >> build;
    Identity out{Ref("sim/aircraft/view/acf_ICAO").text(), build, version / 1000};
    out.validate();
    check(Ref("1-sim/ckpt/flapLever/stat").h || XPLMFindCommand("1-sim/command/cduRlegsButton_button"),
          "Wait for FF777 systems to finish loading");
    return out;
}
struct Simulator {
    Session &link;
    XPLMCommandRef ptt = nullptr;
    bool xpKeyed = false;
    void mic(bool priority, bool down, double time) {
        if (!down) {
            link.radio.button(link.host, priority, false, time);
            return;
        }
        check(link.live(time), "Crew link required for crew PTT");
        check(!priority || link.host, "Priority PTT is Captain only");
        if (link.pilot.mode <= 0 && link.otherPilot.mode <= 0) {
            // Offline drill: never issue an xPilot command, even if it is installed.
            ptt = nullptr;
            link.radio.button(link.host, priority, true, time);
            return;
        }
        check(link.pilot.mode == (link.host ? 1 : 2), "Check xPilot Pilot / Observer login");
        check(!link.pilot.call.empty(), "Check xPilot callsign");
        if (!xpKeyed) {
            ptt = XPLMFindCommand("xpilot/ptt");
            check(ptt != nullptr, "xPilot PTT unavailable");
            check(!Ref("xpilot/ptt").get(), "Release direct xPilot PTT first");
        }
        link.radio.button(link.host, priority, true, time);
    }
    std::map<string, Ref> refs;
    std::vector<Ref> values;
    struct Hook {
        Simulator *parent = nullptr;
        unsigned id = 0;
        XPLMCommandRef cmd = nullptr;
        Ref anim;
        bool pushed = false, remoteHeld = false, localHeld = false;
        double ignore = 0, heldSince = 0;
    };
    std::vector<Hook> hooks;
    bool replaying = false, overflow = false, following = false;
    string warning;
    int missed = 0;
    double t = 0, prev = 0, nextPilot = 0;
    std::array<double, 3> filtered{};
    explicit Simulator(Session &s) : link(s) {
        link.radio.output = [this](bool active) {
            if (active && !xpKeyed && ptt) {
                xpKeyed = true;
                XPLMCommandBegin(ptt);
            } else if (!active && xpKeyed) {
                xpKeyed = false;
                XPLMCommandEnd(ptt);
            }
        };
        link.set = [this](unsigned i, float v) {
            if (std::abs(values[i].get() - v) > link.specs[i].eps)
                values[i].set(v);
        };
        link.press = [this](unsigned i, unsigned phase) { apply(i, phase); };
        link.release = [this]() { release(); };
    }
    Ref &ref(const string &name) {
        auto it = refs.find(name);
        if (it != refs.end())
            return it->second;
        return refs.emplace(name, Ref(name)).first->second;
    }
    static int capture(XPLMCommandRef, XPLMCommandPhase phase, void *ptr) {
        auto &h = *static_cast<Hook *>(ptr);
        auto &self = *h.parent;
        if (self.replaying)
            return 1;
        try {
            auto time = now();
            if (phase == xplm_CommandBegin && !h.localHeld) {
                h.ignore = time + .22;
                h.localHeld = true;
                self.link.command(h.id, 1, time);
            } else if (phase == xplm_CommandEnd && h.localHeld) {
                h.localHeld = false;
                h.ignore = time + .16;
                self.link.command(h.id, 2, time);
            }
        } catch (...) {
            self.overflow = true;
        }
        return 1;
    }
    void apply(unsigned i, unsigned phase) {
        auto &h = hooks.at(i);
        if (!h.cmd)
            return;
        replaying = true;
        h.ignore = t + .28;
        if (!phase)
            XPLMCommandOnce(h.cmd);
        else if (phase == 1 && !h.remoteHeld) {
            h.remoteHeld = true;
            h.heldSince = t;
            XPLMCommandBegin(h.cmd);
        } else if (phase == 2 && h.remoteHeld) {
            h.remoteHeld = false;
            XPLMCommandEnd(h.cmd);
        }
        replaying = false;
    }
    void release() {
        replaying = true;
        for (auto &h : hooks)
            if (h.remoteHeld) {
                h.remoteHeld = false;
                XPLMCommandEnd(h.cmd);
            }
        replaying = false;
        following = false;
    }
    void clear() {
        link.radio.reset();
        ptt = nullptr;
        release();
        for (auto &h : hooks)
            if (h.cmd)
                XPLMUnregisterCommandHandler(h.cmd, capture, 1, &h);
        hooks.clear();
        refs.clear();
        values.clear();
        nextPilot = prev = 0;
        overflow = false;
    }
    Bytes bind() {
        clear();
        warning.clear();
        missed = 0;
        Bytes caps;
        for (const auto &spec : link.specs) {
            Ref r(spec.path);
            if ((!r.writable || !r.scalar()) && !spec.alternate.empty())
                r = Ref(spec.alternate);
            values.push_back(r);
            caps += char(r.writable && r.scalar());
        }
        hooks.resize(link.buttons.size());
        for (unsigned i = 0; i < hooks.size(); i++) {
            auto &h = hooks[i];
            auto &spec = link.buttons[i];
            h.parent = this;
            h.id = i;
            h.cmd = XPLMFindCommand(spec.path.c_str());
            if (h.cmd) {
                if (!spec.button.empty())
                    h.anim = Ref(spec.button);
                h.pushed = h.anim.get() > .5;
                XPLMRegisterCommandHandler(h.cmd, capture, 1, &h);
            }
            caps += char(h.cmd != nullptr);
        }
        for (auto name :
             {"local_x", "local_y", "local_z", "local_vx", "local_vy", "local_vz", "P", "Q", "R", "q"}) {
            auto &r = ref(string("sim/flightmodel/position/") + name);
            check(r.writable, "Motion datarefs unavailable");
        }
        return caps;
    }
    Pilot readPilot() {
        if (t >= nextPilot) {
            nextPilot = t + 1;
            refs["xpilot/login/status"] = Ref("xpilot/login/status");
            refs["xpilot/login/callsign"] = Ref("xpilot/login/callsign");
        }
        Ref &status = ref("xpilot/login/status");
        if (!status.h)
            return {};
        auto call = ref("xpilot/login/callsign").text();
        if (call.size() > 12 ||
            call.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != string::npos)
            call.clear();
        return {std::clamp(int(status.get()), 0, 2), call};
    }
    const string pos = "sim/flightmodel/position/";
    const string control = "sim/cockpit2/controls/";
    const string throttle = "sim/cockpit2/engine/actuators/throttle_ratio";
    std::array<string, 3> xyz{"local_x", "local_y", "local_z"}, vxyz{"local_vx", "local_vy", "local_vz"},
        pqr{"P", "Q", "R"}, axis{"yoke_pitch_ratio", "yoke_roll_ratio", "yoke_heading_ratio"};
    Motion sample() {
        check(!ref("sim/time/is_in_replay").get(), "Replay. Link stopped");
        check(ref("sim/time/sim_speed").get() <= 1, "Set simulation rate to 1x");
        int path = 0;
        auto &over = ref("sim/operation/override/override_planepath");
        if (over.type & xplmType_IntArray)
            XPLMGetDatavi(over.h, &path, 0, 1);
        check(!path, "Another plugin controls flight path");
        Motion m;
        m.paused = ref("sim/time/paused").get() != 0;
        m.ground = ref("sim/flightmodel/failures/onground_any").get() != 0;
        m.lat = ref(pos + "latitude").get();
        m.lon = ref(pos + "longitude").get();
        m.alt = ref(pos + "elevation").get();
        m.mass = float(ref("sim/flightmodel/weight/m_total").get());
        ref(pos + "q").array(m.q);
        ref(throttle).array(m.thrust);
        for (auto &x : m.thrust)
            x = std::clamp(x, -1.f, 1.5f);
        auto unit = [this](const string &s, float min = -1.f) {
            return std::clamp(float(ref(control + s).get()), min, 1.f);
        };
        for (int i = 0; i < 3; i++) {
            m.vel[i] = float(ref(pos + vxyz[i]).get());
            m.rates[i] = float(ref(pos + pqr[i]).get());
            m.stick[i] = unit(axis[i]);
        }
        m.brakes = {unit("left_brake_ratio", 0), unit("right_brake_ratio", 0)};
        const char *dials[] = {"heading_dial_deg_mag_pilot", "altitude_dial_ft", "airspeed_dial_kts_mach",
                               "vvi_dial_fpm"};
        for (int i = 0; i < 4; i++)
            m.dials[i] = float(ref(string("sim/cockpit2/autopilot/") + dials[i]).get());
        m.trim = unit("elevator_trim");
        return m;
    }
    void observe() {
        for (unsigned j = 0; j < values.size(); j++)
            if (link.allowed(j)) {
                auto v = float(values[j].get());
                auto &reg = link.regs[j];
                if (reg.quietUntil > t)
                    continue;
                if (reg.quietUntil > 0) {
                    if (std::abs(v - reg.observed) > std::max(.01f, link.specs[j].eps)) {
                        warning = "Check " + link.specs[j].label + " on both panels";
                        missed++;
                    }
                    reg.quietUntil = 0;
                    reg.observed = v;
                }
                link.local(j, v, t);
            }
        for (auto &h : hooks)
            if (h.cmd) {
                if (h.remoteHeld && t - h.heldSince > 5)
                    apply(h.id, 2);
                if (!h.anim.scalar())
                    continue;
                bool down = h.anim.get() > .5;
                if (down && !h.pushed && !h.remoteHeld && !h.localHeld && t > h.ignore)
                    link.command(h.id, 0, t);
                h.pushed = down;
            }
    }
    // Mirror the flying seat without taking the flight model away from FF.
    // No persistent simulator override is set. Keep scenery-origin changes local.
    void follow() {
        auto m = link.other;
        double x, y, z;
        XPLMWorldToLocal(m.lat, m.lon, m.alt, &x, &y, &z);
        double delta = std::clamp(t - prev, 0., .08);
        double age =
            std::clamp(t - link.clock.last + link.clock.lag + .5 * link.clock.rtt, 0., m.ground ? .08 : .20);
        std::array<double, 3> target{x, y, z};
        for (int i = 0; i < 3; i++) {
            target[i] += m.vel[i] * age;
            double predicted = filtered[i] + delta * m.vel[i];
            if (!following || std::abs(predicted - target[i]) > 12)
                filtered[i] = target[i];
            else
                filtered[i] = predicted + (target[i] - predicted) * (1 - std::exp(-delta / .045));
            ref(pos + xyz[i]).set(filtered[i]);
            ref(pos + vxyz[i]).set(m.vel[i]);
            ref(pos + pqr[i]).set(m.rates[i]);
            ref(control + axis[i]).set(m.stick[i]);
        }
        XPLMSetDatavf(ref(pos + "q").h, m.q.data(), 0, 4);
        if (ref(throttle).writable)
            XPLMSetDatavf(ref(throttle).h, m.thrust.data(), 0, 2);
        ref(control + "left_brake_ratio").set(m.brakes[0]);
        ref(control + "right_brake_ratio").set(m.brakes[1]);
        ref(control + "elevator_trim").set(m.trim);
        following = true;
    }
    void tick(double time) {
        t = time;
        check(!overflow, "Command overflow. Re-pair");
        auto current = readPilot();
        if (current.mode != link.pilot.mode || current.call != link.pilot.call)
            link.radio.cancel(link.host);
        link.pilot = current;
        link.motion = sample();
        link.tick(t, [this]() { observe(); });
        if (!link.live(t)) {
            release();
        } else if (link.flying())
            following = false;
        else
            follow();
        prev = t;
    }
};
} // namespace crew
