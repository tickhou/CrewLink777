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
#include "ff_binding.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace crew {
struct Ref {
    XPLMDataRef h = nullptr;
    int type = 0;
    bool writable = false;
    int element = -1;
    // An optional index comes exclusively from the compiled local profile.
    static Ref input(const string &path) {
        if (path.size() < 4 || path.back() != ']')
            return Ref(path);
        auto pos = path.size() - 3;
        if (path[pos] != '[' || path[pos + 1] < '0' || path[pos + 1] > '9')
            return {};
        Ref ref(path.substr(0, pos));
        ref.element = path[pos + 1] - '0';
        float test = 0;
        if (!(ref.type & xplmType_FloatArray) || XPLMGetDatavf(ref.h, &test, ref.element, 1) != 1)
            return {};
        return ref;
    }
    Ref() = default;
    explicit Ref(const string &name) {
        h = XPLMFindDataRef(name.c_str());
        if (h) {
            type = XPLMGetDataRefTypes(h);
            writable = XPLMCanWriteDataRef(h);
        }
    }
    bool scalar() const { return element >= 0 || type & (xplmType_Int | xplmType_Float | xplmType_Double); }
    double get() const {
        if (element >= 0) {
            float value = 0;
            return XPLMGetDatavf(h, &value, element, 1) == 1 ? value : double(NAN);
        }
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
        if (element >= 0) {
            float value = float(v);
            XPLMSetDatavf(h, &value, element, 1);
            return;
        }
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
    const string model = Ref("sim/aircraft/view/acf_ICAO").text();
    char file[512]{}, path[4096]{};
    XPLMGetNthAircraftModel(0, file, path);
    const auto acf = std::filesystem::u8path(path);
    if (author.find("FlightFactor") == string::npos)
        return identifyOther(acf, model, author, version / 1000);
    auto folder = acf.parent_path();
    check(model == "B772" || model == "B77W", "Unsupported FlightFactor aircraft");
    std::ifstream ver(folder / "version-777.txt");
    string build;
    ver >> build;
    Identity out{model, build, version / 1000};
    out.validate();
    check(Ref("1-sim/ckpt/flapLever/stat").h || XPLMFindCommand("1-sim/command/cduRlegsButton_button"),
          "Wait for FF777 systems to finish loading");
    return out;
}
struct SwitchBinding {
    Ref ref;
    XPLMCommandRef toggle = nullptr;
    FFDetents detents{};
    bool available() const { return (ref.scalar() && ref.writable) || toggle || detents.available(); }
};
inline SwitchBinding switchBinding(const Datum &spec, bool ff = true) {
    if (ff && spec.label == "PARK BRAKE") {
        auto trigger = XPLMFindCommand("1-sim/command/parkbrake_trigger");
        Ref handle("1-sim/ckpt/parkbrake/anim");
        if (trigger && handle.scalar())
            return {handle, trigger};
    }
    Ref direct = Ref::input(spec.path);
    if ((!direct.scalar() || !direct.writable) && !spec.alternate.empty())
        direct = Ref::input(spec.alternate);
    if (ff && ffSelector(spec.label)) {
        Ref anim("1-sim/ckpt/" + spec.label + "/anim");
        if (anim.scalar()) {
            auto directCommand = FFDetents::discover(spec);
            if (directCommand.available())
                return {anim, nullptr, directCommand};
            if (!direct.scalar() || !direct.writable) {
                auto step = FFDetents::discoverSteps(spec);
                if (step.available())
                    return {anim, nullptr, step};
            }
        }
    }
    if (direct.scalar() && direct.writable)
        return {direct};
    if (!ff)
        return {};
    // Only exact two-position values can use the toggle fallback. Never
    // toggle a guarded control, or infer a position between detents.
    for (auto base : {"beaconLightSwitch",
                      "navLightSwitch",
                      "strobeLightSwitch",
                      "taxiLightSwitch",
                      "wingLightSwitch",
                      "logoLightSwitch",
                      "runwayTurnoffLeftSwitch",
                      "runwayTurnoffRightSwitch",
                      "landingLightLeftSwitch",
                      "landingLightRightSwitch",
                      "landingLightNoseSwitch",
                      "mcpFdLSwitch",
                      "mcpFdRSwitch",
                      "mcpAtSwitchL",
                      "mcpAtSwitchR",
                      "mcpAltModeSwitch",
                      "mcpApDiscSwitch",
                      "fuelLeftAftPumpSwitch",
                      "fuelLeftFwdPumpSwitch",
                      "fuelRightAftPumpSwitch",
                      "fuelRightFwdPumpSwitch",
                      "fuelCenterLPumpSwitch",
                      "fuelCenterRPumpSwitch",
                      "windowFwdLeftSwitch",
                      "windowFwdRightSwitch",
                      "windowSideLeftSwitch",
                      "windowSideRightSwitch",
                      "startAutostartSwitch"}) {
        if (spec.label != base)
            continue;
        Ref anim("1-sim/ckpt/" + spec.label + "/anim");
        for (auto suffix : {"_trigger", "_button"}) {
            auto cmd = XPLMFindCommand(("1-sim/command/" + spec.label + suffix).c_str());
            if (cmd && anim.scalar())
                return {anim, cmd};
        }
    }
    return {};
}
struct CduReader {
    Ref ok, rows, width, symbols;
    bool center = false;
    void bind(char unit) {
        center = unit == 'C';
        string prefix = string("1-sim/cdu") + unit + "/";
        ok = Ref(prefix + "ok");
        rows = Ref(prefix + "display/numOfLines");
        width = Ref(prefix + "display/numOfSymbolsInLine");
        symbols = Ref(prefix + "display/symbols");
    }
    bool display() const { return rows.scalar() && width.scalar() && (symbols.type & xplmType_Data); }
    CduCheck read() const {
        CduCheck out;
        if (!ok.scalar())
            return out;
        auto power = ok.get();
        if (power != 1 && power != 0)
            return out;
        out.power = uint8_t(power);
        if (!power || !display())
            return out;
        double h = rows.get(), w = width.get();
        if (!(h >= 2 && h <= 32 && w >= 4 && w <= 64 && std::floor(h) == h && std::floor(w) == w))
            return out;
        char screen[32 * 64]{};
        int n = int(h * w);
        if (XPLMGetDatab(symbols.h, screen, 0, n) != n)
            return out;
        out.readPrompts(screen, int(h), int(w), center);
        out.title = CduCheck::checksum(screen, int(w));
        out.scratch = CduCheck::checksum(screen + n - int(w), int(w));
        return out;
    }
};
} // namespace crew
#include "training.hpp"
namespace crew {
struct Simulator {
    Training training;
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
    std::vector<XPLMCommandRef> toggle;
    std::vector<FFDetents> detents;
    struct SwitchMotion {
        Ref anim;
        double until = 0;
        float expected = 0;
        unsigned seen = 0, missing = 0;
        void expect(float goal, double time) {
            until = 0;
            if (!anim.scalar())
                return;
            auto v = anim.get();
            if (!std::isfinite(v) || std::abs(v - goal) < .02)
                return;
            expected = goal;
            until = time + 1.25;
        }
        void sample(double time) {
            if (!until)
                return;
            if (std::abs(anim.get() - expected) < .02) {
                ++seen;
                until = 0;
            } else if (time > until) {
                ++missing;
                until = 0;
            }
        }
    };
    std::vector<SwitchMotion> switchMotion;
    std::array<Ref, std::size(systemLamps)> systemRefs{};
    std::array<CduReader, 3> cdu{};
    std::array<CduCheck, 3> lastCdu{};
    std::array<CduCheck, 3> priorCdu{};
    uint32_t prompt(unsigned id, bool animation = false) const {
        if (!link.profile.ff())
            return 0;
        int slot = cduSlot(link.buttons.at(id).label);
        if (slot < 0)
            return 0;
        auto unit = slot / 12, index = slot % 12;
        if (animation && priorCdu[unit].uplink[index])
            return priorCdu[unit].uplink[index];
        return cdu[unit].read().uplink[index];
    }
    string systemDifference;
    double systemSince = 0;
    std::array<Rotary, 4> knobs{};
    static constexpr const char *ffDials[]{"hdg", "alt", "spd", "vs"};
    std::array<Ref, 4> angles{}, dialRefs{}, nativeDials{};
    std::array<Ref, 11> lamps{};
    std::array<Ref, std::size(modePaths)> modes{};
    std::array<Ref, std::size(windowNames)> windows{};
    std::array<AutoAlign, 4> align{};
    std::array<Ref, 6> columns{};
    Columns rendered{};
    double renderedAt = 0;
    uint8_t matchedColumns = 0;
    uint32_t renderedEpoch = 0;
    ModeMonitor monitor;
    string mcpAlert;
    struct Hook {
        Simulator *parent = nullptr;
        unsigned id = 0;
        XPLMCommandRef cmd = nullptr;
        Ref anim;
        bool pushed = false, remoteHeld = false, localHeld = false;
        double ignore = 0, heldSince = 0, pulseEnd = 0;
        // A local indication only. Never replay a click on missing feedback.
        double watchUntil = 0;
        unsigned observed = 0, unconfirmed = 0;
        void samplePress(double time, double value) {
            if (!watchUntil)
                return;
            if (time > watchUntil || localHeld) {
                unconfirmed++;
                if (parent && !localHeld) {
                    parent->warning = "No press seen / " + parent->link.buttons[id].label;
                    parent->warningUntil = time + 3;
                }
                watchUntil = 0;
            } else if (value > .12) {
                observed++;
                watchUntil = 0;
            }
        }
    };
    std::vector<Hook> hooks;
    bool replaying = false, overflow = false, following = false;
    string warning;
    int missed = 0;
    double warningUntil = 0;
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
            auto actual = values[i].get();
            switchMotion[i].expect(v, t);
            if (detents[i].stepped()) {
                detents[i].request(v, t);
            } else if (detents[i].available()) {
                if (auto cmd = detents[i].target(actual, v)) {
                    replaying = true;
                    XPLMCommandOnce(cmd);
                    replaying = false;
                }
            } else if (toggle[i]) {
                if ((actual == 0 || actual == 1) && (v == 0 || v == 1) && actual != v) {
                    replaying = true;
                    XPLMCommandOnce(toggle[i]);
                    replaying = false;
                }
            } else if (std::abs(actual - v) > link.specs[i].eps)
                values[i].set(v);
        };
        link.allowPrompt = [this](unsigned i, uint32_t remote) {
            auto here = prompt(i);
            if (here == remote && here != 5)
                return true;
            // Do not queue a load or turn a late LOAD into a second REQUEST.
            warning = (here | remote) & 0x80000000u ? "CDU C / service key blocked"
                                                    : "CHECK CDU / REQUEST or LOAD locally";
            warningUntil = t + 6;
            missed++;
            return false;
        };
        link.press = [this](unsigned i, unsigned phase) {
            if (link.profile.ff() && isRotary(i))
                knobs[(i - rotaryStart) / 2].remote(t);
            auto &h = hooks.at(i);
            if (link.profile.ff() && (i < rotaryStart || h.anim.scalar())) {
                // Stretch a short mouse edge across rendered frames. Do not
                // repeat mode toggles in response to a delayed indication.
                if (phase == 2) {
                    if (h.remoteHeld)
                        h.pulseEnd = std::max(t, h.heldSince + .095);
                } else {
                    if (h.remoteHeld)
                        apply(i, 2);
                    if (h.anim.scalar() && !h.localHeld && h.anim.get() <= .035) {
                        if (h.watchUntil)
                            h.unconfirmed++;
                        h.watchUntil = t + .45;
                    }
                    apply(i, 1);
                    if (h.watchUntil)
                        h.samplePress(t, h.anim.get());
                    h.pulseEnd = phase == 0 ? t + .095 : 0;
                }
            } else
                apply(i, phase);
        };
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
                if (self.link.profile.ff() && isRotary(h.id))
                    self.knobs[(h.id - rotaryStart) / 2].localKey(time);
                h.ignore = time + .22;
                h.localHeld = true;
                self.link.command(h.id, 1, time, self.prompt(h.id));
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
            h.pulseEnd = 0;
            h.remoteHeld = false;
            XPLMCommandEnd(h.cmd);
        }
        replaying = false;
    }
    void release(bool paused = false) {
        if (!paused)
            training.stop();
        for (auto &d : detents)
            d.reset();
        for (auto &m : switchMotion)
            m.until = 0;
        matchedColumns = 0;
        replaying = true;
        for (auto &h : hooks) {
            h.watchUntil = h.pulseEnd = 0;
            if (h.remoteHeld) {
                h.remoteHeld = false;
                XPLMCommandEnd(h.cmd);
            }
        }
        replaying = false;
        following = false;
        rendered = {};
        renderedAt = 0;
        for (auto &k : knobs)
            k.stop();
        monitor = {};
        align = {};
        mcpAlert.clear();
        systemDifference.clear();
        systemSince = 0;
    }
    void clear() {
        link.radio.reset();
        ptt = nullptr;
        release();
        for (auto &h : hooks)
            if (h.cmd)
                XPLMUnregisterCommandHandler(h.cmd, capture, 1, &h);
        hooks.clear();
        knobs = {};
        training = {};
        refs.clear();
        values.clear();
        toggle.clear();
        detents.clear();
        switchMotion.clear();
        cdu = {};
        angles = {};
        nativeDials = {};
        columns = {};
        lamps = {};
        windows = {};
        systemRefs = {};
        nextPilot = prev = 0;
        overflow = false;
    }
    Bytes bind(const Identity &id) {
        check(!link.wire.open(), "Disconnect before changing aircraft");
        clear();
        link.selectProfile(id);
        return bind();
    }
    Bytes bind() {
        check(!link.wire.open(), "Already connected");
        clear();
        bool ff = link.profile.ff();
        warning.clear();
        missed = 0;
        Bytes caps;
        for (const auto &spec : link.specs) {
            auto entry = switchBinding(spec, ff);
            detents.push_back(entry.detents);
            SwitchMotion movement;
            if (ff && ffSelector(spec.label))
                movement.anim = Ref("1-sim/ckpt/" + spec.label + "/anim");
            switchMotion.push_back(movement);
            values.push_back(entry.ref);
            toggle.push_back(entry.toggle);
            caps += char(entry.available());
        }
        priorCdu = {};
        lastCdu = {};
        if (ff) {
            for (unsigned i = 0; i < cdu.size(); i++)
                cdu[i].bind("LRC"[i]);
            for (unsigned i = 0; i < systemRefs.size(); i++)
                systemRefs[i] = Ref(string("1-sim/ckpt/lamps/") + systemLamps[i]);
            for (unsigned i = 0; i < columns.size(); i++)
                columns[i] = Ref(string("1-sim/ckpt/") + columnPaths[i] + "/anim");
            for (int i = 0; i < 4; i++) {
                angles[i] = Ref(string("1-sim/ckpt/mcp") + knobBases[i] + "Rotary/anim");
                nativeDials[i] = Ref(string("1-sim/output/mcp/") + ffDials[i]);
            }
            for (unsigned i = 0; i < lamps.size(); i++)
                lamps[i] = Ref(string("1-sim/ckpt/lamps/mcp") + lampNames[i]);

            for (unsigned i = 0; i < windows.size(); i++)
                windows[i] = Ref(string("1-sim/output/mcp/") + windowNames[i]);
        }
        for (int i = 0; i < 4; i++)
            dialRefs[i] = Ref(string("sim/cockpit2/autopilot/") + dialPaths[i]);
        for (unsigned i = 0; i < modes.size(); i++)
            modes[i] = Ref(string("sim/cockpit2/autopilot/") + modePaths[i]);
        hooks.resize(link.buttons.size());
        for (unsigned i = 0; i < hooks.size(); i++) {
            auto &h = hooks[i];
            auto &spec = link.buttons[i];
            h.parent = this;
            h.id = i;
            h.cmd = XPLMFindCommand(spec.path.c_str());
            if (!spec.button.empty())
                h.anim = Ref(spec.button);
            h.pushed = h.anim.get() > .10;
            if (h.cmd)
                XPLMRegisterCommandHandler(h.cmd, capture, 1, &h);
            caps += char(h.cmd ? 1 : ff && h.anim.scalar() ? 2 : 0);
        }
        for (auto name :
             {"local_x", "local_y", "local_z", "local_vx", "local_vy", "local_vz", "P", "Q", "R", "q"}) {
            auto &r = ref(string("sim/flightmodel/position/") + name);
            check(r.writable, "Motion datarefs unavailable");
        }
        training.bind(link.profile);
        loadLimits();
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
    // The Captain owns the load sheet independently of who flies. Changing PF
    // must never cause a reverse copy of an old passenger or fuel load.
    static constexpr const char *emptyPath = "sim/aircraft/weight/acf_m_empty";
    static constexpr const char *payloadPath = "sim/flightmodel/weight/m_fixed";
    static constexpr const char *stationPath = "sim/flightmodel/weight/m_stations";
    static constexpr const char *tankPath = "sim/flightmodel/weight/m_fuel";
    static constexpr const char *cgPath = "sim/flightmodel/misc/cgz_ref_to_default";
    static constexpr const char *percentPath = "sim/flightmodel2/misc/cg_offset_z_mac";
    LoadLimits limits;
    string loadProblem, loadCandidate;
    double nextLoad = 0, loadSince = 0;
    unsigned rejected = 0;
    bool verifying = false;
    Load expected;
    bool slots(const char *path, Slots &out) {
        auto &r = ref(path);
        return (r.type & xplmType_FloatArray) &&
               XPLMGetDatavf(r.h, out.data(), 0, int(out.size())) == int(out.size());
    }
    void loadLimits() {
        limits = {};
        loadProblem.clear();
        loadCandidate.clear();
        nextLoad = 0;
        loadSince = 0;
        rejected = 0;
        verifying = false;
        if (!link.profile.ff())
            return;
        // Conservative plugin limits in kg, independent of the peer. Never
        // change aircraft definition, empty mass, tank geometry or limits.
        Slots ratios{};
        if (slots("sim/aircraft/overflow/acf_tank_rat", ratios) && std::abs(sumKg(ratios) - 1) < .002f) {
            bool large = ref("sim/aircraft/view/acf_ICAO").text() == "B77W";
            limits.gross = large ? 354000 : 298000;
            float capacity = large ? 145513.f : 137484.f;
            for (int i = 0; i < 9; i++)
                if (ratios[i] > 0 && ratios[i] <= 1)
                    limits.tanks[i] = capacity * ratios[i];
        }
        Slots maximum{};
        if (slots("sim/aircraft/weight/acf_m_station_max", maximum))
            for (int i = 0; i < 9; i++)
                if (maximum[i] > 1 && maximum[i] < 160000)
                    limits.stations[i] = maximum[i];
    }
    void readLoad(Motion &m) {
        auto &x = m.load;
        auto &mass = ref(emptyPath);
        auto &fixed = ref(payloadPath);
        auto &cg = ref(cgPath);
        if (!mass.scalar() || !fixed.scalar() || !cg.scalar() || !slots(tankPath, x.tanks))
            return;
        x.empty = float(mass.get());
        x.payload = float(fixed.get());
        x.cg = float(cg.get());
        x.stationMode = sumKg(limits.stations) > 1;
        if (x.stationMode && !slots(stationPath, x.stations))
            return;
        auto &percent = ref(percentPath);
        auto value = percent.get();
        if (percent.scalar() && value >= 0 && value <= 100)
            x.mac = float(value);
        x.parked = m.ground && std::hypot(m.vel[0], m.vel[2]) < .4 &&
                   ref(control + "parking_brake_ratio").get() > .95;
        x.valid = true;
        x.valid = x.consistent(m.mass, m.systems.fuel);
    }
    string matchLoad() {
        auto &a = link.motion;
        auto &b = link.other;
        auto &x = a.load;
        auto &y = b.load;
        if (!x.consistent(a.mass, a.systems.fuel) || !y.consistent(b.mass, b.systems.fuel))
            return "CHECK FF WEIGHT DATA";
        if (std::abs(x.empty - y.empty) > 25)
            return "CHECK FF EMPTY MASS";
        const bool station = x.stationMode && y.stationMode;
        bool payload =
            std::abs(x.payload - y.payload) > 1 || (station && maximumGap(x.stations, y.stations) > 1);
        bool cg = std::abs(x.cg - y.cg) > .005;
        float delta = maximumGap(x.tanks, y.tanks);
        bool fuel = delta > 2;
        if (verifying) {
            bool accepted = maximumGap(x.tanks, expected.tanks) < 8 &&
                            std::abs(x.payload - expected.payload) < 5 &&
                            std::abs(x.cg - expected.cg) < .015 &&
                            (!station || maximumGap(x.stations, expected.stations) < 5);
            if (accepted)
                rejected = 0;
            else
                ++rejected;
            verifying = false;
        }
        if (!payload && !cg && !fuel) {
            rejected = 0;
            if (std::abs(a.mass - b.mass) > 30)
                return "CHECK GROSS WEIGHT";
            if (std::abs(a.systems.fuel - b.systems.fuel) > 8)
                return "CHECK TOTAL FUEL";
            if (x.mac >= 0 && y.mac >= 0 && std::abs(x.mac - y.mac) > .3)
                return "CHECK CG % MAC";
            return {};
        }
        string mismatch = payload ? "CHECK PAYLOAD" : cg ? "CHECK ZFW CG" : "CHECK TANK FUEL";
        if (link.host)
            return mismatch;
        if (rejected >= 2)
            return "FF LOAD WRITE REJECTED";
        if (!limits.accepts(y, b.mass, station))
            return "CHECK LOAD LIMITS";
        bool parked = x.parked && y.parked && a.ground && b.ground && std::hypot(b.vel[0], b.vel[2]) < .4 &&
                      ref(control + "parking_brake_ratio").get() > .95;
        bool drift = !a.ground && !b.ground && !payload && !cg && delta <= 20 &&
                     std::abs(a.systems.fuel - b.systems.fuel) <= 30;
        if (!parked && !drift)
            return mismatch;
        auto &tankRef = ref(tankPath);
        auto &payloadRef = ref(station ? stationPath : payloadPath);
        auto &cgRef = ref(cgPath);
        if (fuel && !tankRef.writable)
            return "TANK FUEL READ ONLY";
        if ((payload || cg) && (!payloadRef.writable || (!station && !cgRef.writable)))
            return "PAYLOAD / CG READ ONLY";
        // A mixed simulator pair can only use aggregate payload and ZFW CG.
        // With stations use their distribution exclusively, then read back CG.
        if (payload || cg) {
            if (station)
                XPLMSetDatavf(payloadRef.h, y.stations.data(), 0, 9);
            else {
                if (payload)
                    payloadRef.set(y.payload);
                cgRef.set(y.cg);
            }
        }
        if (fuel)
            XPLMSetDatavf(tankRef.h, y.tanks.data(), 0, 9);
        expected = y;
        verifying = true;
        return mismatch;
    }
    void balance() {
        if (!link.profile.ff() || !link.live(t) || t < nextLoad)
            return;
        nextLoad = t + 1;
        string reason = matchLoad();
        if (reason != loadCandidate) {
            loadCandidate = reason;
            loadSince = t;
            loadProblem.clear();
        }
        if (t - loadSince >= 3 || rejected >= 2)
            loadProblem = reason;
    }
    Motion sample() {
        check(!ref("sim/time/is_in_replay").get(), "Replay. Link stopped");
        check(ref("sim/time/sim_speed").get() <= 1, "Set simulation rate to 1x");
        int path = 0;
        auto &over = ref("sim/operation/override/override_planepath");
        if (over.type & xplmType_IntArray)
            XPLMGetDatavi(over.h, &path, 0, 1);
        check(!path, "Another plugin controls flight path");
        Motion m;
        for (unsigned i = 0; i < columns.size(); i++) {
            if (!columns[i].scalar())
                continue;
            auto v = columns[i].get();
            if (std::isfinite(v) && std::abs(v) <= 180) {
                m.columns.value[i] = float(v);
                m.columns.mask |= uint8_t(1u << i);
            }
        }
        m.paused = ref("sim/time/paused").get() != 0;
        m.ground = ref("sim/flightmodel/failures/onground_any").get() != 0;
        m.lat = ref(pos + "latitude").get();
        m.lon = ref(pos + "longitude").get();
        m.alt = ref(pos + "elevation").get();
        m.mass = float(ref("sim/flightmodel/weight/m_total").get());
        ref(pos + "q").array(m.q);
        auto &power = ref(throttle);
        const int count = link.profile.engineCount();
        check((power.type & xplmType_FloatArray) &&
                  XPLMGetDatavf(power.h, m.thrust.data(), 0, count) == count,
              "Missing throttle array");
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
        auto readStatus = [](const Ref &r, bool lamp) -> uint8_t {
            if (!r.scalar())
                return unknown;
            auto v = r.get();
            if (!std::isfinite(v) || v < 0 || v > 254)
                return unknown;
            return lamp ? uint8_t(v > .01) : uint8_t(std::round(v));
        };
        for (int i = 0; i < 4; i++) {
            auto v = dialRefs[i].get();
            if (dialRefs[i].scalar() && std::isfinite(v) && std::abs(v) <= 100000) {
                m.dials[i] = float(v);
                m.deck.dials |= uint8_t(1 << i);
            }
            if (angles[i].scalar())
                m.deck.rotaries |= uint8_t(1 << i);
        }
        for (unsigned i = 0; i < lamps.size(); i++)
            m.deck.lamps[i] = readStatus(lamps[i], true);
        for (unsigned i = 0; i < modes.size(); i++)
            m.deck.modes[i] = readStatus(modes[i], false);
        // A native numeric indication can supersede X-Plane's generic
        // selector. Display strings, out-of-unit values and NaNs never drive a knob.
        for (int i = 0; i < 4; ++i) {
            if (!nativeDials[i].scalar())
                continue;
            float v = float(nativeDials[i].get());
            if (validDial(i, v, m.deck.mach())) {
                m.dials[i] = v;
                m.deck.dials |= uint8_t(1 << i);
            }
        }
        for (unsigned i = 0; i < windows.size(); i++) {
            auto bit = readStatus(windows[i], false);
            m.deck.windows[i] = bit <= 1 ? bit : unknown;
        }
        for (unsigned i = 0; i < systemRefs.size(); i++) {
            auto on = readStatus(systemRefs[i], true);
            if (on == unknown)
                continue;
            m.systems.available |= 1u << i;
            if (on)
                m.systems.lamps |= 1u << i;
        }
        priorCdu = lastCdu;
        for (unsigned i = 0; i < cdu.size(); i++)
            lastCdu[i] = cdu[i].read();
        m.systems.cdu = lastCdu;
        auto &fuel = ref("sim/flightmodel/weight/m_fuel_total");
        auto kg = fuel.get();
        if (fuel.scalar() && kg >= 0 && kg <= 300000)
            m.systems.fuel = float(kg);
        auto &engines = ref("sim/flightmodel/engine/ENGN_N1_");
        std::array<float, 2> n1{};
        if ((engines.type & xplmType_FloatArray) && XPLMGetDatavf(engines.h, n1.data(), 0, count) == count) {
            for (int i = 0; i < count; i++)
                if (n1[i] >= 0 && n1[i] <= 200)
                    m.systems.n1[i] = n1[i];
        }
        if (link.profile.ff())
            readLoad(m);
        training.read(m, t, link.host, (link.other.extra.consent & ExtraSystems::Faults) != 0);
        m.trim = unit("elevator_trim");
        return m;
    }
    string report() {
        auto plane = aircraft();
        if (!link.wire.open() && !link.active)
            link.selectProfile(plane);
        else
            link.me.compatible(plane);
        std::ostringstream out;
        out << "CrewLink 777 0.6.0-alpha.1 / " << plane.model << " XP" << plane.xp << " build "
            << plane.version << "\n"
            << "Interface discovery only. Not a test of aircraft response.\n";
        auto shared = [&](unsigned i) {
            return link.active ? (link.allowed(i) ? " [common]" : " [not paired or superseded]") : "";
        };
        if (link.active) {
            const auto &local = link.motion.extra;
            const auto &other = link.other.extra;
            out << "Yoke verified write mask: " << unsigned(matchedColumns)
                << " / remote mask: " << unsigned(link.other.columns.mask) << "\n";
            auto details = [&](const auto &x, const auto &y, const auto &names) {
                for (size_t i = 0; i < x.count; ++i)
                    if (x.has(i) && y.has(i) && x.on(i) != y.on(i))
                        out << "DIFFERENCE " << names[i] << " / local " << x.on(i) << " peer " << y.on(i)
                            << "\n";
            };
            details(local.ramp, other.ramp, groundLabels);
            details(local.cautions, other.cautions, cautionNames);
            details(local.breakers, other.breakers, breakerNames);
            for (size_t i = 0; i < Breakers::count; ++i)
                if (local.breakers.has(i))
                    out << "FF CB " << breakerNames[i]
                        << (local.allowsPull(i) ? " / candidate pull" : " / compare only") << "\n";
            details(local.failures, other.failures, failureKeys);
        }
        if (link.active)
            out << "Paired inputs: " << std::count(link.common.begin(), link.common.end(), char(1))
                << ". Press samples measure local animation only.\n";
        for (unsigned i = 0; i < link.specs.size(); i++) {
            auto &f = link.specs[i];
            auto b = switchBinding(f, plane.ff());
            out << (b.detents.stepped()     ? "STEP + ANIMATION"
                    : b.detents.available() ? "SET_N"
                    : b.toggle              ? "TOGGLE"
                    : b.available()         ? "VALUE"
                                            : "MISSING")
                << shared(i) << " " << f.label << " / " << f.path;
            if (link.active && i < switchMotion.size() && switchMotion[i].anim.scalar())
                out << " / animation reached " << switchMotion[i].seen << " / missing "
                    << switchMotion[i].missing;
            out << "\n";
        }
        for (unsigned i = 0; i < link.buttons.size(); i++) {
            auto &b = link.buttons[i];
            bool cmd = XPLMFindCommand(b.path.c_str());
            bool anim = !b.button.empty() && Ref(b.button).scalar();
            out << (cmd    ? (anim ? "COMMAND + ANIMATION" : "COMMAND")
                    : anim ? "OBSERVE ONLY"
                           : "MISSING")
                << (link.partialButton(i) ? " [one-way or status only]" : shared(link.key(i))) << " "
                << b.label << " / " << b.path;
            if (link.active && anim && i < hooks.size()) {
                const auto &h = hooks[i];
                out << " / press samples " << h.observed << " / unconfirmed " << h.unconfirmed;
            }
            out << "\n";
        }
        auto sensor = [&](const string &name, bool visual = false) {
            Ref r(name);
            out << (!r.scalar()                                                               ? "MISSING"
                    : (visual && r.writable && (r.type & (xplmType_Float | xplmType_Double))) ? "VISUAL R/W"
                                                                                              : "SENSOR")
                << " " << name << "\n";
        };
        for (auto p : {"sim/flightmodel/weight/m_total", "sim/flightmodel/weight/m_fuel_total"})
            sensor(p);
        if (plane.ff()) {
            for (auto p : {emptyPath, payloadPath, cgPath, percentPath})
                sensor(p);
            for (auto p : {stationPath, tankPath}) {
                Ref r(p);
                out << (!(r.type & xplmType_FloatArray) ? "MISSING"
                        : r.writable                    ? "LOAD ARRAY R/W"
                                                        : "SENSOR")
                    << " " << p << "\n";
            }
            for (auto p : columnPaths)
                sensor(string("1-sim/ckpt/") + p + "/anim", true);
            for (auto n : knobBases)
                sensor(string("1-sim/ckpt/mcp") + n + "Rotary/anim");
            for (auto p : ffDials)
                sensor(string("1-sim/output/mcp/") + p);
            for (auto p : windowNames)
                sensor(string("1-sim/output/mcp/") + p);
            for (auto p : lampNames)
                sensor(string("1-sim/ckpt/lamps/mcp") + p);
            for (auto p : systemLamps)
                sensor(string("1-sim/ckpt/lamps/") + p);
            for (char unit : string("LRC")) {
                CduReader r;
                r.bind(unit);
                out << ((r.ok.scalar() && r.display()) ? "SENSOR" : "MISSING") << " CDU " << unit
                    << " page and scratchpad check\n";
            }
        } else
            out << "Gross and fuel comparison only. No automatic load writes.\n";
        for (auto p : dialPaths)
            sensor(string("sim/cockpit2/autopilot/") + p);
        for (auto p : modePaths)
            sensor(string("sim/cockpit2/autopilot/") + p);
        out << "End CrewLink 777 interface report\n";
        return out.str();
    }
    unsigned matchMcp(double now) {
        check(link.host && link.profile.ff() && link.live(now) && !link.handingOver(),
              "Live FF captain connection required");
        auto &mine = link.motion;
        auto &other = link.other;
        unsigned sent = 0;
        for (int i = 0; i < 4; ++i) {
            bool mach = i == 2 && mine.deck.mach();
            unsigned plus = rotaryCommand(i, true), minus = rotaryCommand(i, false);
            if (!link.allowed(link.key(plus)) || !link.allowed(link.key(minus)) || !mine.deck.available(i) ||
                !other.deck.available(i) || !mine.deck.commonUnits(i, other.deck) ||
                !validDial(i, mine.dials[i], mach) || !validDial(i, other.dials[i], mach) ||
                std::abs(dialError(i, mine.dials[i], other.dials[i])) <= tolerance(i, mach) ||
                hooks[plus].localHeld || hooks[minus].localHeld || hooks[plus].remoteHeld ||
                hooks[minus].remoteHeld)
                continue;
            knobs[i].sendTarget(true, mine.dials[i], mach, now);
            ++sent;
        }
        return sent;
    }
    void observeMcp() {
        auto &m = link.motion;
        auto &p = link.other;
        auto &d = m.deck;
        bool live = link.live(t);
        mcpAlert.clear();
        if (live)
            monitor.update(d, p.deck, m.dials, p.dials, t);
        if (link.profile.ff())
            for (int i = 0; i < 4; i++) {
                auto &k = knobs[i];
                const bool mach = i == 2 && d.mach();
                unsigned plus = rotaryCommand(i, true), minus = rotaryCommand(i, false);
                bool paired = link.allowed(link.key(plus)) && link.allowed(link.key(minus));
                bool usable =
                    live && paired && d.available(i) && p.deck.available(i) && d.commonUnits(i, p.deck);
                k.observe(i, link.host, m.dials[i], float(angles[i].get()), angles[i].scalar(), usable, mach,
                          t);
                auto &guard = align[i];
                bool both = (m.extra.consent & p.extra.consent & ExtraSystems::Align) && link.practice() &&
                            !link.pf.fo;
                if (!both)
                    guard = {};
                bool autoOK = both && usable && AutoAlign::compatible(i, d, p.deck) &&
                              AutoAlign::bounded(i, m.dials[i], p.dials[i], mach);
                bool handsOff = !hooks[plus].remoteHeld && !hooks[minus].remoteHeld &&
                                !hooks[plus].localHeld && !hooks[minus].localHeld && !k.pending &&
                                t > k.inputUntil && t > k.quietUntil && t > k.publishedUntil &&
                                !p.deck.moves[i].stamp;
                if (link.host && both &&
                    guard.propose(i, m.dials[i], p.dials[i], mach, autoOK && handsOff, t)) {
                    k.sendTarget(true, m.dials[i], mach, t, true);
                    link.note(string("Auto align / ") + knobNames[i], t);
                }
                // A peer target must be from the same unit and still match the
                // live selector. Never chase expired intent after a pause.
                const Turn &move = p.deck.moves[i];
                bool corresponds = std::abs(dialError(i, move.target, p.dials[i])) <= tolerance(i, mach);
                bool allowedMove =
                    !move.automatic ||
                    (!link.host && autoOK && !k.pending && !hooks[plus].localHeld &&
                     !hooks[minus].localHeld && !hooks[plus].remoteHeld && !hooks[minus].remoteHeld &&
                     t > k.inputUntil && t > k.quietUntil && t > k.publishedUntil);
                k.accept(i, move, link.host, usable && corresponds && allowedMove, mach, t);
                if (k.pending && k.goal.automatic &&
                    (!autoOK || hooks[plus].localHeld || hooks[minus].localHeld || hooks[plus].remoteHeld ||
                     hooks[minus].remoteHeld))
                    k.stop();
                if (k.pending && std::abs(dialError(i, k.goal.target, p.dials[i])) > tolerance(i, mach))
                    k.stop();
                d.moves[i] = k.publish(t);
                if (!paired)
                    continue;
                if (hooks[plus].remoteHeld || hooks[minus].remoteHeld || hooks[plus].localHeld ||
                    hooks[minus].localHeld)
                    continue;
                int steps = k.drive(i, m.dials[i], usable, mach, t);
                for (int n = 0; n < std::abs(steps); n++)
                    apply(steps > 0 ? plus : minus, 0);
                if (!k.problem.empty() && mcpAlert.empty())
                    mcpAlert = k.problem;
            }
        if (!monitor.warning.empty())
            mcpAlert = monitor.warning;
        if (t < warningUntil && !warning.empty() && mcpAlert.empty())
            mcpAlert = warning;
        auto difference = m.systems.compare(p.systems);
        if (difference.empty())
            difference = m.extra.diff(p.extra);
        if (difference != systemDifference) {
            systemDifference = difference;
            systemSince = t;
        }
        if (!difference.empty() && t - systemSince > 4 && mcpAlert.empty())
            mcpAlert = "CHECK / " + difference;
    }
    void observe() {
        training.apply(link, t);
        observeMcp();
        balance();
        if (mcpAlert.empty() && !loadProblem.empty())
            mcpAlert = loadProblem;
        for (unsigned j = 0; j < values.size(); j++)
            if (link.allowed(j)) {
                auto v = float(values[j].get());
                auto &reg = link.regs[j];
                bool settling =
                    (toggle[j] && v != 0 && v != 1) || (detents[j].available() && !detents[j].observe(v, t));
                auto &move = switchMotion[j];
                auto missedBefore = move.missing;
                move.sample(t);
                if (move.missing != missedBefore) {
                    warning = "Check motion / " + link.specs[j].label;
                    warningUntil = t + 4;
                }
                if (detents[j].busy()) {
                    if (!link.live(t)) {
                        detents[j].reset();
                        move.until = 0;
                        continue;
                    }
                    bool failed = false;
                    auto cmd = detents[j].advance(v, !settling, t, failed);
                    if (cmd) {
                        replaying = true;
                        XPLMCommandOnce(cmd);
                        replaying = false;
                        if (move.until)
                            move.until = t + .75;
                    }
                    if (failed) {
                        warning = "Check selector / " + link.specs[j].label;
                        warningUntil = t + 5;
                        missed++;
                        reg.quietUntil = 0;
                        reg.initialized = false;
                        move.until = 0;
                        continue;
                    }
                    if (detents[j].busy()) {
                        reg.quietUntil = t + .12;
                        continue;
                    }
                }
                if (settling || !link.specs[j].valid(v)) {
                    if (reg.quietUntil > 0 && t > reg.quietUntil + 1) {
                        warning = "Unconfirmed / " + link.specs[j].label;
                        warningUntil = t + 5;
                        missed++;
                        reg.quietUntil = 0;
                        reg.initialized = false;
                    }
                    continue;
                }
                if (reg.quietUntil > t)
                    continue;
                if (reg.quietUntil > 0) {
                    if (std::abs(v - reg.observed) > std::max(.01f, link.specs[j].eps)) {
                        warning = "Check " + link.specs[j].label + " on both panels";
                        warningUntil = t + 5;
                        missed++;
                    }
                    reg.quietUntil = 0;
                    reg.observed = v;
                }
                link.local(j, v, t);
            }
        for (auto &h : hooks)
            if (h.cmd || link.partialButton(h.id)) {
                const bool groundHold = link.buttons[h.id].groundHold;
                const bool stopHold = groundHold && (link.flying() || !link.motion.ground ||
                                                     !link.other.ground || !link.live(t));
                if (h.remoteHeld && (stopHold || t - h.heldSince > (groundHold ? 45. : 5.) ||
                                     (h.pulseEnd > 0 && t >= h.pulseEnd)))
                    apply(h.id, 2);
                if (!h.anim.scalar())
                    continue;
                double value = h.anim.get();
                h.samplePress(t, value);
                bool down = value > (h.pushed ? .035 : .12);
                if (down && !h.pushed && !h.remoteHeld && !h.localHeld && t > h.ignore)
                    link.command(h.id, 0, t, prompt(h.id, true));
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
            XPLMSetDatavf(ref(throttle).h, m.thrust.data(), 0, link.profile.engineCount());
        ref(control + "left_brake_ratio").set(m.brakes[0]);
        ref(control + "right_brake_ratio").set(m.brakes[1]);
        ref(control + "elevator_trim").set(m.trim);
        following = true;
    }
    // Run after physics so local hardware cannot trivially erase the other
    // pilot's column before the cockpit draw. Never override local PF inputs.
    void afterFlightModel(double time) {
        matchedColumns = 0;
        if (link.live(time))
            for (auto &h : hooks)
                if (h.watchUntil)
                    h.samplePress(time, h.anim.get());
        if (!following || !link.live(time) || link.flying()) {
            rendered = {};
            renderedAt = 0;
            return;
        }
        // Re-apply only the monitoring seat's stock yoke inputs if local
        // hardware changed them during the physics step.
        for (int i = 0; i < 2; ++i) {
            auto &r = ref(control + axis[i]);
            if (r.scalar() && r.writable && std::abs(r.get() - link.other.stick[i]) > .001)
                r.set(link.other.stick[i]);
        }
        const auto &source = link.other.columns;
        if (renderedEpoch != link.pf.epoch || time - renderedAt > .18)
            rendered.mask = 0;
        const float alpha = float(1. - std::exp(-std::max(0., time - renderedAt) / .027));
        for (unsigned i = 0; i < columns.size(); i++) {
            auto bit = uint8_t(1u << i);
            if (!(source.mask & bit) || !columns[i].writable ||
                !(columns[i].type & (xplmType_Float | xplmType_Double))) {
                rendered.mask &= uint8_t(~bit);
                continue;
            }
            auto &v = rendered.value[i];
            auto x = source.value[i];
            if (!(rendered.mask & bit) || std::abs(x - v) < .005f)
                v = x;
            else
                v += alpha * (x - v);
            columns[i].set(v);
            rendered.mask |= bit;
            if (std::abs(columns[i].get() - v) < .01)
                matchedColumns |= bit;
        }
        renderedAt = time;
        renderedEpoch = link.pf.epoch;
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
            release(training.paused(link, t));
        } else if (link.flying())
            following = false;
        else
            follow();
        prev = t;
    }
};
} // namespace crew
