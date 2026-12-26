#include "sim.hpp"
#include "invite.hpp"
#ifdef _WIN32
#include <GL/gl.h>
#else
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#endif
#include <memory>

namespace {
using namespace crew;
constexpr int W = 522, H = 434;
struct Color {
    float r, g, b;
};
constexpr Color bg{.042f, .079f, .123f}, slate{.081f, .137f, .196f}, rule{.14f, .236f, .305f},
    dim{.59f, .70f, .78f}, white{.94f, .975f, 1}, mint{.257f, .905f, .76f}, gold{1, .75f, .35f},
    coral{1, .48f, .42f}, ink{.02f, .11f, .14f};
struct Box {
    int x, y, w, h, id;
};
struct App {
    Session s;
    std::array<XPLMCommandRef, 5> keys{};
    Simulator sim{s};
    XPLMWindowID win = nullptr, banner = nullptr;
    XPLMFlightLoopID visualLoop = nullptr;
    XPLMMenuID menu = nullptr;
    int item = -1;
    bool captain = true;
    std::vector<string> addresses;
    size_t choice = 0;
    std::vector<string> menuIPs;
    bool showFeed = true;
    Route preview;
    fs::path planFolder() const {
        char path[4096]{};
        XPLMGetSystemPath(path);
        auto root = fs::u8path(path);
        check(root.is_absolute(), "Missing simulator path");
        return root / "Output" / "FMS plans";
    }
    void routeMenu(uintptr_t id) {
        check(s.live(now()), "Connect both seats first");
        if (id == 10) {
            check(s.host, "Captain previews the latest .fms");
            preview = {};
            preview = Route::latest(planFolder());
            say(preview.summary() + " / confirm in menu");
        } else if (id == 11) {
            check(s.host && preview.ready(), "Preview latest SimBrief .fms first");
            preview.save(planFolder());
            s.route.offer(preview, now());
            preview = {};
            say("Sharing CO ROUTE " + s.route.plan.id);
        } else if (id == 12) {
            check(!s.host, "FO saves the received route");
            s.route.accept(planFolder());
            say("Saved / CO ROUTE " + s.route.plan.id);
        } else {
            check(s.route.plan.ready(), "No shared route");
            auto &plan = s.route.plan;
            say(plan.from + "-" + plan.to + " / " + plan.id +
                (s.route.confirmed ? " / saved" : " / pending"));
        }
    }
    void menuItems() {
        menuIPs = interfaces();
        XPLMClearAllMenuItems(menu);
        auto add = [&](string title, uintptr_t id) {
            XPLMAppendMenuItem(menu, title.c_str(), reinterpret_cast<void *>(id), 1);
        };
        for (size_t i = 0; i < menuIPs.size(); i++)
            add("Host & copy invite  /  " + menuIPs[i], 100 + i);
        add("Join from clipboard  /  FO", 1);
        add("Refresh LAN and VPN addresses", 2);
        add("Move to my seat", 3);
        add("Request, give or return control", 4);
        add("Captain take control", 5);
        add("Toggle activity strip", 6);
        add("Compare weight and fuel", 9);
        add("Preview latest SimBrief .fms  /  CAPT", 10);
        add("Share previewed route  /  CAPT", 11);
        add("Save shared route  /  FO", 12);
        add("Show CO ROUTE", 13);
        add("Check shared controls", 14);
        add("FF failure scenarios and saved states", 18);
        add("FF circuit breakers", 19);
        add("Compare systems and offline training", 16);
        add("Match MCP targets  /  CAPT", 17);
        add(s.shareCallsign ? "Stop sharing xPilot callsign" : "Share xPilot callsign with crew", 15);
        add("Write interface report to Log.txt", 8);
        add("Disconnect", 7);
        add("Open crew panel", 0);
    }
    string ip, code, info, error;
    int focus = 0, page = 0, cdu = 0, left = 0, top = 0;
    size_t firstButton = 0;
    double until = 0;
    std::vector<Box> boxes;
    void say(string text) {
        error = std::move(text);
        until = now() + 5;
        if (banner && !XPLMGetWindowIsVisible(win))
            XPLMSetWindowIsVisible(banner, 1);
    }
    void status() {
        addresses = interfaces();
        choice = 0;
        try {
            auto a = aircraft();
            info = a.model + "    XP " + std::to_string(a.xp) + (a.ff() ? "    FF " : "    ") + a.version;
        } catch (const std::exception &e) {
            info = e.what();
        }
    }
    void show() {
        if (!s.wire.open())
            status();
        XPLMSetWindowIsVisible(win, 1);
        XPLMBringWindowToFront(win);
    }
    void select(int id) {
        if (id == 0 && !focus)
            return;
        focus = id;
        XPLMTakeKeyboardFocus(id ? win : nullptr);
    }
    void disconnect(string why) {
        if (banner)
            XPLMSetWindowIsVisible(banner, 0);
        select(0);
        s.stop();
        s.motion = {};
        s.pilot = {};
        bool sharing = s.shareCallsign;
        s.shareCallsign = false;
        firstButton = 0;
        preview = {};
        sim.clear();
        if (sharing && menu)
            menuItems();
        wipe(code);
        page = 0;
        error.clear();
        info = std::move(why);
    }
    void connect() {
        select(0);
        auto plane = aircraft();
        if (captain) {
            check(choice < addresses.size(), "No LAN or VPN IPv4 found");
            code = newCode();
        }
        try {
            auto caps = sim.bind(plane);
            s.start(captain, captain ? addresses[choice] : ip, code, plane, caps, now());
            page = 0;
            until = 0;
        } catch (...) {
            sim.clear();
            throw;
        }
    }
    void update() {
        if (!s.wire.open()) {
            if (banner && now() > until && XPLMGetWindowIsVisible(banner))
                XPLMSetWindowIsVisible(banner, 0);
            return;
        }
        try {
            bool wasActive = s.active;
            sim.tick(now());
            if (!s.route.notice.empty()) {
                say(s.route.notice);
                s.route.notice.clear();
            }
            if (!wasActive && s.active) {
                wipe(code);
                page = 0;
                XPLMSetWindowIsVisible(win, 0);
                say(s.me.xp != s.peer.xp ? "Connected / mixed XP versions" : "Connected / Captain flying");
            }
            if (banner) {
                double time = now();
                bool show = s.active && (showFeed || !s.drillCue(time).empty() || !sim.mcpAlert.empty() ||
                                         !s.live(time) || s.radio.held || s.radio.remoteKeyed ||
                                         s.handingOver() || s.pf.requestedUntil > time ||
                                         (!s.history.empty() && time - s.history.front().when < 3 &&
                                          s.history.front().message.find("control") != string::npos));
                bool visible = !XPLMGetWindowIsVisible(win) && (show || time < until);
                if (visible != bool(XPLMGetWindowIsVisible(banner)))
                    XPLMSetWindowIsVisible(banner, visible);
            }
        } catch (const std::exception &e) {
            disconnect(e.what());
            say(info);
        }
    }
    void box(int x, int y, int w, int h, Color c) {
        XPLMSetGraphicsState(0, 0, 0, 0, 1, 0, 0);
        glColor4f(c.r, c.g, c.b, 1);
        glBegin(GL_QUADS);
        glVertex2i(left + x, top - y);
        glVertex2i(left + x + w, top - y);
        glVertex2i(left + x + w, top - y - h);
        glVertex2i(left + x, top - y - h);
        glEnd();
    }
    void text(int x, int y, string a, Color c = white, int width = W) {
        float rgb[3] = {c.r, c.g, c.b};
        int span = std::min(width, W - x - 6);
        if (XPLMMeasureString(xplmFont_Proportional, a.data(), int(a.size())) > span) {
            while (a.size() > 1 &&
                   XPLMMeasureString(xplmFont_Proportional, a.data(), int(a.size())) > span - 12)
                a.pop_back();
            a += "...";
        }
        XPLMDrawString(rgb, left + x, top - y, a.data(), nullptr, xplmFont_Proportional);
    }
    void button(int x, int y, int w, int id, const string &name, bool active = false, bool use = true) {
        box(x, y, w, 30, active ? mint : use ? rule : slate);
        int width = int(XPLMMeasureString(xplmFont_Proportional, name.c_str(), int(name.size())));
        text(x + std::max(5, (w - width) / 2), y + 20, name, !use ? dim : active ? ink : white, w - 8);
        if (use)
            boxes.push_back({x, y, w, 30, id});
    }
    void entry(int y, int id, string label, string value) {
        text(22, y + 21, label, dim);
        box(155, y, 344, 34, slate);
        if (focus == id) {
            box(155, y + 32, 344, 2, mint);
            value += "_";
        }
        text(168, y + 22, value, white);
        boxes.push_back({155, y, 344, 34, id});
    }
    string spaced() {
        string out;
        for (size_t i = 0; i < code.size(); i++) {
            if (i && i % 4 == 0)
                out += ' ';
            out += code[i];
        }
        return out;
    }
    void lobby() {
        bool busy = s.wire.open();
        if (!busy) {
            button(22, 68, 235, 10, "CAPTAIN   /   Host", captain);
            button(265, 68, 234, 11, "FIRST OFFICER   /   Join", !captain);
            text(22, 129, info, info.find("FF 0") != string::npos ? mint : gold);
            if (captain) {
                text(22, 172, "Listen on", dim);
                button(155, 151, 242, 12, addresses.empty() ? "No private IPv4" : addresses[choice] + "    >",
                       false, !addresses.empty());
                button(407, 151, 92, 13, "Refresh");
                text(22, 216, "Select the address your FO can reach over LAN or VPN.");
                text(22, 246, "Share the address and one-time code privately.", dim);
            } else {
                entry(149, 1, "Captain IPv4", ip);
                entry(198, 2, "Pairing code", code);
                text(22, 258, "32 characters (0-9, A-F). Tab changes fields.", dim);
            }
            button(22, 284, 477, 14, captain ? "Host a flight" : "Join flight", true);
        } else {
            text(22, 100, s.wire.listening() ? "Waiting for first officer" : "Checking link and aircraft...",
                 mint);
            text(22, 155, "CAPTAIN ADDRESS", dim);
            text(235, 155, captain ? addresses[choice] : ip);
            text(22, 198, "ONE-TIME CODE", dim);
            text(22, 222, spaced(), mint, 472);
            text(22, 247, "TCP 49777    /    Pairing expires after five minutes", dim);
            button(22, 284, 477, 15, "Cancel");
        }
        box(22, 337, 477, 1, rule);
        text(22, 365, "PREFLIGHT", gold);
        text(22, 391, "Park at the same stand. Match aircraft, build, load and systems.");
        text(22, 414, "Pair offline before connecting xPilot. Use separate licenses.", dim);
    }
    void bar(int x, int y, int w, float v, bool center) {
        box(x, y, w, 6, rule);
        int p = int((w - 4) * std::clamp(center ? .5f + .5f * v : v, 0.f, 1.f));
        if (center)
            box(x + w / 2, y - 2, 1, 10, dim);
        box(x + (center ? p : 0), y, center ? 4 : p + 2, 6, mint);
    }
    void flight() {
        auto t = now();
        auto &m = s.other;
        text(22, 131,
             s.handingOver() ? "WAITING FOR FO"
             : s.pf.fo       ? "FIRST OFFICER FLYING"
                             : "CAPTAIN FLYING",
             mint);
        string label;
        if (captain)
            label = s.pf.fo                   ? "Take control"
                    : s.pf.requestedUntil > t ? "Give FO control"
                                              : "Await FO request";
        else
            label = s.pf.fo ? "Return to CAPT" : s.pf.requestedUntil > t ? "Requested" : "Request control";
        bool enable = (captain && s.pf.fo) || (s.live(t) && (captain ? (s.pf.fo || s.pf.requestedUntil > t)
                                                                     : s.pf.fo || s.pf.requestedUntil <= t));
        button(270, 111, 229, 20, label, enable, enable);
        text(22, 170, captain ? "FO INPUTS" : "CAPT INPUTS", dim);
        text(182, 170, s.pttStatus(), s.radio.keyed ? mint : s.radio.held ? gold : dim);
        const char *labels[] = {"PITCH", "ROLL", "YAW", "THR L", "THR R"};
        for (int j = 0; j < 3 + s.profile.engineCount(); j++) {
            int x = 22 + 97 * j;
            text(x, 194, j == 3 && s.profile.engineCount() == 1 ? "THR" : labels[j], dim);
            bar(x, 204, 87, j < 3 ? m.stick[j] : m.thrust[j - 3], j < 3);
        }
        text(22, 242, "CREW ACTIVITY", dim);
        for (int i = 0; i < 4 && i < int(s.history.size()); i++) {
            const auto &e = s.history[i];
            text(22, 268 + 22 * i, e.message, i == 0 ? mint : white, 370);
            text(423, 268 + 22 * i, std::to_string(int(std::max(0., t - e.when))) + " s", dim);
        }
        if (!s.clock.fresh(t))
            text(22, 367, "Link degraded / local flight only", coral);
        else if (s.other.paused || s.motion.paused)
            text(22, 367, "Paused / controls suspended", gold);
        else if (!sim.mcpAlert.empty())
            text(22, 367, sim.mcpAlert, gold);
        else if (std::abs(s.other.mass - s.motion.mass) > 500)
            text(22, 367, "Check fuel and payload / mass differs by >500 kg", gold);
        else if (!sim.warning.empty())
            text(22, 367, sim.warning, gold);
        else
            text(22, 367, "Match physical controls before accepting a handoff.", dim);
    }
    void weight() {
        auto &c = s.host ? s.motion : s.other;
        auto &f = s.host ? s.other : s.motion;
        text(22, 120, "WEIGHT / KG", dim);
        text(225, 120, "CAPTAIN", mint);
        text(363, 120, "FIRST OFFICER", mint);
        int y = 145;
        auto row = [&](const char *name, double x, double z, float tolerance, int precision = 0) {
            text(22, y, name, dim, 195);
            Color color = std::isfinite(x) && std::isfinite(z) && std::abs(x - z) > tolerance ? gold : white;
            auto value = [&](int col, double v) {
                char formatted[32];
                snprintf(formatted, sizeof formatted, "%.*f", precision, v);
                text(col, y, std::isfinite(v) ? formatted : "--", color, 130);
            };
            value(225, x);
            value(363, z);
            y += 22;
        };
        auto kg = [](const Motion &m, float value) { return m.load.valid ? value : float(NAN); };
        if (!s.profile.ff()) {
            auto fuel = [](const Motion &m) { return m.systems.fuel >= 0 ? m.systems.fuel : float(NAN); };
            bool small = s.profile.model == "C172" || s.profile.model == "BE58";
            row("Gross", c.mass, f.mass, small ? 2 : 30);
            row("Zero fuel", c.mass - fuel(c), f.mass - fuel(f), small ? 2 : 25);
            row("Fuel total", fuel(c), fuel(f), small ? 1 : 8);
            text(22, 270, "Comparison only / match fuel and payload locally.", gold);
            text(22, 297, "No automatic tank, payload or CG changes on this aircraft.", dim);
            return;
        }
        row("Gross", c.mass, f.mass, 30);
        row("Zero fuel", kg(c, c.mass - c.systems.fuel), kg(f, f.mass - f.systems.fuel), 25);
        row("Empty", kg(c, c.load.empty), kg(f, f.load.empty), 25);
        row("Payload", kg(c, c.load.payload), kg(f, f.load.payload), 1);
        row("Fuel total", kg(c, c.systems.fuel), kg(f, f.systems.fuel), 8);
        for (int i = 0; i < 3; i++)
            row(i == 0   ? "Left tank"
                : i == 1 ? "Center tank"
                         : "Right tank",
                kg(c, c.load.tanks[i]), kg(f, f.load.tanks[i]), 2);
        row("ZFW CG shift / m", kg(c, c.load.cg), kg(f, f.load.cg), .005f, 3);
        row("CG / % MAC", kg(c, c.load.mac < 0 ? NAN : c.load.mac), kg(f, f.load.mac < 0 ? NAN : f.load.mac),
            .3f, 2);
        string status = !s.live(now())               ? "Paused or link stale"
                        : !sim.loadProblem.empty()   ? sim.loadProblem
                        : !sim.loadCandidate.empty() ? sim.loadCandidate
                                                     : "Captain load sheet / gross and CG checked locally";
        text(22, 370, status, sim.loadCandidate.empty() ? dim : gold, 475);
    }
    void coverage() {
        auto n = s.specs.size();
        size_t states = 0, actions = 0, animated = 0, witnessed = 0, unconfirmed = 0;
        for (size_t i = 0; i < n; ++i)
            if (s.allowed(unsigned(i)))
                ++states;
        for (const auto &h : sim.hooks) {
            if (!s.allowed(s.key(h.id)))
                continue;
            ++actions;
            if (h.anim.scalar())
                ++animated;
            witnessed += h.observed;
            unconfirmed += h.unconfirmed;
        }
        text(22, 127, "PAIRED CONTROLS   /   " + s.me.model, mint);
        auto row = [&](int y, string label, size_t x, size_t total) {
            text(22, y, label, dim, 265);
            text(310, y, std::to_string(x) + "  /  " + std::to_string(total));
        };
        row(160, "Values shared / candidates", states, n);
        row(185, "Commands shared / candidates", actions, s.buttons.size());
        row(210, "Buttons with animation feedback", animated, actions);
        row(235, "Press motion seen / checks finished", witnessed, witnessed + unconfirmed);
        text(22, 260, "Value readback warnings", dim);
        text(310, 260, std::to_string(sim.missed), sim.missed ? gold : white);
        size_t moved = 0, unseen = 0;
        for (const auto &f : sim.switchMotion) {
            moved += f.seen;
            unseen += f.missing;
        }
        row(288, "Switch targets seen / checked", moved, moved + unseen);
        text(22, 324, "Watch both cockpits. No automatic repeat on a missed press.", dim);
        text(22, 357, "Use the plugin menu for the full local Log.txt report.", dim);
    }
    void aircraftPad() {
        std::vector<unsigned> paired;
        for (unsigned i = 0; i < s.buttons.size(); ++i)
            if (s.allowed(s.key(i)))
                paired.push_back(i);
        if (firstButton >= paired.size())
            firstButton = 0;
        size_t end = std::min(paired.size(), firstButton + 20);
        button(22, 109, 90, 50, "Previous", false, firstButton > 0);
        button(409, 109, 90, 51, "Next", false, end < paired.size());
        text(138, 130,
             paired.empty() ? "No shared commands"
                            : std::to_string(firstButton + 1) + " - " + std::to_string(end) + "   /   " +
                                  std::to_string(paired.size()) + " commands",
             mint, 260);
        bool ready = s.live(now());
        for (size_t k = firstButton; k < end; ++k) {
            int cell = int(k - firstButton);
            auto i = paired[k];
            button(22 + cell % 4 * 121, 151 + cell / 4 * 40, 114, 1000 + int(i), s.buttons[i].label, false,
                   ready);
        }
        text(22, 369, "Use either 3D cockpit directly. This pad is optional.", dim);
    }
    void compareFF(FFCheck::Kind kind) {
        check(s.profile.ff() && s.live(now()) && s.practice(), "Connect FF777 with xPilot offline");
        char file[512]{}, path[4096]{};
        XPLMGetNthAircraftModel(0, file, path);
        try {
            auto root = std::filesystem::u8path(path).parent_path();
            check(!root.empty(), "Aircraft path missing");
            if (kind == FFCheck::Snapshot)
                s.snapshot.share(FFCheck::snapshot(root, s.me), now());
            else
                s.scenario.share(FFCheck::scenarios(root), now());
        } catch (const std::filesystem::filesystem_error &) {
            throw std::runtime_error("Check local FF scenario and situation files");
        }
    }
    void breakerPage() {
        const auto &local = s.motion.extra;
        const auto &peer = s.other.extra;
        const auto &fo = s.host ? peer : local;
        const auto &cap = s.host ? local : peer;
        auto d = cap.breakers.compare(fo.breakers);
        text(22, 125, "FF CIRCUIT BREAKERS", mint);
        text(22, 151,
             std::to_string(d.common) + " readable on both sides     /     " +
                 std::to_string(fo.pairedPulls(cap)) + " FO pull candidates");
        text(22, 180,
             d.different ? std::to_string(d.different) +
                               (d.different == 1 ? " mismatch / " : " mismatches / ") + breakerNames[d.first]
             : d.common ? "Observed positions match"
                        : "No common FF positions",
             d.different ? gold : dim);
        box(22, 203, 477, 1, rule);
        text(22, 228, "OFFLINE     /     CAPT to FO", mint);
        text(22, 250, "Both opt in while parked. Only new single pulls can follow.", dim);
        text(22, 273, "Can disable equipment. Reset manually in each aircraft.", gold);
        bool on = (sim.training.consent & ExtraSystems::Pulls) != 0;
        bool shared = (peer.consent & ExtraSystems::Pulls) != 0;
        button(
            22, 292, 240, 57, string("FF breaker pulls / ") + (on ? (shared ? "ON" : "WAITING") : "OFF"), on,
            on || (s.live(now()) && s.practice() && local.parked && peer.parked && fo.pairedPulls(cap) > 0));
        text(22, 353,
             sim.training.cb.result.empty() ? "Check each breaker and its system in FF."
                                            : sim.training.cb.result,
             dim, 475);
    }
    void ffFaults() {
        auto t = now();
        bool enabled = s.live(t) && s.practice();
        text(22, 125, "FF FAILURE SCENARIOS   /   OFFLINE", mint);
        text(22, 148, "Save the same native FF scenario on both EFBs.", dim);
        button(22, 159, 224, 54, "Compare saved files", false, enabled);
        button(259, 159, 240, 55, "5 s ACTIVATE cue / CAPT", false,
               s.host && s.scenarioMatches(t) && s.activateAt + 8 < t);
        auto cue = s.drillCue(t);
        text(22, 211, !cue.empty() ? cue : s.scenario.result(FFCheck::Scenario, t),
             s.scenarioMatches(t) ? mint : gold, 475);
        text(22, 233, "Both press ACTIVATE in FF. The cue cannot trigger a failure.", dim, 475);
        box(22, 249, 477, 1, rule);
        text(22, 272, "FF SAVED STATES   /   MANUAL CHECK", mint);
        text(22, 294, "In FF Situations, save a fresh CLCHECK on each aircraft.", dim);
        button(22, 306, 224, 56, "Compare CLCHECK", false, enabled);
        text(260, 326, "Reads saved failure flags only", dim, 237);
        text(22, 361, enabled ? s.snapshot.result(FFCheck::Snapshot, t) : "Offline connection required",
             s.snapshot.fresh(t) && s.snapshot.local.id == s.snapshot.peer.id &&
                     s.snapshot.local.states == s.snapshot.peer.states
                 ? mint
                 : gold,
             475);
    }
    void systems() {
        auto &mine = s.motion.extra;
        auto &other = s.other.extra;
        auto paired = mine.consent & other.consent;
        text(22, 127, "SYSTEMS", mint);
        text(236, 127, "COMMON", dim);
        text(330, 127, "DIFFERENCES", dim);
        auto row = [&](int y, string name, auto d, auto &names) {
            text(22, y, name, white, 210);
            text(238, y, std::to_string(d.common), d.common ? white : dim);
            text(332, y,
                 !d.common     ? "--"
                 : d.different ? std::to_string(d.different) + " / " + names[d.first]
                               : "0",
                 d.different ? gold
                 : d.common  ? mint
                             : dim,
                 165);
        };
        row(155, "Ground and doors", mine.ramp.compare(other.ramp), groundLabels);
        row(180, "FF fault lights", mine.cautions.compare(other.cautions), cautionNames);
        row(205, "XP failure switches", mine.failures.compare(other.failures), failureKeys);
        unsigned seen = 0, diffs = 0;
        string mode;
        for (unsigned i = 0; i < std::size(modeNames); ++i) {
            auto a = s.motion.deck.modes[i], b = s.other.deck.modes[i];
            if (a == unknown || b == unknown)
                continue;
            ++seen;
            if (a != b && !diffs++)
                mode = modeNames[i];
        }
        text(22, 230, "Autopilot states");
        text(238, 230, std::to_string(seen));
        text(332, 230,
             !seen   ? "--"
             : diffs ? std::to_string(diffs) + " / " + mode
                     : "0",
             diffs  ? gold
             : seen ? mint
                    : dim,
             165);
        box(22, 247, 477, 1, rule);
        text(22, 269, "OFFLINE TRAINING     /     CAPT to FO", mint);
        text(22, 290, "Both opt in while parked. New failures can affect flight.", dim);
        bool ready = s.live(now()) && s.practice() && mine.parked && other.parked;
        auto toggle = [&](int x, int id, uint8_t flag, string label) {
            bool on = (sim.training.consent & flag) != 0;
            string state = on ? (paired & flag ? "ON" : "WAITING") : "OFF";
            button(x, 302, 230, id, label + "  /  " + state, on, ready || on);
        };
        toggle(22, 52, ExtraSystems::Ground, "GPU + chocks");
        toggle(269, 53, ExtraSystems::Faults, "XP failures");
        text(22, 359,
             !s.practice() ? "Unavailable while xPilot is connected"
             : !ready      ? "Park both aircraft and set both parking brakes"
                           : "Only common, readable indications are compared.",
             dim);
    }
    void pad() {
        if (page == 8)
            return breakerPage();
        if (page == 7)
            return ffFaults();
        if (page == 6)
            return systems();
        if (page == 5 || (!s.profile.ff() && page == 2))
            return coverage();
        if (!s.profile.ff())
            return aircraftPad();
        bool ready = s.live(now());
        if (page == 1) {
            for (int i = 0; i < 24; i++) {
                int x = 22 + i % 4 * 121, y = 116 + i / 4 * 42;
                auto name = s.buttons[i].label.substr(4);
                button(x, y, 114, 1000 + i, name, false, ready && s.allowed(s.key(i)));
            }
        } else {
            for (int i = 0; i < 3; i++)
                button(22 + 161 * i, 110, 154, 30 + i, string("CDU ") + ("LRB"[i]), i == cdu);
            int n = 0;
            for (unsigned i = 0; i < s.buttons.size(); i++) {
                auto &label = s.buttons[i].label;
                if (label.find(string("CDU ") + ("LRB"[cdu]) + " ") != 0)
                    continue;
                int x = 22 + (n % 10) * 48, y = 145 + 33 * (n / 10);
                button(x, y, 45, 1000 + int(i), label.substr(6), false, ready && s.allowed(s.key(i)));
                n++;
            }
        }
    }
    void radios() {
        auto &c = captain ? s.pilot : s.otherPilot;
        auto &f = captain ? s.otherPilot : s.pilot;
        text(22, 132, "VATSIM   /   xPilot", mint);
        text(22, 164, "CAPTAIN", dim);
        text(208, 164, c.display());
        text(22, 188, "FIRST OFFICER", dim);
        text(208, 188, f.display());
        text(22, 216, networkWarning(c, f), gold);
        for (unsigned i = 0; i < 5; i++) {
            text(22 + 241 * (i % 2), 252 + 24 * (i / 2),
                 s.allowed(i) ? valueLabel(s.specs[i], float(sim.values[i].get()))
                              : s.specs[i].label + " unavailable");
        }
        text(22, 333, s.pttStatus(), s.radio.keyed ? mint : gold, 300);
        const int tx = int(sim.ref("sim/cockpit/switches/audio_panel_out").get());
        text(346, 333, tx == 6 ? "TX   COM 1" : tx == 7 ? "TX   COM 2" : "Check TX in xPilot", dim);
        int count = int(std::count(s.common.begin(), s.common.end(), char(1)));
        text(22, 364,
             std::to_string(count) + " shared inputs    /    " + std::to_string(sim.missed) +
                 " readback warnings",
             dim);
    }
    // A compact pilot-input display stays usable when the FF mesh is
    // hidden or the aircraft exports read-only animation channels.
    void yoke(float roll, float pitch) {
        auto angle = roll * 1.42;
        auto segment = [&](double x, double y, double dx, double dy, Color color) {
            const double h = 1.45 / std::hypot(dx, dy);
            glColor4f(color.r, color.g, color.b, 1);
            glBegin(GL_QUADS);
            auto point = [&](double u, double v) {
                glVertex2i(left + 359 + int(std::lround(u * std::cos(angle) - v * std::sin(angle))),
                           top - 17 - int(std::lround(u * std::sin(angle) + v * std::cos(angle))));
            };
            point(x - dy * h, y + dx * h);
            point(x + dx - dy * h, y + dy + dx * h);
            point(x + dx + dy * h, y + dy - dx * h);
            point(x + dy * h, y - dx * h);
            glEnd();
        };
        box(336, 6, 1, 22, rule);
        segment(-10, 2, 20, 0, white);
        for (int sign : {-1, 1}) {
            segment(sign * 10, 4, 0, -10, mint);
            segment(sign * 10, -5, -sign * 3, 0, mint);
            segment(sign * 10, 3, -sign * 6, 3, white);
        }
        box(373, 6, 2, 22, rule);
        box(371, 16 + int(std::round(10 * pitch)), 6, 3, gold);
    }
    void drawBanner() {
        int bottom, right;
        XPLMGetWindowGeometry(banner, &left, &top, &right, &bottom);
        auto time = now();
        if (!s.active || (time < until && s.live(time) && !s.radio.held && !s.radio.remoteKeyed &&
                          !s.handingOver() && s.pf.requestedUntil <= time)) {
            box(0, 0, 385, 34, bg);
            box(0, 0, 4, 34, mint);
            text(12, 22, error, white, 360);
            return;
        }
        bool waiting = captain && !s.pf.fo && s.pf.requestedUntil > time;
        string activity = "Click for crew panel";
        if (!s.history.empty() && time - s.history.front().when < 6)
            activity = s.history.front().message;
        if (!sim.mcpAlert.empty())
            activity = sim.mcpAlert;
        if (!s.drillCue(time).empty())
            activity = s.drillCue(time);
        if (s.radio.held || s.radio.remoteKeyed)
            activity = s.pttStatus();
        if (waiting)
            activity = "FO requests control / confirm to give";
        if (!s.live(time))
            activity = "Sync suspended / check link or pause";
        box(0, 0, 385, 34, bg);
        box(0, 0, 4, 34, s.live(time) ? mint : gold);
        text(13, 22, s.handingOver() ? "PENDING" : s.pf.fo ? "PF   FO" : "PF   CAPT", mint, 85);
        bool monitoring = s.live(time) && !s.flying();
        text(105, 22, activity, waiting || !s.live(time) || !sim.mcpAlert.empty() ? gold : white,
             monitoring ? 226 : 270);
        if (monitoring)
            yoke(s.other.stick[1], s.other.stick[0]);
    }
    void draw() {
        int b, r;
        XPLMGetWindowGeometry(win, &left, &top, &r, &b);
        boxes.clear();
        box(0, 0, W, H, bg);
        box(0, 0, W, 49, slate);
        box(0, 0, 5, 49, mint);
        text(22, 30, "CREWLINK   /   777", white);
        if (s.active) {
            char str[96];
            snprintf(str, sizeof str, "%s    %s    %d ms RTT    %d ms jitter", captain ? "CAPT" : "FO",
                     s.me.model.c_str(), int(s.clock.rtt * 1000), int(s.clock.jitter * 1000));
            text(195, 30, str, s.live(now()) ? mint : gold);
            const char *tabs[] = {"Flight", s.profile.ff() ? "MCP" : "Controls",
                                  s.profile.ff() ? "CDU" : "Coverage", "VATSIM", "Weight"};
            for (int j = 0; j < 5; j++)
                button(22 + 97 * j, 63, 89, 40 + j, tabs[j], page == j);
            if (page == 0)
                flight();
            else if (page == 4)
                weight();
            else if (page == 3)
                radios();
            else
                pad();
            if (s.profile.ff())
                button(22, 388, 148, 22, "Seat view");
            else
                button(22, 388, 148, 42, "Coverage");
            button(185, 388, 148, 23, "Hide panel");
            button(349, 388, 150, 15, "Disconnect");
        } else {
            text(348, 30, "0.5    /    TEST BUILD", dim);
            lobby();
        }
        if (now() < until) {
            box(0, 0, W, 49, slate);
            text(22, 30, error, gold);
        }
    }
    void click(int id) {
        if (s.wire.open() && id < 15)
            return;
        if (!s.active && id > 15)
            return;
        if (id == 1 || id == 2) {
            select(id);
            return;
        }
        select(0);
        if (id == 10 || id == 11) {
            captain = id == 10;
            status();
        } else if (id == 12 && !addresses.empty())
            choice = (choice + 1) % addresses.size();
        else if (id == 13)
            status();
        else if (id == 14)
            connect();
        else if (id == 15)
            disconnect("Disconnected / local control");
        else if (id == 20)
            s.control(now());
        else if (id == 22) {
            check(s.profile.ff(), "Use the aircraft's own 3D view controls");
            Ref head("sim/graphics/view/pilots_head_x");
            check(head.writable && !Ref("sim/graphics/view/view_is_external").get(),
                  "Select a 3D cockpit view first");
            head.set(captain ? -.54 : .57);
        } else if (id == 23)
            XPLMSetWindowIsVisible(win, 0);
        else if (id >= 30 && id <= 32)
            cdu = id - 30;
        else if (id >= 40 && id <= 44)
            page = id - 40;
        else if (id == 50 && firstButton >= 20)
            firstButton -= 20;
        else if (id == 51 && firstButton + 20 < s.buttons.size())
            firstButton += 20;
        else if (id == 54 || id == 56)
            compareFF(id == 54 ? FFCheck::Scenario : FFCheck::Snapshot);
        else if (id == 55)
            s.countdown(now());
        else if (id == 57)
            sim.training.toggle(s, ExtraSystems::Pulls, now());
        else if (id == 52 || id == 53)
            sim.training.toggle(s, id == 52 ? ExtraSystems::Ground : ExtraSystems::Faults, now());
        else if (id >= 1000 && s.live(now())) {
            unsigned i = id - 1000;
            if (s.allowed(s.key(i))) {
                auto prompt = sim.prompt(i);
                sim.apply(i, 0);
                s.command(i, 0, now(), prompt);
            }
        }
    }
};
std::unique_ptr<App> a;
int handleCrewKey(XPLMCommandRef cmd, XPLMCommandPhase phase, void *) {
    if (!a || phase == xplm_CommandContinue)
        return 1;
    try {
        bool down = phase == xplm_CommandBegin;
        if (cmd == a->keys[4]) {
            if (down) {
                a->disconnect("Disconnected / local control");
                a->say(a->info);
            }
        } else if (cmd == a->keys[3]) {
            if (down)
                a->s.control(now());
        } else if (cmd == a->keys[2]) {
            if (down)
                a->s.takeControl(now());
        } else
            a->sim.mic(cmd == a->keys[1], down, now());
    } catch (const std::exception &e) {
        a->say(e.what());
    }
    return 1;
}
void draw(XPLMWindowID, void *) {
    try {
        a->draw();
    } catch (...) {
        a->disconnect("Display error");
    }
}
int mouse(XPLMWindowID, int x, int y, XPLMMouseStatus state, void *) {
    if (state != xplm_MouseDown)
        return 1;
    try {
        x -= a->left;
        y = a->top - y;
        for (auto b : a->boxes)
            if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
                a->click(b.id);
                return 1;
            }
        a->select(0);
    } catch (const std::exception &e) {
        a->say(e.what());
    }
    return 1;
}
void key(XPLMWindowID, char ch, XPLMKeyFlags flags, char vk, void *, int lost) {
    if (lost) {
        a->focus = 0;
        return;
    }
    if (!a->focus || a->s.wire.open() || !(flags & xplm_DownFlag))
        return;
    try {
        auto &v = a->focus == 1 ? a->ip : a->code;
        if (vk == XPLM_VK_BACK) {
            if (!v.empty())
                v.pop_back();
        } else if (vk == XPLM_VK_DELETE)
            v.clear();
        else if (vk == XPLM_VK_TAB)
            a->focus = 3 - a->focus;
        else if (vk == XPLM_VK_ESCAPE)
            a->select(0);
        else if (vk == XPLM_VK_RETURN)
            a->click(14);
        else {
            if (ch >= 'a' && ch <= 'f')
                ch = char(ch - 'a' + 'A');
            bool digit = ch >= '0' && ch <= '9';
            if (a->focus == 1 && v.size() < 15 && (digit || ch == '.'))
                v += ch;
            if (a->focus == 2 && v.size() < 32 && (digit || (ch >= 'A' && ch <= 'F')))
                v += ch;
        }
    } catch (const std::exception &e) {
        a->say(e.what());
    }
}
float loop(float, float, int, void *) {
    if (a)
        a->update();
    return -1;
}
void menu(void *, void *arg) {
    try {
        auto id = reinterpret_cast<uintptr_t>(arg);
        if (!id) {
            a->show();
            return;
        }
        if (id == 2) {
            a->menuItems();
            return;
        }
        if (id >= 10 && id <= 13) {
            try {
                a->routeMenu(id);
            } catch (const fs::filesystem_error &) {
                a->say("Check local Output/FMS plans access");
            }
            return;
        }
        if (id == 14) {
            check(a->s.active, "Connect first");
            a->page = a->s.profile.ff() ? 5 : 2;
            a->show();
            return;
        }
        if (id == 18 || id == 19) {
            check(a->s.active && a->s.profile.ff(), "Connect both FF777 seats first");
            a->page = id == 18 ? 7 : 8;
            a->show();
            return;
        }
        if (id == 16) {
            check(a->s.active, "Connect first");
            a->page = 6;
            a->show();
            return;
        }
        if (id == 17) {
            unsigned n = a->sim.matchMcp(now());
            a->say(n ? "MCP targets sent / verify both sides" : "No shared, open MCP targets to match");
            return;
        }
        if (id == 15) {
            a->s.shareCallsign = !a->s.shareCallsign;
            a->menuItems();
            a->say(a->s.shareCallsign ? "xPilot callsign shared with crew" : "xPilot callsign hidden");
            return;
        }
        if (id == 9) {
            check(a->s.active, "Connect first");
            a->page = 4;
            a->show();
            return;
        }
        if (id == 8) {
            std::istringstream report(a->sim.report());
            string line;
            while (std::getline(report, line))
                XPLMDebugString((line + "\n").c_str());
            a->say("Interface report written to Log.txt");
            return;
        }
        if (id == 7) {
            a->disconnect("Disconnected / local control");
            a->say(a->info);
            return;
        }
        if (id == 6) {
            a->showFeed = !a->showFeed;
            a->say(a->showFeed ? "Activity strip enabled" : "Activity strip hidden");
            return;
        }
        if (id == 3 || id == 4 || id == 5) {
            check(a->s.active, "Connect first");
            if (id == 3)
                a->click(22);
            if (id == 4)
                a->s.control(now());
            if (id == 5)
                a->s.takeControl(now());
            return;
        }
        check(!a->s.wire.open(), "Disconnect before starting another session");
        if (id == 1) {
            auto invite = parseInvite(pasteInvitation());
            a->captain = false;
            a->ip = invite.first;
            a->code = std::move(invite.second);
            a->connect();
            wipe(a->code);
            XPLMSetWindowIsVisible(a->win, 0);
            a->say("Joining Captain...");
        } else if (id >= 100 && id - 100 < a->menuIPs.size()) {
            a->addresses = a->menuIPs;
            a->choice = id - 100;
            a->captain = true;
            a->connect();
            if (!copyInvitation(invitation(a->addresses[a->choice], a->code))) {
                a->disconnect("Cannot copy invite");
                a->say(a->info);
                return;
            }
            wipe(a->code);
            XPLMSetWindowIsVisible(a->win, 0);
            a->say("Invite copied / send privately to FO");
        }
    } catch (const std::exception &e) {
        a->say(e.what());
    }
}
} // namespace
PLUGIN_API int XPluginStart(char *name, char *sig, char *desc) {
    strcpy(name, "CrewLink 777");
    strcpy(sig, "org.crewlink777.cockpit");
    strcpy(desc, "Two-seat shared cockpit for FF777 v2 and selected aircraft / test build");
    XPLMEnableFeature("XPLM_USE_NATIVE_PATHS", 1);
    if (!crew::startNetwork())
        return 0;
    try {
        a = std::make_unique<App>();
        XPLMCreateWindow_t w{};
        w.structSize = sizeof w;
        int l, b, r, t;
        XPLMGetScreenBoundsGlobal(&l, &t, &r, &b);
        w.left = l + 55;
        w.top = t - 90;
        w.right = w.left + W;
        w.bottom = w.top - H;
        w.layer = xplm_WindowLayerFloatingWindows;
        w.decorateAsFloatingWindow = xplm_WindowDecorationRoundRectangle;
        w.drawWindowFunc = draw;
        w.handleMouseClickFunc = mouse;
        w.handleKeyFunc = key;
        w.handleRightClickFunc = [](XPLMWindowID, int, int, XPLMMouseStatus, void *) { return 0; };
        w.handleCursorFunc = [](XPLMWindowID, int, int, void *) -> XPLMCursorStatus {
            return xplm_CursorDefault;
        };
        w.handleMouseWheelFunc = [](XPLMWindowID, int, int, int, int, void *) { return 0; };
        a->win = XPLMCreateWindowEx(&w);
        crew::check(a->win != nullptr, "Window creation failed");
        XPLMSetWindowTitle(a->win, "CrewLink 777");
        XPLMSetWindowResizingLimits(a->win, W, H, W, H);
        w.left = l + 24;
        w.top = b + 72;
        w.right = w.left + 385;
        w.bottom = w.top - 34;
        w.decorateAsFloatingWindow = xplm_WindowDecorationNone;
        w.layer = xplm_WindowLayerFlightOverlay;
        w.drawWindowFunc = [](XPLMWindowID, void *) {
            try {
                a->drawBanner();
            } catch (...) {
                a->disconnect("Banner error");
            }
        };
        w.handleMouseClickFunc = [](XPLMWindowID, int, int, XPLMMouseStatus state, void *) {
            if (state == xplm_MouseDown) {
                XPLMSetWindowIsVisible(a->win, 1);
                XPLMBringWindowToFront(a->win);
            }
            return 1;
        };
        a->banner = XPLMCreateWindowEx(&w);
        a->item = XPLMAppendMenuItem(XPLMFindPluginsMenu(), "CrewLink 777", nullptr, 1);
        a->menu = XPLMCreateMenu("CrewLink 777", XPLMFindPluginsMenu(), a->item, menu, nullptr);
        a->menuItems();
        a->keys = {
            XPLMCreateCommand("crewlink777/radio_ptt", "CrewLink 777: Radio PTT (hold)"),
            XPLMCreateCommand("crewlink777/captain_priority_ptt",
                              "CrewLink 777: Captain priority PTT (hold)"),
            XPLMCreateCommand("crewlink777/captain_takeover", "CrewLink 777: Captain take control"),
            XPLMCreateCommand("crewlink777/handoff", "CrewLink 777: Request, give or return control"),
            XPLMCreateCommand("crewlink777/disconnect", "CrewLink 777: Disconnect and resume local control")};
        for (auto cmd : a->keys)
            if (cmd)
                XPLMRegisterCommandHandler(cmd, handleCrewKey, 1, nullptr);
        XPLMCreateFlightLoop_t vis{};
        vis.structSize = sizeof vis;
        vis.phase = xplm_FlightLoop_Phase_AfterFlightModel;
        vis.callbackFunc = [](float, float, int, void *) -> float {
            if (a)
                a->sim.afterFlightModel(now());
            return -1;
        };
        a->visualLoop = XPLMCreateFlightLoop(&vis);
        if (a->visualLoop)
            XPLMScheduleFlightLoop(a->visualLoop, -1, 1);
        XPLMRegisterFlightLoopCallback(loop, -1, nullptr);
        return 1;
    } catch (...) {
        a.reset();
        crew::stopNetwork();
        return 0;
    }
}
PLUGIN_API int XPluginEnable() {
    return 1;
}
PLUGIN_API void XPluginDisable() {
    if (a) {
        a->disconnect("Plugin disabled");
        XPLMSetWindowIsVisible(a->win, 0);
    }
}
PLUGIN_API void XPluginStop() {
    if (!a)
        return;
    for (auto cmd : a->keys)
        if (cmd)
            XPLMUnregisterCommandHandler(cmd, handleCrewKey, 1, nullptr);
    XPLMUnregisterFlightLoopCallback(loop, nullptr);
    if (a->visualLoop)
        XPLMDestroyFlightLoop(a->visualLoop);
    XPluginDisable();
    XPLMDestroyMenu(a->menu);
    XPLMRemoveMenuItem(XPLMFindPluginsMenu(), a->item);
    if (a->banner)
        XPLMDestroyWindow(a->banner);
    XPLMDestroyWindow(a->win);
    a.reset();
    crew::stopNetwork();
}
PLUGIN_API void XPluginReceiveMessage(XPLMPluginID from, int msg, void *param) {
    if (a && from == XPLM_PLUGIN_XPLANE &&
        (((msg == XPLM_MSG_PLANE_LOADED || msg == XPLM_MSG_PLANE_UNLOADED) && !param) ||
         msg == XPLM_MSG_PLANE_CRASHED)) {
        a->disconnect("Aircraft changed / pair again");
    }
}
