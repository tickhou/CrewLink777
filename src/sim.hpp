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
#include <XPLMNavigation.h>
#include "ff_binding.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string_view>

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
    // Never downgrade an unready or mismatched 777 to a generic aircraft.
    if (model != "B772" && model != "B77W") {
        const int xp = version / 1000;
        if (auto named = tryIdentifyOther(acf, model, author, xp))
            return *named;
        Ref engines("sim/aircraft/engine/acf_num_engines");
        check(engines.type & xplmType_Int, "Wait for aircraft engine information");
        return identifyGeneric(acf, model, xp, XPLMGetDatai(engines.h));
    }
    check(author.find("FlightFactor") != string::npos, "Select FlightFactor 777 v2");
    auto folder = acf.parent_path();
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
    if (ff && ffLatch(spec.label) && direct.scalar()) {
        if (direct.writable)
            return {direct};
        auto latch = FFDetents::discoverLatch(spec);
        return latch.available() ? SwitchBinding{direct, nullptr, latch} : SwitchBinding{};
    }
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
    if (ffLatch(spec.label) && ffSelector(spec.label)) {
        // A fuel pushbutton can briefly travel through 1 on its way to
        // 1.5. Only use animation as toggle feedback with stable detents.
        Ref anim("1-sim/ckpt/" + spec.label + "/anim");
        auto latch = FFDetents::discoverLatch(spec);
        if (anim.scalar() && latch.available())
            return {anim, nullptr, latch};
    }
    return {};
}
struct CduReader {
    Ref ok, rows, width, symbols, sizes, colors, effects;
    bool center = false;
    void bind(char unit) {
        center = unit == 'C';
        string prefix = string("1-sim/cdu") + unit + "/";
        ok = Ref(prefix + "ok");
        rows = Ref(prefix + "display/numOfLines");
        width = Ref(prefix + "display/numOfSymbolsInLine");
        symbols = Ref(prefix + "display/symbols");
        sizes = Ref(prefix + "display/symbolsSize");
        colors = Ref(prefix + "display/symbolsColor");
        effects = Ref(prefix + "display/symbolsEffects");
    }
    bool display() const { return rows.scalar() && width.scalar() && (symbols.type & xplmType_Data); }
    CduCheck read(FmcMonitor *monitor = nullptr, unsigned unit = 0, double t = 0,
                  FmcMirror *mirror = nullptr, bool source = true,
                  uint32_t *stamp = nullptr, bool *scratchEmpty = nullptr) const {
        // A power, geometry or short-read failure must immediately revoke a prior page.
        auto unavailable = [&](CduCheck c) {
            if (mirror && source) mirror->capture(unit, t, nullptr);
            if (mirror && !source) mirror->compare(unit, t, nullptr);
            return c;
        };
        CduCheck out;
        if (!ok.scalar())
            return unavailable(out);
        auto power = ok.get();
        if (power != 1 && power != 0)
            return unavailable(out);
        out.power = uint8_t(power);
        if (!power || !display())
            return unavailable(out);
        double h = rows.get(), w = width.get();
        if (!(h >= 2 && h <= 32 && w >= 4 && w <= 64 && std::floor(h) == h && std::floor(w) == w))
            return unavailable(out);
        char screen[32 * 64]{};
        int n = int(h * w);
        if (XPLMGetDatab(symbols.h, screen, 0, n) != n)
            return unavailable(out);
        CduCheck::Sizes font;
        bool haveSizes = h == 14 && w == 24 && (sizes.type & xplmType_IntArray) &&
                         XPLMGetDatavi(sizes.h, font.data(), 0, n) == n;
        CduCheck::Sizes ink;
        bool haveInk = h == 14 && w == 24 && (colors.type & xplmType_IntArray) &&
                       ((mirror && source) || std::string_view(screen, 24).find("LEGS") != string::npos) &&
                       XPLMGetDatavi(colors.h, ink.data(), 0, n) == n;
        if (mirror && !source) {
            mirror->compare(unit, t, h == 14 && w == 24 ? screen : nullptr);
        } else if (mirror) {
            CduCheck::Sizes fx;
            const bool exact = h == 14 && w == 24;
            bool haveFx = exact && (effects.type & xplmType_IntArray) &&
                          XPLMGetDatavi(effects.h, fx.data(), 0, n) == n;
            if (exact && stamp && scratchEmpty) {
                *stamp = CduCheck::checksum(screen, n);
                *scratchEmpty = std::all_of(screen + 312, screen + 336,
                    [](char c) { return c == ' ' || c == 0 || c == '[' || c == ']'; });
            }
            mirror->capture(unit, t, exact ? screen : nullptr, haveInk ? ink.data() : nullptr,
                            haveSizes ? font.data() : nullptr, haveFx ? fx.data() : nullptr);
        }
        out.readPrompts(screen, int(h), int(w), center, haveSizes ? &font : nullptr, haveInk ? &ink : nullptr);
        out.title = CduCheck::checksum(screen, int(w));
        out.scratch = CduCheck::checksum(screen + n - int(w), int(w));
        if (monitor) monitor->observe(unit, t, screen, int(h), int(w), out.fixes, out.fields);
        return out;
    }
};
} // namespace crew
#include "pushback.hpp"
#include "jetway.hpp"
#include "door_sync.hpp"
#include "training.hpp"
namespace crew {
struct Simulator {
    Training training;
    Pushback bp;
    Jetways jetways;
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
    std::map<string, Ref, std::less<>> refs;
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
    FmcMonitor fmcMonitor;
    std::array<CduCheck, 3> lastCdu{};
    std::array<CduCheck, 3> priorCdu{};
    double lastCduAt = 0, priorCduAt = 0;
    uint32_t prompt(unsigned id, bool animation = false) const {
        if (!link.profile.ff())
            return 0;
        const auto &label = link.buttons.at(id).label;
        int exec = cduExecUnit(label);
        if (exec >= 0) {
            if (!animation)
                return cdu[exec].read().execPrompt();
            // The animation edge may occur after FF has changed the display.
            // Never substitute the new page for a missing/stale prior sample.
            return priorCduAt > 0 && t > priorCduAt && t - priorCduAt <= .25
                       ? priorCdu[exec].execPrompt()
                       : 0;
        }
        int slot = cduSlot(label);
        if (slot < 0)
            return 0;
        auto unit = slot / 12, index = slot % 12;
        if (animation && priorCdu[unit].uplink[index])
            return priorCdu[unit].uplink[index];
        return cdu[unit].read().uplink[index];
    }
    SystemReadingSource<Ref> readingSource;
    SystemReadingMonitor readingMonitor;
    string systemDifference;
    double systemSince = 0;
    std::array<Rotary, 4> knobs{};
    static constexpr const char *ffDials[]{"hdg", "alt", "spd", "vs"};
    std::array<Ref, 4> angles{}, dialRefs{}, nativeDials{};
    std::array<Ref, 11> lamps{};
    std::array<Ref, std::size(modePaths)> modes{};
    std::array<Ref, std::size(windowNames)> windows{};
    Ref ffMach;
    AFDSSource<Ref> afdsSource;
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
        bool latch = false;
        FFLatchPress stroke;
        uint8_t rotaryUnit = unknown;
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
    std::function<double()> inputTime = now;
    std::array<double, 3> filtered{};
    static string terminalLabel(unsigned unit, unsigned key) {
        if (unit >= 3 || key >= SharedFmc::keyCount) return {};
        const string prefix = string("CDU ") + "LRB"[unit] + " ";
        static constexpr const char *nav[]{"legs","prog","rte","vnav","init","dep","fix","hold","prev","next"};
        static constexpr const char *special[]{"dot","slash","pm","sp","del","clr"};
        static_assert(SharedFmc::keyCount == 64);
        if (key < 12) return prefix + (key < 6 ? "LK" : "RK") + char('1'+key%6);
        if (key < 22) return prefix + nav[key-12];
        if (key < 48) return prefix + char('A'+key-22);
        if (key < 58) return prefix + char('0'+key-48);
        return prefix + special[key-58];
    }
    // A fresh grant alone is insufficient for a nonempty scratchpad that the
    // FO cannot see. Only continue input entered through this terminal.
    static bool terminalEntry(const char *scratch, unsigned key, uint32_t previous, uint32_t &next) {
        next = 0;
        if (key >= 12 && key < 22) return true; // navigation only
        string entry(scratch,24);
        for (auto &c:entry) if (!c) c=' ';
        if (entry.front()=='[' && entry.back()==']') entry = entry.substr(1,22);
        while (!entry.empty() && entry.back()==' ') entry.pop_back();
        if (!entry.empty() && (!previous || CduCheck::checksum(entry.data(),int(entry.size()))!=previous))
            return false;
        if (key<12) return true;
        if (key<48) entry += char('A'+key-22);
        else if (key<58) entry += char('0'+key-48);
        else if (key==58 || key==59) entry += key==58 ? '.' : '/';
        else if (key==60) {
            if (!entry.empty() && (entry.front()=='-' || entry.front()=='+'))
                entry.front() = entry.front()=='-' ? '+' : '-';
            else entry.insert(entry.begin(),'-');
        } else if (key==61) entry+=' ';
        else if (key==62 && entry.empty()) entry="DELETE";
        else if (key==63 && !entry.empty()) entry.pop_back();
        else return false;
        if (entry.size()>24) return false;
        while (!entry.empty() && entry.back()==' ') entry.pop_back();
        if (!entry.empty()) next=CduCheck::checksum(entry.data(),int(entry.size()));
        return true;
    }
    // The FO terminal can operate only a local, registered CDU command on
    // the Captain. Service pages and EXEC are never destinations.
    bool applyTerminal(unsigned unit, unsigned key, uint32_t stamp) {
        if (!link.host || !link.sharedFlight(t) || !link.pairedKeys || unit >= cdu.size() ||
            link.shared.selected() != int(unit) || link.mirror.selected() != int(unit) ||
            !stamp || link.sharedStamp != stamp || replaying) return false;
        const auto *shown = link.mirror.view(t);
        const auto &device = cdu[unit];
        if (!shown || !device.ok.scalar() || device.ok.get() != 1 || !device.display() ||
            device.rows.get() != 14 || device.width.get() != 24) return false;
        const auto label = terminalLabel(unit,key);
        if (label.empty()) return false;
        unsigned index = unsigned(hooks.size());
        for (const auto &h : hooks) {
            const auto &name = link.buttons[h.id].label;
            if (!Session::onCdu(name,int(unit))) continue;
            if (h.remoteHeld || h.localHeld || h.pushed || (h.anim.scalar() && h.anim.get() > .035))
                return false;
            if (name == label && h.cmd) index = h.id;
        }
        if (index >= hooks.size()) return false;
        char current[336]{};
        if (XPLMGetDatab(device.symbols.h,current,0,336) != 336 ||
            CduCheck::checksum(current,336) != stamp) return false;
        // A hidden choice, a service or datalink prompt, and an activation
        // are never accepted as a line key on behalf of the other seat.
        if (key < 12) {
            if (prompt(index)) return false;
            const unsigned offset = (2 + (key%6)*2)*24 + (key/6)*12;
            bool visible = false;
            for (unsigned i=offset-24;i<offset+12;i += 24) {
                for (unsigned j=i;j<i+12;++j) {
                    const char c = current[j] ? current[j] : ' ';
                    if (c != shown->symbols[j] || c < ' ' || c > '~') return false;
                    if (c != ' ') visible = true;
                }
            }
            if (!visible) return false;
            auto line = CduCheck::clean(current+offset-24,12) + CduCheck::clean(current+offset,12);
            for (const char *name : {"REQUEST","LOAD","SEND","ACTIVATE","EXEC","ERASE","DELETE",
                                     "CONFIRM","PURGE","COMM","SERVICE","ACARS","DLINK","PRINT"})
                if (line.find(name) != string::npos) return false;
        }
        uint32_t nextEntry=0;
        if (!terminalEntry(current+312,key,link.remoteEntry,nextEntry)) return false;
        link.remoteEntry=nextEntry;
        apply(index,0); // replaying + animation suppression. Never queue the key back to the FO.
        link.sharedStamp = 0;
        return true;
    }
    explicit Simulator(Session &s) : link(s) {
        link.shared.apply = [this](unsigned unit, unsigned key, uint32_t stamp) {
            return applyTerminal(unit,key,stamp);
        };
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
            int exec = cduExecUnit(link.buttons.at(i).label);
            if (exec >= 0) {
                if (here && here == remote)
                    return true;
                warning = string("CDU ") + "LRC"[exec] +
                          (here && remote ? " / EXEC blocked, check pages" : " / verify EXEC locally");
            } else {
                if (here == remote && here != 5)
                    return true;
                // Do not queue a load or turn a late LOAD into a second REQUEST.
                warning = (here | remote) & 0x80000000u ? "CDU C / service key blocked"
                                                        : "CHECK CDU / REQUEST or LOAD locally";
            }
            warningUntil = t + 6;
            missed++;
            return false;
        };
        link.press = [this](unsigned i, unsigned phase) {
            if (phase != 2 && link.profile.ff() && cduExecUnit(link.buttons.at(i).label) >= 0)
                fmcMonitor.resetPages();
            auto &h = hooks.at(i);
            if (link.profile.ff() && isRotary(i)) {
                int dial = int((i - rotaryStart) / 2);
                if (phase != 2) {
                    if (!link.rotaryReady(dial, t))
                        return;
                    h.rotaryUnit = link.motion.deck.turnMode(dial);
                }
                knobs[dial].remote(t);
            }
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
    Ref &ref(std::string_view name) {
        auto it = refs.find(name);
        if (it != refs.end())
            return it->second;
        string key(name);
        return refs.emplace(key, Ref(key)).first->second;
    }
    static int capture(XPLMCommandRef, XPLMCommandPhase phase, void *ptr) {
        auto &h = *static_cast<Hook *>(ptr);
        auto &self = *h.parent;
        if (self.replaying)
            return 1;
        try {
            auto time = self.inputTime();
            if (phase == xplm_CommandBegin && !h.localHeld) {
                if (self.link.profile.ff() && isRotary(h.id))
                    self.knobs[(h.id - rotaryStart) / 2].localKey(time);
                h.ignore = time + .22;
                h.localHeld = true;
                if (Session::onCdu(self.link.buttons[h.id].label,self.link.shared.selected()))
                    self.link.remoteEntry = 0;
                self.link.command(h.id, 1, time, self.prompt(h.id));
                if (self.link.profile.ff() && cduExecUnit(self.link.buttons.at(h.id).label) >= 0)
                    self.fmcMonitor.resetPages();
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
        if (!paused) {
            training.stop();
            bp.cancel();
            jetways.stop();
        } else {
            jetways.readySince = 0;
            jetways.previous = BridgeState::Missing;
            training.unpaint(true);
        }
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
        readingMonitor = {};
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
        flight = {};
        refs.clear();
        values.clear();
        toggle.clear();
        detents.clear();
        switchMotion.clear();
        cdu = {};
        fmcMonitor = {};
        angles = {};
        nativeDials = {};
        columns = {};
        lamps = {};
        windows = {};
        ffMach = {};
        afdsSource = {};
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
            if (ff && (ffSelector(spec.label) || ffLatch(spec.label) ||
                       std::find(std::begin(ffTemperatures), std::end(ffTemperatures), spec.label) !=
                           std::end(ffTemperatures)))
                movement.anim = Ref("1-sim/ckpt/" + spec.label + "/anim");
            switchMotion.push_back(movement);
            values.push_back(entry.ref);
            toggle.push_back(entry.toggle);
            caps += char(entry.available());
        }
        priorCdu = {};
        lastCdu = {};
        priorCduAt = lastCduAt = 0;
        if (ff) {
            ffMach = Ref("1-sim/output/mcp/isMach");
            afdsSource.bind();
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
            h.latch = ff && ffLatchAnimation(spec.button);
            h.pushed = h.anim.get() > .10;
            if (h.cmd)
                XPLMRegisterCommandHandler(h.cmd, capture, 1, &h);
            caps += char(h.cmd ? 1 : ff && h.anim.scalar() ? 2 : 0);
        }
        bindFlight();
        training.bind(link.profile);
        readingSource.bind(ff);
        bp.bind();
        jetways.bind(link.profile);
        loadLimits();
        return caps;
    }
    Pilot readPilot() {
        if (t >= nextPilot) {
            nextPilot = t + 1;
            for (auto p : {"xpilot/ptt", "xpilot/audio/com1_rx", "xpilot/audio/com2_rx"})
                refs[p] = Ref(p);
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
    void readVoice() {
        using V = VoiceCheck::State;
        if (!link.voiceLive(t)) {
            link.voice.reset();
            return;
        }
        V v;
        auto flag = [&](unsigned bit, const char *path) {
            const auto &r = ref(path);
            if (r.scalar()) v.observe(bit, r.get());
        };
        flag(V::Key, "xpilot/ptt");
        flag(V::Rx1, "xpilot/audio/com1_rx");
        flag(V::Rx2, "xpilot/audio/com2_rx");
        flag(V::Listen1, "sim/cockpit2/radios/actuators/audio_selection_com1");
        flag(V::Listen2, "sim/cockpit2/radios/actuators/audio_selection_com2");
        flag(V::Power1, "sim/cockpit2/radios/actuators/com1_power");
        flag(V::Power2, "sim/cockpit2/radios/actuators/com2_power");
        auto tx = ref("sim/cockpit/switches/audio_panel_out").get();
        if (tx == 6 || tx == 7) {
            v.tx = uint8_t(tx - 5);
            auto freq = ref(v.tx == 1 ? "sim/cockpit2/radios/actuators/com1_frequency_hz_833"
                                      : "sim/cockpit2/radios/actuators/com2_frequency_hz_833").get();
            if (freq >= 118000 && freq <= 136995 && std::floor(freq) == freq) v.freq = uint32_t(freq);
        }
        link.voice.observe(v, link.radio.keyed, true, t);
    }
    const string pos = "sim/flightmodel/position/";
    const string control = "sim/cockpit2/controls/";
    const string throttle = "sim/cockpit2/engine/actuators/throttle_ratio";
    std::array<string, 3> xyz{"local_x", "local_y", "local_z"}, vxyz{"local_vx", "local_vy", "local_vz"},
        pqr{"P", "Q", "R"}, axis{"yoke_pitch_ratio", "yoke_roll_ratio", "yoke_heading_ratio"};
    // XP flight handles are stable for this aircraft binding. Keep xPilot
    // separate because that plugin can appear or disappear during a session.
    struct FlightRefs {
        Ref replay, speed, overridePath, paused, ground, lat, lon, elevation, mass;
        Ref q, power, trim, leftBrake, rightBrake, parking, fuel, engines;
        std::array<Ref, 3> local, velocity, rates, stick;
    } flight;
    void bindFlight() {
        for (int i = 0; i < 3; ++i) {
            flight.local[i] = Ref(pos + xyz[i]);
            flight.velocity[i] = Ref(pos + vxyz[i]);
            flight.rates[i] = Ref(pos + pqr[i]);
            flight.stick[i] = Ref(control + axis[i]);
            check(flight.local[i].writable && flight.velocity[i].writable && flight.rates[i].writable,
                  "Motion datarefs unavailable");
        }
        flight.q = Ref(pos + "q");
        check(flight.q.writable, "Motion datarefs unavailable");
        flight.replay = Ref("sim/time/is_in_replay");
        flight.speed = Ref("sim/time/sim_speed");
        flight.overridePath = Ref("sim/operation/override/override_planepath");
        flight.paused = Ref("sim/time/paused");
        flight.ground = Ref("sim/flightmodel/failures/onground_any");
        flight.lat = Ref(pos + "latitude");
        flight.lon = Ref(pos + "longitude");
        flight.elevation = Ref(pos + "elevation");
        flight.mass = Ref("sim/flightmodel/weight/m_total");
        flight.fuel = Ref("sim/flightmodel/weight/m_fuel_total");
        flight.engines = Ref("sim/flightmodel/engine/ENGN_N1_");
        flight.power = Ref(throttle);
        flight.trim = Ref(control + "elevator_trim");
        flight.leftBrake = Ref(control + "left_brake_ratio");
        flight.rightBrake = Ref(control + "right_brake_ratio");
        flight.parking = Ref(control + "parking_brake_ratio");
    }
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
    enum LoadField : unsigned { Payload = 1, BalanceCG = 2, TankFuel = 4 };
    unsigned verifying = 0, refused = 0;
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
        verifying = refused = 0;
        if (!link.profile.ff())
            return;
        // Conservative plugin limits in kg, independent of the peer. Never
        // change aircraft definition, empty mass, tank geometry or limits.
        Slots ratios{};
        if (slots("sim/aircraft/overflow/acf_tank_rat", ratios) && std::abs(sumKg(ratios) - 1) < .002f) {
            bool large = ref("sim/aircraft/view/acf_ICAO").text() == "B77W";
            limits.gross = large ? 354000 : 298000;
            auto published = ref("sim/aircraft/weight/acf_m_max").get();
            if (std::isfinite(published) && published > 0 && published < limits.gross)
                limits.gross = float(published);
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
        x.layout = limits.layoutId();
        x.stationMode = sumKg(limits.stations) > 1;
        if (x.stationMode && !slots(stationPath, x.stations))
            return;
        auto &percent = ref(percentPath);
        auto value = percent.get();
        if (percent.scalar() && value >= 0 && value <= 100)
            x.mac = float(value);
        x.parked = m.ground && std::hypot(m.vel[0], m.vel[2]) < .4 &&
                   flight.parking.get() > .95;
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
        if (!x.layout || x.layout != y.layout || x.stationMode != y.stationMode)
            return "CHECK FF LOAD LAYOUT";
        const bool station = x.stationMode;
        // Use the same tolerance for decisions and readback. Otherwise a
        // provider rounding or reverting an assignment can loop forever.
        auto gaps = [&](const Load &local, const Load &target, float scale = 1.f) {
            unsigned mask = 0;
            if (std::abs(local.payload - target.payload) > scale ||
                (station && maximumGap(local.stations, target.stations) > scale))
                mask |= Payload;
            if (std::abs(local.cg - target.cg) > .005f * scale)
                mask |= BalanceCG;
            if (maximumGap(local.tanks, target.tanks) > 2 * scale)
                mask |= TankFuel;
            return mask;
        };
        const unsigned diff = gaps(x, y);
        if (verifying) {
            unsigned failed = verifying & gaps(x, expected);
            rejected = failed ? ((failed & refused) ? rejected + 1 : 1) : 0;
            refused = failed;
            verifying = 0;
        }
        // A changed distribution can be retried on the ground. Tiny fuel
        // burns and CG jitter are not new requests. Never re-arm in flight.
        if (!(diff & refused) || (x.parked && y.parked && (gaps(y, expected, 4) & refused))) {
            refused = 0;
            rejected = 0;
        }
        if (!diff) {
            if (std::abs(a.mass - b.mass) > 30)
                return "CHECK GROSS WEIGHT";
            if (std::abs(a.systems.fuel - b.systems.fuel) > 8)
                return "CHECK TOTAL FUEL";
            if (x.mac >= 0 && y.mac >= 0 && std::abs(x.mac - y.mac) > .3)
                return "CHECK CG % MAC";
            return {};
        }
        const bool payload = diff & Payload, cg = diff & BalanceCG, fuel = diff & TankFuel;
        string mismatch = payload ? "CHECK PAYLOAD" : cg ? "CHECK ZFW CG" : "CHECK TANK FUEL";
        if (link.host)
            return mismatch;
        if (rejected >= 2)
            return "FF LOAD WRITE REJECTED";
        if (!limits.accepts(y, b.mass, station))
            return "CHECK LOAD LIMITS";
        if (a.extra.tugBusy() || b.extra.tugBusy())
            return "LOAD HELD / TUG";
        bool parked = x.parked && y.parked && a.ground && b.ground &&
                      std::hypot(a.vel[0], a.vel[2]) < .4 && std::hypot(b.vel[0], b.vel[2]) < .4 &&
                      flight.parking.get() > .95;
        bool drift = !a.ground && !b.ground && !payload && !cg && maximumGap(x.tanks, y.tanks) <= 20 &&
                     std::abs(a.systems.fuel - b.systems.fuel) <= 30;
        if (!parked && !drift)
            return mismatch;
        auto &tankRef = ref(tankPath);
        auto &payloadRef = ref(station ? stationPath : payloadPath);
        auto &cgRef = ref(cgPath);
        // Let the station update settle first. Only correct a residual ZFW
        // offset once the station distribution actually agrees. Never write
        // the calculated gross CG (% MAC) or aircraft geometry.
        const bool setCG = cg && !(station && payload);
        if (fuel && !tankRef.writable)
            return "TANK FUEL READ ONLY";
        if ((payload && !payloadRef.writable) || (setCG && !cgRef.writable))
            return "PAYLOAD / CG READ ONLY";
        if (payload) {
            if (station)
                XPLMSetDatavf(payloadRef.h, y.stations.data(), 0, int(y.stations.size()));
            else
                payloadRef.set(y.payload);
            verifying |= Payload;
        }
        if (setCG) {
            cgRef.set(y.cg);
            verifying |= BalanceCG;
        }
        if (fuel) {
            XPLMSetDatavf(tankRef.h, y.tanks.data(), 0, int(y.tanks.size()));
            verifying |= TankFuel;
        }
        expected = y;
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
    void checkFlight() const {
        check(!flight.replay.get(), "Replay. Link stopped");
        check(flight.speed.get() <= 1, "Set simulation rate to 1x");
        int path = 0;
        auto &over = flight.overridePath;
        if (over.type & xplmType_IntArray)
            XPLMGetDatavi(over.h, &path, 0, 1);
        check(!path, "Another plugin controls flight path");
    }
    Motion sample() {
        checkFlight();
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
        m.paused = flight.paused.get() != 0;
        m.ground = flight.ground.get() != 0;
        m.lat = flight.lat.get();
        m.lon = flight.lon.get();
        m.alt = flight.elevation.get();
        m.mass = float(flight.mass.get());
        flight.q.array(m.q);
        auto &power = flight.power;
        const int count = link.profile.engineCount();
        check(count >= 1 && size_t(count) <= m.thrust.size() && (power.type & xplmType_FloatArray) &&
                  XPLMGetDatavf(power.h, m.thrust.data(), 0, count) == count,
              "Missing throttle array");
        for (auto &x : m.thrust)
            x = std::clamp(x, -1.f, 1.5f);
        auto unit = [](const Ref &r, float min = -1.f) {
            return std::clamp(float(r.get()), min, 1.f);
        };
        for (int i = 0; i < 3; i++) {
            m.vel[i] = float(flight.velocity[i].get());
            m.rates[i] = float(flight.rates[i].get());
            m.stick[i] = unit(flight.stick[i]);
        }
        m.brakes = {unit(flight.leftBrake, 0), unit(flight.rightBrake, 0)};
        auto readStatus = [](const Ref &r, bool lamp) -> uint8_t {
            if (!r.scalar())
                return unknown;
            auto v = r.get();
            if (!std::isfinite(v) || v < 0 || v > 254)
                return unknown;
            return lamp ? uint8_t(v > .01) : v == std::floor(v) ? uint8_t(v) : unknown;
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
        auto bit = [](const Ref &r) -> uint8_t {
            double value = r.scalar() ? r.get() : NAN;
            return value == 0 || value == 1 ? uint8_t(value) : unknown;
        };
        if (link.profile.ff())
            m.deck.modes[9] = bit(ffMach.scalar() ? ffMach : modes[9]);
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
        for (unsigned i = 0; i < windows.size(); i++)
            m.deck.windows[i] = bit(windows[i]);
        // FF can set these independently. Only use the common XP flag for
        // a missing channel, never override an explicit FF indication.
        if (link.profile.ff()) {
            for (int i : {3, 4})
                if (!windows[i].scalar())
                    m.deck.windows[i] = bit(afdsSource.refs[AFDS::TrkFpa]);
            afdsSource.sample(m.deck, m.dials[3]);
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
        priorCduAt = lastCduAt;
        lastCduAt = t;
        link.sharedStamp = 0;
        link.sharedEmpty = false;
        for (unsigned i = 0; i < cdu.size(); i++) {
            bool share = link.mirrorCapable() && link.live(t) && link.mirror.wants(i, t);
            lastCdu[i] = cdu[i].read(link.profile.ff() ? &fmcMonitor : nullptr, i, t,
                                      share ? &link.mirror : nullptr, link.host,
                                      &link.sharedStamp, &link.sharedEmpty);
        }
        m.systems.cdu = lastCdu;
        auto &fuel = flight.fuel;
        auto kg = fuel.get();
        if (fuel.scalar() && kg >= 0 && kg <= 300000)
            m.systems.fuel = float(kg);
        auto &engines = flight.engines;
        std::array<float, 2> n1{};
        // System indications retain two slots even if generic throttle control has four.
        const int observed = std::min(count, int(n1.size()));
        if ((engines.type & xplmType_FloatArray) && XPLMGetDatavf(engines.h, n1.data(), 0, observed) == observed) {
            for (int i = 0; i < observed; i++)
                if (n1[i] >= 0 && n1[i] <= 200)
                    m.systems.n1[i] = n1[i];
        }
        if (link.profile.ff())
            readLoad(m);
        training.read(m, t, link.host, (link.other.extra.consent & ExtraSystems::Faults) != 0);
        if (link.profile.ff())
            readingSource.sample(m.extra.readings, t);
        if (link.profile.ff())
            m.extra.fmc = fmcMonitor.sample(t, XPLMCountFMSEntries, XPLMGetDestinationFMSEntry,
                                             XPLMGetFMSEntryInfo);
        m.extra.bp = bp.read();
        m.extra.bridge = jetways.read();
        m.trim = unit(flight.trim);
        return m;
    }
    string report() {
        auto plane = aircraft();
        if (!link.wire.open() && !link.active)
            link.selectProfile(plane);
        else
            link.me.compatible(plane);
        std::ostringstream out;
        out << "CrewLink 777 0.17.0-alpha.1 / " << plane.model << " XP" << plane.xp << " build "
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
            details(local.damage, other.damage, damageNames);
            details(local.overhead, other.overhead, overheadNames);
            out << "BP " << Pushback::status(local.bp) << " / " << Pushback::status(other.bp)
                << " / compatible " << local.bp.compatible(other.bp)
                << "\nJetways " << local.bridge.label() << " / " << other.bridge.label()
                << "\nService animation differences " << local.positions.different(other.positions)
                << " / displaying " << training.displayed << "\n";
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
            out << (b.detents.toggled()     ? "TOGGLE + READBACK"
                    : b.detents.stepped()     ? "STEP + ANIMATION"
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
            sensor("1-sim/output/mcp/isMach");
            for (auto p : afdsPaths)
                sensor(string("sim/cockpit2/autopilot/") + p);
            sensor("sim/cockpit2/autopilot/fpa");
            for (auto p : lampNames)
                sensor(string("1-sim/ckpt/lamps/mcp") + p);
            for (auto p : damageNames)
                sensor(string("1-sim/anim/") + p);
            for (auto p : overheadNames)
                sensor(string("1-sim/ckpt/lamps/") + p);
            for (auto p : {"bp/started", "bp/connected", "bp/slave_mode", "bp/plan_complete",
                           "bp/op_complete", "opensam/api/jw/state", "opensam/jetway/status"})
                sensor(p);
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
        if (link.profile.ff())
            for (auto p : afdsPaths) sensor(string("sim/cockpit2/autopilot/") + p);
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
            bool fpa = i == 3 && mine.deck.fpa();
            unsigned plus = rotaryCommand(i, true), minus = rotaryCommand(i, false);
            if (!link.allowed(link.key(plus)) || !link.allowed(link.key(minus)) || !mine.deck.available(i) ||
                !other.deck.available(i) || !mine.deck.commonUnits(i, other.deck) || !link.rotaryReady(i, now) ||
                !mine.deck.targetValid(i, mine.dials[i]) || !other.deck.targetValid(i, other.dials[i]) ||
                (fpa && !mine.deck.compatibleFpa(other.deck, mine.dials[i], other.dials[i])) ||
                std::abs(dialError(i, mine.dials[i], other.dials[i])) <= mine.deck.targetTolerance(i) ||
                hooks[plus].localHeld || hooks[minus].localHeld || hooks[plus].remoteHeld ||
                hooks[minus].remoteHeld)
                continue;
            knobs[i].sendTarget(true, mine.dials[i], mach, now, false, fpa);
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
            monitor.update(d, p.deck, m.dials, p.dials, t, link.profile.ff());
        else
            monitor = {};
        if (link.profile.ff())
            for (int i = 0; i < 4; i++) {
                auto &k = knobs[i];
                const bool mach = i == 2 && d.mach();
                const bool fpa = i == 3 && d.fpa();
                unsigned plus = rotaryCommand(i, true), minus = rotaryCommand(i, false);
                bool paired = link.allowed(link.key(plus)) && link.allowed(link.key(minus));
                bool permitted = live && link.rotaryReady(i, t);
                for (auto id : {plus, minus})
                    if (hooks[id].remoteHeld && (!permitted || hooks[id].rotaryUnit != d.turnMode(i)))
                        apply(id, 2);
                bool usable = permitted && paired && d.available(i) && p.deck.available(i) &&
                              d.commonUnits(i, p.deck) && d.targetValid(i, m.dials[i]) &&
                              p.deck.targetValid(i, p.dials[i]) &&
                              (!fpa || d.compatibleFpa(p.deck, m.dials[i], p.dials[i]));
                k.observe(i, link.host, m.dials[i], float(angles[i].get()), angles[i].scalar(), usable, mach,
                          t, fpa);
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
                bool corresponds = std::abs(dialError(i, move.target, p.dials[i])) <= d.targetTolerance(i);
                bool allowedMove =
                    !move.automatic ||
                    (!link.host && autoOK && !k.pending && !hooks[plus].localHeld &&
                     !hooks[minus].localHeld && !hooks[plus].remoteHeld && !hooks[minus].remoteHeld &&
                     t > k.inputUntil && t > k.quietUntil && t > k.publishedUntil);
                k.accept(i, move, link.host, usable && corresponds && allowedMove, mach, t, fpa);
                if (k.pending && k.goal.automatic &&
                    (!autoOK || hooks[plus].localHeld || hooks[minus].localHeld || hooks[plus].remoteHeld ||
                     hooks[minus].remoteHeld))
                    k.stop();
                if (k.pending && std::abs(dialError(i, k.goal.target, p.dials[i])) > d.targetTolerance(i))
                    k.stop();
                d.moves[i] = k.publish(t);
                if (!paired)
                    continue;
                if (hooks[plus].remoteHeld || hooks[minus].remoteHeld || hooks[plus].localHeld ||
                    hooks[minus].localHeld)
                    continue;
                int steps = k.drive(i, m.dials[i], usable, mach, t, fpa);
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
        bp.update(link, training.consent, t);
        if (!training.paused(link, t))
            jetways.update(link, t);
        observeMcp();
        readingMonitor.update(link.motion.extra.readings, link.other.extra.readings, t,
                              link.profile.ff() && link.live(t));
        if (mcpAlert.empty() && readingMonitor.different)
            mcpAlert = "XP / " + readingMonitor.warning;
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
                        // A quick return can initially match the stale animation,
                        // so start watching when the reverse step actually fires.
                        if (!move.until)
                            move.expect(reg.observed, t);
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
                if (reg.awaitingFeedback(v, t, link.specs[j]))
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
                const bool stopEfb = link.buttons[h.id].efbNav && !link.efbReady(t, link.buttons[h.id].efbAction);
                if (h.remoteHeld && (stopEfb || stopHold || t - h.heldSince > (groundHold ? 45. : 5.) ||
                                     (h.pulseEnd > 0 && t >= h.pulseEnd)))
                    apply(h.id, 2);
                if (!h.anim.scalar())
                    continue;
                double value = h.anim.get();
                h.samplePress(t, value);
                if (h.latch) {
                    if (h.stroke.observe(value, t) && !h.remoteHeld && !h.localHeld && t > h.ignore)
                        link.command(h.id, 0, t);
                    continue;
                }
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
            flight.local[i].set(filtered[i]);
            flight.velocity[i].set(m.vel[i]);
            flight.rates[i].set(m.rates[i]);
            flight.stick[i].set(m.stick[i]);
        }
        XPLMSetDatavf(flight.q.h, m.q.data(), 0, 4);
        if (flight.power.writable)
            XPLMSetDatavf(flight.power.h, m.thrust.data(), 0, link.profile.engineCount());
        flight.leftBrake.set(m.brakes[0]);
        flight.rightBrake.set(m.brakes[1]);
        flight.trim.set(m.trim);
        following = true;
    }
    // Run after physics so local hardware cannot trivially erase the other
    // pilot's column before the cockpit draw. Never override local PF inputs.
    void afterFlightModel(double time) {
        training.animate(link, time);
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
            auto &r = flight.stick[i];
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
        readVoice();
        training.unpaint();
        // Keep safety checks and the transport running while waiting. The
        // first valid hello must sample before any frame in the same poll.
        if (link.helloSeen)
            link.motion = sample();
        else
            checkFlight();
        link.tick(t, [this]() { observe(); }, [this]() { link.motion = sample(); });
        if (!link.helloSeen) {
            prev = t;
            return;
        }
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
