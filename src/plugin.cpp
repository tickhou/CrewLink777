#include "sim.hpp"
#include "invite.hpp"
#ifdef _WIN32
#include <GL/gl.h>
#else
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#endif
#include <memory>
#include "panel_font.hpp"

namespace {
using namespace crew;
constexpr int W = 734, H = 514;
struct Color {
    float r, g, b;
};
constexpr Color rgb(unsigned n) {
    return {float((n >> 16) & 255) / 255, float((n >> 8) & 255) / 255, float(n & 255) / 255};
}
constexpr Color bg = rgb(0xf6f7fa), paper = rgb(0xffffff), side = rgb(0xe8eef6), rule = rgb(0xdce1e8),
                slate = rgb(0xeff1f5), shadow = rgb(0xd7dce4), muted = rgb(0xb8c1cd), white = rgb(0x1b2331),
                dim = rgb(0x5c687b), blue = rgb(0x0668dd), softBlue = rgb(0xe0edff), green = rgb(0x26ba61),
                mint = rgb(0x087653), softGreen = rgb(0xdff3ea), orange = rgb(0xeb9d19), gold = rgb(0x995500),
                coral = rgb(0xc63531);
void menu(void *, void *);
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
            say(preview.summary() + " / confirm to share");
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
            info = a.model + "    /    XP " + std::to_string(a.xp) +
                   (a.ff() ? "    /    FlightFactor " + std::to_string(std::stoi(a.version.substr(0, 2))) +
                                 "." + std::to_string(std::stoi(a.version.substr(2, 2))) + "." +
                                 std::to_string(std::stoi(a.version.substr(4, 2)))
                           : "    /    " + a.version);
        } catch (const std::exception &e) {
            info = e.what();
        }
    }
    void show() {
        if (!s.wire.open())
            status();
        mini = false;
        if (banner)
            XPLMSetWindowIsVisible(banner, 0);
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
        manual = mini = inviteCopied = timing = showKeys = false;
        modePage = -1;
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
            if (banner && !mini && now() > until && XPLMGetWindowIsVisible(banner))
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
                bool visible = !XPLMGetWindowIsVisible(win) && (mini || show || time < until);
                if (visible != bool(XPLMGetWindowIsVisible(banner)))
                    XPLMSetWindowIsVisible(banner, visible);
            }
        } catch (const std::exception &e) {
            disconnect(e.what());
            say(info);
        }
    }
    PanelFont font;
    int ox = 0, oy = 0, dragX = 0, dragY = 0;
    bool dragging = false, mini = false, manual = false, inviteCopied = false;
    void shape(Color c, GLenum mode = GL_QUADS) {
        XPLMSetGraphicsState(0, 0, 0, 0, 1, 0, 0);
        glColor4f(c.r, c.g, c.b, 1);
        glBegin(mode);
    }
    void vertex(double x, double y) { glVertex2f(float(left + ox + x), float(top - oy - y)); }
    void box(int x, int y, int w, int h, Color c, int r = 0) {
        if (w < 1 || h < 1)
            return;
        r = std::min({r, w / 2, h / 2});
        if (!r) {
            shape(c);
            vertex(x, y);
            vertex(x + w, y);
            vertex(x + w, y + h);
            vertex(x, y + h);
            glEnd();
            return;
        }
        shape(c, GL_TRIANGLE_FAN);
        for (int k = 0; k < 4; ++k) {
            double u = k == 0 || k == 3 ? x + r : x + w - r, v = k < 2 ? y + r : y + h - r;
            for (int i = 0; i <= 7; ++i) {
                double a = 3.141592654 + (k + i / 7.) * 1.570796327;
                vertex(u + std::cos(a) * r, v + std::sin(a) * r);
            }
        }
        glEnd();
    }
    void line(int x, int y, int a, int b, Color c, double weight = 1.6) {
        double dx = a - x, dy = b - y, m = .5 * weight / std::max(1., std::hypot(dx, dy));
        shape(c);
        vertex(x + dy * m, y - dx * m);
        vertex(a + dy * m, b - dx * m);
        vertex(a - dy * m, b + dx * m);
        vertex(x - dy * m, y + dx * m);
        glEnd();
    }
    void text(int x, int y, string label, Color color = white, int width = W,
              PanelFont::Style style = PanelFont::Body, bool centered = false) {
        int room = std::min(width, W - x - ox - 5);
        if (room < 4)
            return;
        for (auto &c : label)
            if (static_cast<unsigned char>(c) < 32 || static_cast<unsigned char>(c) > 126)
                c = '?';
        if (font.width(label, style) > room) {
            int dots = font.width("...", style);
            while (!label.empty() && font.width(label, style) + dots > room)
                label.pop_back();
            label += "...";
        }
        if (centered)
            x += std::max(0, (room - font.width(label, style)) / 2);
        float rgb[] = {color.r, color.g, color.b};
        font.draw(left + ox + x, top - oy - y, label, rgb, style);
    }
    void label(int x, int y, const string &s, Color color = white, int width = 480) {
        text(x, y, s, color, width, PanelFont::Medium);
    }
    void caption(int x, int y, const string &s, Color color = dim, int width = 480) {
        text(x, y, s, color, width, PanelFont::Caption);
    }
    void hit(int x, int y, int w, int h, int id) { boxes.push_back({x + ox, y + oy, w, h, id}); }
    void card(int x, int y, int w, int h, int radius = 12) {
        box(x, y + 1, w, h, shadow, radius);
        box(x, y, w, h, rule, radius);
        box(x + 1, y + 1, w - 2, h - 2, paper, radius - 1);
    }
    void button(int x, int y, int w, int id, const string &name, bool active = false, bool use = true) {
        Color fill = active ? blue : paper, fg = active ? paper : id == 15 ? coral : white;
        if (!use) {
            fill = slate;
            fg = dim;
        }
        box(x, y + 1, w, 30, use ? shadow : slate, 8);
        box(x, y, w, 30, active && use ? blue : rule, 8);
        box(x + 1, y + 1, w - 2, 28, fill, 7);
        text(x + 4, y + 20, name, fg, w - 8, PanelFont::Medium, true);
        if (use)
            hit(x, y, w, 30, id);
    }
    void toggle(int x, int y, int w, int id, const string &name, bool on, bool shared, bool allowed) {
        bool usable = allowed || on;
        int track = x + w - 38;
        text(x, y + 19, name, usable ? white : dim, w - 110, PanelFont::Medium);
        text(track - 67, y + 18, on ? (shared ? "On" : "Waiting") : "Off", on ? (shared ? mint : gold) : dim,
             62, PanelFont::Caption, true);
        box(track, y + 4, 38, 22, on ? (shared ? green : orange) : muted, 11);
        box(track + (on ? 18 : 2), y + 6, 18, 18, paper, 9);
        if (usable)
            hit(x, y, w, 30, id);
    }
    void entry(int y, int id, string name, string value) {
        label(22, y + 21, name, dim, 109);
        box(140, y, 359, 34, focus == id ? blue : rule, 8);
        box(142, y + 2, 355, 30, paper, 6);
        if (focus == id)
            value += "|";
        text(152, y + 22, value, white, 337);
        hit(140, y, 359, 34, id);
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
    void planeMark(int x, int y, int size, Color c) {
        auto p = [&](int u, int v) { vertex(x + size * u / 32., y + size * v / 32.); };
        shape(c);
        p(14, 4);
        p(18, 4);
        p(17, 29);
        p(15, 29);
        p(3, 17);
        p(16, 9);
        p(16, 16);
        p(3, 20);
        p(29, 17);
        p(16, 9);
        p(16, 16);
        p(29, 20);
        p(10, 27);
        p(16, 23);
        p(16, 27);
        p(10, 29);
        p(22, 27);
        p(16, 23);
        p(16, 27);
        p(22, 29);
        glEnd();
        box(x + size * 14 / 32, y + size * 2 / 32, std::max(2, size / 8), std::max(2, size / 8), c, 3);
    }
    void lobby() {
        bool busy = s.wire.open();
        card(5, 93, 512, 305);
        if (!busy) {
            box(22, 112, 477, 36, slate, 10);
            int x = captain ? 25 : 262;
            box(x, 116, 234, 30, shadow, 8);
            box(x, 115, 234, 30, paper, 8);
            text(25, 135, "Captain", captain ? white : dim, 234, PanelFont::Medium, true);
            text(262, 135, "First Officer", !captain ? white : dim, 234, PanelFont::Medium, true);
            hit(22, 112, 238, 36, 10);
            hit(260, 112, 239, 36, 11);
            if (captain) {
                caption(22, 178, "CONNECTION");
                label(22, 211, "LAN or VPN");
                button(146, 191, 241, 12,
                       addresses.empty() ? "No private IPv4" : addresses.at(choice) + "    >", false,
                       !addresses.empty());
                button(398, 191, 101, 13, "Refresh");
                text(22, 253, "Choose an address your first officer can reach.", dim);
                text(22, 275, "The invitation includes a private key and expires in 5 minutes.", dim);
                button(22, 308, 477, 3, "Host & copy invite", true, !addresses.empty());
                text(22, 367, "Show a code instead", blue, 477, PanelFont::Medium, true);
                if (!addresses.empty())
                    hit(22, 344, 477, 34, 14);
            } else if (!manual) {
                label(22, 194, "Join the captain");
                text(22, 227, "Copy the entire invitation from your private chat.", dim);
                text(22, 250, "CrewLink reads it when you press Join from clipboard.", dim);
                button(22, 308, 477, 4, "Join from clipboard", true);
                text(22, 367, "Enter address and code manually", blue, 477, PanelFont::Medium, true);
                hit(22, 344, 477, 34, 5);
            } else {
                entry(176, 1, "Captain IPv4", ip);
                entry(223, 2, "Pairing code", code);
                text(22, 285, "Use all 32 characters. Press Tab to switch fields.", dim);
                button(22, 308, 477, 14, "Join flight", true, !ip.empty() && validCode(code));
                text(22, 367, "Use clipboard instead", blue, 477, PanelFont::Medium, true);
                hit(22, 344, 477, 34, 5);
            }
        } else {
            caption(22, 133, "PRIVATE SESSION", blue);
            text(22, 175, s.wire.listening() ? "Waiting for first officer" : "Checking the connection", white,
                 477, PanelFont::Title);
            label(22, 211, captain ? addresses.at(choice) : ip);
            if (captain && !code.empty())
                text(22, 245, spaced(), blue);
            else
                text(22, 245,
                     inviteCopied ? "Invitation copied. Send it privately to your first officer."
                                  : "Checking aircraft and plugin versions.",
                     dim);
            text(22, 281, "Pairing expires in 5 minutes. Keep xPilot offline.", dim);
            button(22, 336, 477, 15, "Cancel pairing");
        }
        caption(8, 432, "AIRCRAFT");
        label(8, 459, info, white, 504);
        text(8, 483, "Use the same aircraft, build and stand on both computers.", dim, 501);
    }
    void bar(int x, int y, int w, float v, bool center) {
        box(x, y, w, 5, slate, 2);
        int p = int((w - 6) * std::clamp(center ? .5f + .5f * v : v, 0.f, 1.f));
        if (center)
            box(x + w / 2, y - 2, 1, 9, muted);
        if (!center)
            box(x, y, p + 3, 5, blue, 2);
        box(x + p, y - 2, 8, 9, blue, 4);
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
        box(22, 225, 477, 1, rule);
        caption(22, 248, "CREW ACTIVITY");
        if (s.history.empty())
            text(22, 285, "Cockpit actions will appear here.", dim);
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
        toggle(22, 292, 360, 57, "FF breaker pulls", on, shared,
               on ||
                   (s.live(now()) && s.practice() && local.parked && peer.parked && fo.pairedPulls(cap) > 0));
        text(22, 353,
             sim.training.cb.result.empty() ? "Check each breaker and its system in FF."
                                            : sim.training.cb.result,
             dim, 475);
    }
    bool timing = false, showKeys = false;
    int modePage = -1;
    void pairTabs(const string &a, const string &b, bool second, int id) {
        box(22, 105, 477, 34, slate, 9);
        box(second ? 262 : 25, 108, 234, 28, paper, 7);
        text(25, 127, a, second ? dim : white, 234, PanelFont::Medium, true);
        text(262, 127, b, second ? white : dim, 234, PanelFont::Medium, true);
        hit(22, 105, 238, 34, id);
        hit(260, 105, 239, 34, id + 1);
    }
    void timerAction(bool verify = false) {
        auto t = now();
        check(s.timerWindow(t), "Park both FF aircraft with xPilot offline");
        char file[512]{}, path[4096]{};
        XPLMGetNthAircraftModel(0, file, path);
        auto root = std::filesystem::u8path(path).parent_path();
        auto plane = aircraft();
        check(plane.model == s.me.model && plane.version == s.me.version, "Aircraft changed");
        try {
            if (s.host) {
                s.timers.offer(FFTimers::read(root, s.me), t);
                say("Sharing saved FF timer values with the FO");
            } else {
                check(s.timers.ready(t), "Ask the captain to send timers first");
                if (verify) {
                    auto local = FFTimers::read(root, s.me);
                    auto n = local.within(s.timers.layout, s.timers.times, 5000000);
                    s.timers.comparison = std::to_string(n) + " of " + std::to_string(local.times.size()) +
                                          " saved times within 5 s";
                    return;
                }
                FFTimers::makeCopy(root, s.me, s.timers.layout, s.timers.times);
                s.timers = {};
                say("CLTIMERS saved. Disconnect before loading in FF.");
            }
        } catch (const std::filesystem::filesystem_error &) {
            throw std::runtime_error("Check FF situation folder access");
        }
    }
    void ffFaults() {
        double t = now();
        bool enabled = s.live(t) && s.practice();
        pairTabs("Scenarios", "Random timers", timing, 60);
        if (timing) {
            label(22, 168, "Shared countdowns in a separate FF situation");
            text(22, 193, "1. Both save a fresh, fault-free CLCHECK in FF Situations.", dim);
            text(22, 216, "2. Captain sends the saved times. FO saves a new local copy.", dim);
            text(22, 239, "3. Disconnect. Load CLCHECK and CLTIMERS together, then pair.", dim);
            box(22, 255, 477, 1, rule);
            bool ready = s.timers.ready(t);
            string state = !s.timerWindow(t) ? "Both park, set brakes and disconnect xPilot"
                           : ready           ? std::to_string(s.timers.total) + " saved timers / " +
                                         std::to_string(int(90 - (t - s.timers.started))) + " s left"
                           : s.host ? "Send times only. No other situation files are shared."
                                    : "Waiting for the captain's saved timers";
            if (ready && !s.timers.comparison.empty())
                state = s.timers.comparison;
            text(22, 280, state, ready ? blue : dim, 475);
            if (s.host)
                button(22, 299, 477, 62, "Send CLCHECK timers", true,
                       s.timerWindow(t) && t - s.timers.started >= 3);
            else {
                button(22, 299, 190, 73, "Check saved times", false, s.timerWindow(t) && ready);
                button(223, 299, 276, 62, "Create local CLTIMERS copy", true, s.timerWindow(t) && ready);
            }
            text(22, 357, "Experimental. FF controls when each failure actually occurs.", gold, 477);
            text(22, 378, "This does not mirror new failures in flight.", dim, 477);
            return;
        }
        label(22, 168, "1   Save the same scenario on both EFBs");
        button(22, 181, 226, 54, "Compare saved files", false, enabled);
        button(259, 181, 240, 55, "5 s ACTIVATE cue / CAPT", true,
               s.host && s.scenarioMatches(t) && s.activateAt + 8 < t);
        auto cue = s.drillCue(t);
        text(22, 235, !cue.empty() ? cue : s.scenario.result(FFCheck::Scenario, t),
             s.scenarioMatches(t) ? mint : dim, 475);
        text(22, 256, "Both pilots press ACTIVATE on their EFB at the cue.", dim, 475);
        box(22, 273, 477, 1, rule);
        label(22, 300, "2   Check the result");
        text(22, 323, "Save a fresh CLCHECK in FF Situations on each aircraft.", dim, 475);
        button(22, 340, 171, 56, "Compare CLCHECK", false, enabled);
        text(205, 360, enabled ? s.snapshot.result(FFCheck::Snapshot, t) : "Disconnect xPilot first",
             s.snapshot.fresh(t) && s.snapshot.local.id == s.snapshot.peer.id &&
                     s.snapshot.local.states == s.snapshot.peer.states
                 ? mint
                 : dim,
             294);
    }
    void routes() {
        auto &plan = s.route.plan;
        bool ready = s.live(now());
        caption(22, 127, "SIMBRIEF");
        label(22, 155, "Using the aircraft CDU");
        text(22, 179, "Retrieve the same briefing in both EFBs. Press REQUEST once.", dim);
        text(22, 201, "Wait for LOAD on both CDUs, then check the route before EXEC.", dim);
        box(22, 220, 477, 1, rule);
        caption(22, 247, "SHARE AN EXPORTED .FMS FILE");
        text(22, 273,
             s.host && preview.ready() ? preview.summary()
             : plan.ready()            ? plan.summary()
             : s.host                  ? "Preview the newest file in Output / FMS plans."
                                       : "Waiting for a route from the captain.",
             white, 475);
        if (s.host) {
            button(22, 290, 225, 70, "Preview latest .fms", false, ready);
            button(259, 290, 240, 71, "Share previewed route", true, ready && preview.ready());
        } else
            button(22, 290, 477, 72, "Save shared route", true, ready && plan.ready() && !s.route.confirmed);
        text(22, 361,
             plan.ready()
                 ? "CO ROUTE    " + plan.id + (s.route.confirmed ? "     Both saved" : "     Pending")
                 : "The crew chooses when to load the flight plan.",
             plan.ready() ? mint : dim, 475);
    }
    void modes() {
        auto &cap = s.host ? s.motion.deck : s.other.deck;
        auto &fo = s.host ? s.other.deck : s.motion.deck;
        size_t total = cap.modes.size() + cap.lamps.size();
        caption(22, 163, "INDICATION");
        caption(231, 163, "CAPTAIN");
        caption(338, 163, "FIRST OFFICER");
        auto status = [](unsigned v, bool lamp) {
            return v == unknown ? string("--")
                   : lamp       ? (v ? string("Lit") : string("Off"))
                                : std::to_string(v);
        };
        for (int row = 0; row < 7; ++row) {
            size_t i = 7 * modePage + row;
            if (i >= total)
                break;
            bool lamp = i >= cap.modes.size();
            size_t j = lamp ? i - cap.modes.size() : i;
            int y = 186 + 22 * row;
            auto a = lamp ? cap.lamps[j] : cap.modes[j], b = lamp ? fo.lamps[j] : fo.modes[j];
            Color color = a == unknown || b == unknown || !s.live(now()) ? dim : a == b ? white : gold;
            text(22, y, lamp ? string("MCP / ") + lampNames[j] : modeNames[j], dim, 204);
            label(231, y, status(a, lamp), color);
            label(338, y, status(b, lamp), color);
        }
        text(22, 340, "Raw simulator codes and FF lamps. A dash means unavailable.", dim, 477);
        button(22, 352, 120, 75, "Previous", false, modePage > 0);
        text(145, 372, std::to_string(modePage + 1) + " of " + std::to_string((total + 6) / 7), dim, 230,
             PanelFont::Medium, true);
        button(379, 352, 120, 76, "Next", false, size_t(modePage + 1) * 7 < total);
    }
    void autopilot() {
        box(22, 105, 477, 34, slate, 9);
        int active = modePage >= 0 ? 1 : showKeys ? 2 : 0;
        const char *tabs[] = {"Targets", "Modes & lamps", "MCP keypad"};
        int ids[] = {63, 74, 64};
        for (int i = 0; i < 3; ++i) {
            int x = 25 + i * 157;
            if (active == i)
                box(x, 108, 157, 28, paper, 7);
            text(x, 127, tabs[i], active == i ? white : dim, 157, PanelFont::Medium, true);
            hit(x, 105, 157, 34, ids[i]);
        }
        if (modePage >= 0)
            return modes();
        const bool live = s.live(now());
        if (showKeys) {
            for (int i = 0; i < 24; ++i) {
                button(22 + i % 4 * 121, 150 + i / 4 * 38, 114, 1000 + i, s.buttons[i].label.substr(4), false,
                       live && s.allowed(s.key(i)));
            }
            return;
        }
        const auto &cap = s.host ? s.motion : s.other, &fo = s.host ? s.other : s.motion;
        caption(22, 169, "SELECTOR");
        caption(148, 169, "CAPTAIN");
        caption(270, 169, "FIRST OFFICER");
        caption(414, 169, "STATUS");
        auto val = [](const Motion &m, int i) {
            if (!m.deck.available(i) || !validDial(i, m.dials[i], m.deck.mach()))
                return string("--");
            char buf[20];
            snprintf(buf, sizeof buf, (i == 2 && m.deck.mach()) ? "%.3f" : "%.0f", m.dials[i]);
            return string(buf);
        };
        for (int i = 0; i < 4; ++i) {
            int y = 194 + i * 25;
            auto x = val(cap, i), z = val(fo, i);
            bool read = live && cap.deck.commonUnits(i, fo.deck) && x != "--" && z != "--";
            bool same =
                read && std::abs(dialError(i, cap.dials[i], fo.dials[i])) <= tolerance(i, cap.deck.mach());
            text(22, y, i == 2 && cap.deck.mach() ? "Mach" : knobNames[i], dim);
            label(148, y, x);
            label(270, y, z);
            text(414, y, !read ? "--" : same ? "Match" : "Check", !read ? dim : same ? mint : gold, 83);
        }
        box(22, 283, 477, 1, rule);
        unsigned shared = 0, disagree = 0;
        auto compare = [&](const auto &a, const auto &b) {
            for (size_t i = 0; i < a.size(); ++i)
                if (a[i] != unknown && b[i] != unknown) {
                    ++shared;
                    disagree += unsigned(a[i] != b[i]);
                }
        };
        compare(cap.deck.lamps, fo.deck.lamps);
        compare(cap.deck.modes, fo.deck.modes);
        text(22, 309,
             std::to_string(shared) + " modes and lamps compared     /     " + std::to_string(disagree) +
                 " differences",
             disagree ? gold : dim);
        text(22, 332,
             !sim.mcpAlert.empty() ? sim.mcpAlert : "Verify the active and armed modes on both PFDs.",
             sim.mcpAlert.empty() ? dim : gold, 475);
        button(22, 349, 212, 66, "Match targets / CAPT", false, s.host && live && !s.handingOver());
        bool on = (sim.training.consent & ExtraSystems::Align) != 0;
        toggle(256, 349, 242, 65, "Auto align", on, (s.other.extra.consent & ExtraSystems::Align) != 0,
               on || s.timerWindow(now()));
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
            this->toggle(x, 302, 230, id, label, on, (paired & flag) != 0, ready || on);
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
        if (page == 1)
            return autopilot();
        {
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
                 i < sim.values.size() && s.allowed(i) ? valueLabel(s.specs[i], float(sim.values[i].get()))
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
            shape(color);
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
        ox = oy = 0;
        font.prepare();
        int bottom, right;
        XPLMGetWindowGeometry(banner, &left, &top, &right, &bottom);
        auto time = now();
        if (!s.active || (time < until && s.live(time) && !s.radio.held && !s.radio.remoteKeyed &&
                          !s.handingOver() && s.pf.requestedUntil <= time)) {
            box(0, 0, 385, 34, bg, 9);
            box(0, 0, 4, 34, mint);
            text(12, 22, mini && time >= until ? "CrewLink 777   /   Click to reopen" : error, white, 360);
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
        box(0, 0, 385, 34, bg, 9);
        box(0, 0, 4, 34, s.live(time) ? mint : gold);
        text(13, 22, s.handingOver() ? "PENDING" : s.pf.fo ? "PF   FO" : "PF   CAPT", mint, 85);
        bool monitoring = s.live(time) && !s.flying();
        text(105, 22, activity, waiting || !s.live(time) || !sim.mcpAlert.empty() ? gold : white,
             monitoring ? 226 : 270);
        if (monitoring)
            yoke(s.other.stick[1], s.other.stick[0]);
    }
    void symbol(int x, int y, int n, Color c, Color fill) {
        auto stroke = [&](int a, int b, int e, int f) { line(x + a, y + b, x + e, y + f, c); };
        auto outline = [&](int a, int b, int w, int h, int r) {
            box(x + a, y + b, w, h, c, r);
            box(x + a + 2, y + b + 2, w - 4, h - 4, fill, std::max(0, r - 2));
        };
        if (n == 0) {
            planeMark(x - 2, y - 2, 22, c);
            return;
        }
        if (n == 1) {
            outline(1, 1, 16, 16, 8);
            stroke(9, 5, 9, 9);
            stroke(9, 9, 14, 9);
            return;
        }
        if (n == 2) {
            outline(2, 0, 14, 18, 3);
            for (int i = 0; i < 6; ++i)
                box(x + 5 + i % 3 * 3, y + 9 + i / 3 * 3, 2, 2, c);
            stroke(5, 5, 13, 5);
            return;
        }
        if (n == 3) {
            box(x + 6, y, 6, 11, c, 3);
            stroke(2, 7, 4, 12);
            stroke(4, 12, 9, 14);
            stroke(9, 14, 14, 12);
            stroke(14, 12, 16, 7);
            stroke(9, 14, 9, 18);
            return;
        }
        if (n == 4) {
            outline(0, 4, 18, 13, 3);
            stroke(5, 4, 6, 1);
            stroke(6, 1, 12, 1);
            stroke(12, 1, 13, 4);
            stroke(5, 8, 13, 8);
            return;
        }
        if (n == 5) {
            for (int j = 0; j < 3; ++j) {
                int py = 3 + j * 6;
                stroke(1, py, 17, py);
                box(x + (j == 1 ? 9 : 4), y + py - 2, 4, 5, c, 2);
            }
            return;
        }
        if (n == 6) {
            stroke(0, 10, 4, 10);
            stroke(4, 10, 7, 3);
            stroke(7, 3, 11, 16);
            stroke(11, 16, 14, 9);
            stroke(14, 9, 18, 9);
            return;
        }
        if (n == 7) {
            stroke(1, 16, 9, 2);
            stroke(9, 2, 17, 16);
            stroke(1, 16, 17, 16);
            stroke(9, 7, 9, 11);
            box(x + 8, y + 12, 2, 2, c);
            return;
        }
        if (n == 8) {
            stroke(6, 1, 6, 6);
            stroke(12, 1, 12, 6);
            outline(2, 5, 14, 9, 3);
            stroke(9, 14, 9, 18);
            return;
        }
        outline(0, 11, 7, 7, 3);
        outline(11, 0, 7, 7, 3);
        stroke(4, 12, 14, 6);
    }
    void nav(int n, int y, const string &name) {
        bool selected = page == n;
        Color fill = selected ? blue : side;
        if (selected)
            box(10, y, 164, 31, fill, 8);
        symbol(21, y + 6, n, selected ? paper : blue, fill);
        text(50, y + 20, name, selected ? paper : white, 120, selected ? PanelFont::Medium : PanelFont::Body);
        hit(10, y, 164, 31, 40 + n);
    }
    void draw() {
        int b, r;
        XPLMGetWindowGeometry(win, &left, &top, &r, &b);
        ox = oy = 0;
        boxes.clear();
        font.prepare();
        box(0, 0, W, H, muted, 17);
        box(1, 1, W - 2, H - 2, bg, 16);
        box(1, 1, 183, H - 2, side, 16);
        box(158, 1, 26, H - 2, side);
        box(184, 1, 1, H - 2, rule);
        Color dots[] = {Color{1, .36f, .33f}, Color{1, .74f, .19f}, Color{.16f, .79f, .25f}};
        for (int i = 0; i < 3; ++i) {
            int x = 17 + 21 * i;
            box(x, 19, 13, 13, dots[i], 7);
            hit(x - 3, 16, 19, 19, 80 + i);
        }
        box(17, 51, 34, 34, blue, 9);
        planeMark(18, 52, 32, paper);
        label(61, 65, "CrewLink 777", white, 117);
        caption(61, 81, "0.6   ALPHA", dim, 116);
        bool ff = s.profile.ff();
        const char *titles[] = {"Overview",
                                ff ? "Autopilot" : "Controls",
                                ff ? "CDU" : "Shared controls",
                                "VATSIM",
                                "Weight & fuel",
                                "Shared controls",
                                "X-Plane training",
                                "FF failures",
                                "Circuit breakers",
                                "Flight plan"};
        string title = s.active ? titles[page] : (s.wire.open() ? "Pairing" : "Connect your crew");
        text(208, 42, title, white, 306, PanelFont::Title);
        bool connected = s.live(now());
        Color statusColor = connected ? mint : !s.wire.open() && !s.active ? dim : gold;
        string state = connected       ? "Connected"
                       : s.active      ? "Suspended"
                       : s.wire.open() ? "Pairing"
                                       : "Offline";
        box(598, 21, 108, 28, connected ? softGreen : slate, 14);
        box(610, 31, 8, 8, statusColor, 4);
        text(625, 40, state, statusColor, 78, PanelFont::Medium);
        if (s.active) {
            caption(19, 113, "FLIGHT DECK");
            nav(0, 121, titles[0]);
            nav(1, 154, titles[1]);
            if (ff)
                nav(2, 187, titles[2]);
            nav(9, ff ? 220 : 187, titles[9]);
            nav(4, ff ? 253 : 220, titles[4]);
            nav(3, ff ? 286 : 253, titles[3]);
            nav(ff ? 5 : 2, ff ? 319 : 286, titles[5]);
            caption(19, 375, "TRAINING");
            if (ff) {
                nav(7, 384, titles[7]);
                nav(8, 417, "Breakers");
            }
            nav(6, ff ? 450 : 384, "X-Plane");
            char status[128];
            snprintf(status, sizeof status,
                     "%s    /    %s    /    XP %d    /    %d ms RTT    /    %d ms jitter",
                     captain ? "Captain" : "First Officer", s.me.model.c_str(), s.me.xp,
                     int(s.clock.rtt * 1000), int(s.clock.jitter * 1000));
            text(208, 68, status, dim, 506);
            ox = 200;
            card(5, 93, 512, 305);
            if (page == 0)
                flight();
            else if (page == 4)
                weight();
            else if (page == 3)
                radios();
            else if (page == 9)
                routes();
            else
                pad();
            if (page == 0) {
                toggle(8, 410, 218, 67, "Activity strip", showFeed, true, true);
                if (ff)
                    button(350, 410, 164, 22, "Move to my seat");
            } else if (page == 3) {
                toggle(8, 410, 298, 68, "Share xPilot callsign", s.shareCallsign, true, true);
            } else if (page == 5 || (!ff && page == 2)) {
                button(8, 410, 240, 69, "Write report to Log.txt");
            } else if (page == 1 && ff) {
                text(8, 430, "To enable Auto align, park both aircraft and disconnect xPilot.", dim, 509);
            } else if (page == 7 || page == 6 || page == 8) {
                text(8, 430,
                     !s.practice() ? "Disconnect xPilot on both sides for training."
                     : page == 7   ? "FF training is separate from X-Plane failures."
                                   : "Only enable training options you both want to use.",
                     dim, 504);
            } else
                text(8, 430, "You can close this panel and use the 3D cockpit.", dim, 502);
            box(6, 452, 510, 1, rule);
            if (page != 0 && ff)
                button(8, 466, 157, 22, "Seat view");
            else
                label(8, 486, s.pf.fo ? "FO flying" : "Captain flying", mint, 155);
            button(181, 466, 157, 23, "Hide panel");
            button(356, 466, 158, 15, "Disconnect");
        } else {
            caption(19, 130, "BEFORE PAIRING");
            const char *steps[] = {"Park together", "Match aircraft", "Keep xPilot offline"};
            const char *helper[] = {"Set parking brakes", "Same model and build", "Connect after pairing"};
            for (int i = 0; i < 3; ++i) {
                int y = 149 + i * 74;
                box(17, y, 23, 23, softBlue, 11);
                text(17, y + 16, std::to_string(i + 1), blue, 23, PanelFont::Medium, true);
                label(46, y + 16, steps[i], white, 134);
                text(19, y + 41, helper[i], dim, 159);
            }
            box(17, 421, 148, 1, rule);
            label(18, 451, "Direct connection", white, 157);
            text(18, 475, "LAN or private VPN", dim, 157);
            text(208, 68, "Choose your seat to start a private flight.", dim, 480);
            ox = 200;
            lobby();
        }
        ox = oy = 0;
        if (now() < until && !error.empty()) {
            box(200, 50, 520, 33, softBlue, 8);
            text(209, 71, error, blue, 503, PanelFont::Medium);
        }
    }
    void click(int id) {
        if (id == 80 || id == 81 || id == 23) {
            select(0);
            mini = id == 81;
            XPLMSetWindowIsVisible(win, 0);
            if (mini)
                XPLMSetWindowIsVisible(banner, 1);
            return;
        }
        if (id == 82) {
            int l, b, r, t;
            XPLMGetScreenBoundsGlobal(&l, &t, &r, &b);
            int x = l + std::max(0, (r - l - W) / 2), y = t - std::max(0, (t - b - H) / 2);
            XPLMSetWindowGeometry(win, x, y, x + W, y - H);
            return;
        }
        if ((s.wire.open() || s.active) && id < 15)
            return;
        if (!s.active && id > 15)
            return;
        if (id == 1 || id == 2) {
            select(id);
            return;
        }
        select(0);
        if (id == 3) {
            check(captain && choice < addresses.size(), "Choose a private IPv4");
            connect();
            inviteCopied = copyInvitation(invitation(addresses[choice], code));
            if (inviteCopied)
                wipe(code);
            else
                say("Clipboard unavailable. Send the code privately.");
        } else if (id == 4) {
            auto v = parseInvite(pasteInvitation());
            captain = false;
            ip = v.first;
            code = std::move(v.second);
            connect();
            wipe(code);
        } else if (id == 5) {
            manual = !manual;
            if (manual)
                select(1);
        } else if (id == 10 || id == 11) {
            manual = false;
            wipe(code);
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
        } else if (id >= 30 && id <= 32)
            cdu = id - 30;
        else if (id >= 40 && id <= 49)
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
        else if (id == 60 || id == 61)
            timing = id == 61;
        else if (id == 62)
            timerAction();
        else if (id == 63 || id == 64) {
            modePage = -1;
            showKeys = id == 64;
        } else if (id == 73)
            timerAction(true);
        else if (id == 74)
            modePage = 0;
        else if (id == 75 && modePage > 0)
            --modePage;
        else if (id == 76 && modePage >= 0 &&
                 size_t(modePage + 1) * 7 < std::size(modePaths) + std::size(lampNames))
            ++modePage;
        else if (id == 65)
            sim.training.toggle(s, ExtraSystems::Align, now());
        else if (id >= 66 && id <= 72) {
            static constexpr uintptr_t items[]{17, 6, 15, 8, 10, 11, 12};
            ::menu(nullptr, reinterpret_cast<void *>(items[id - 66]));
        } else if (id >= 1000 && s.live(now())) {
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
    if (!a)
        return 0;
    if (state == xplm_MouseUp) {
        a->dragging = false;
        return 1;
    }
    if (state == xplm_MouseDrag) {
        if (a->dragging) {
            int l, t, r, b;
            XPLMGetScreenBoundsGlobal(&l, &t, &r, &b);
            int x0 = std::clamp(x - a->dragX, l, std::max(l, r - W));
            int y0 = std::clamp(y + a->dragY, std::min(t, b + H), t);
            XPLMSetWindowGeometry(a->win, x0, y0, x0 + W, y0 - H);
        }
        return 1;
    }
    if (state != xplm_MouseDown)
        return 1;
    try {
        a->dragging = false;
        int l, t, r, b;
        XPLMGetWindowGeometry(a->win, &l, &t, &r, &b);
        x -= l;
        y = t - y;
        for (auto b : a->boxes)
            if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
                a->click(b.id);
                return 1;
            }
        if (y >= 0 && y < 50) {
            a->dragging = true;
            a->dragX = x;
            a->dragY = y;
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
            a->inviteCopied = true;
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
        w.left = l + std::max(0, std::min(55, r - l - W));
        w.top = t - std::max(0, std::min(90, t - b - H));
        w.right = w.left + W;
        w.bottom = w.top - H;
        w.layer = xplm_WindowLayerFloatingWindows;
        w.decorateAsFloatingWindow = xplm_WindowDecorationNone;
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
                a->mini = false;
                XPLMSetWindowIsVisible(a->banner, 0);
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
