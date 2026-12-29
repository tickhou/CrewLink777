#include "sim.hpp"
#include "efb_refs.hpp"
#include "invite.hpp"
#include "tailscale.hpp"
#include "ff_devices.hpp"
#include "ff_checkpoint_job.hpp"
#include "bug_log.hpp"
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
constexpr int W = 552, H = 514, HomeH = 290, LobbyH = 436;
struct Color {
    float r, g, b;
};
constexpr Color rgb(unsigned n) {
    return {float((n >> 16) & 255) / 255, float((n >> 8) & 255) / 255, float(n & 255) / 255};
}
constexpr Color bg = rgb(0xf6f7fa), paper = rgb(0xffffff), rule = rgb(0xdce1e8),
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
    NavJob navJob;
    std::array<XPLMCommandRef, 6> keys{};
    Simulator sim{s};
    TouchRefs touchRefs;
    int detail = 0;
    bool mirrorOpen = false;
    enum { SharedKeysStart = 380, SharedKeysEnd, SharedKeyBase = 400 };
    // A click refers to what was drawn. Do not reinterpret it on a new page.
    FmcMirror::Page displayedFmc{};
    double displayedFmcAt = -1;
    uint32_t displayedGrant = 0;
    int displayedFmcUnit = -1;
    void clearTerminal() {
        displayedFmc = {};
        displayedFmcAt = -1;
        displayedGrant = 0;
        displayedFmcUnit = -1;
    }
    enum { ResultsOpen = 180, ResultsLeft, ResultsRight, ResultsCenter, ResultsStop, SensorFollow };
    FFLiveFaultWatch monitor;
    fs::path monitorRoot;
    bool watch = false;
    BugLog bugs;
    bool bugPage = false;
    XPLMWindowID win = nullptr, banner = nullptr;
    XPLMFlightLoopID visualLoop = nullptr;
    XPLMMenuID menu = nullptr;
    int item = -1;
    bool captain = true;
    std::vector<string> addresses;
    size_t choice = 0;
    std::vector<string> menuIPs;
    TailEndpoint tail;
    TailJob tailJob;
    void checkTail() {
        if (!s.wire.open())
            tailJob.start();
    }
    bool hasAddress() const { return choice < addresses.size(); }
    void refreshAddresses(std::vector<string> next) {
        if (s.wire.open())
            return;
        // Interface ordering can change on a VPN reconnect. Never silently
        // move an existing host selection onto a different network.
        if (hasAddress()) {
            auto found = std::find(next.begin(), next.end(), addresses[choice]);
            choice = found == next.end() ? string::npos : size_t(found - next.begin());
        }
        addresses = std::move(next);
    }
    bool showFeed = false;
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
            auto next = Route::latest(planFolder());
            s.nav.requirePlanFor(next.cycle, s.me);
            preview = std::move(next);
            say(preview.summary() + " / confirm to share");
        } else if (id == 11) {
            check(s.host && preview.ready(), "Preview latest SimBrief .fms first");
            s.nav.requirePlanFor(preview.cycle, s.me);
            s.route.offer(preview, now(), planFolder());
            preview = {};
            say("Sharing CO ROUTE " + s.route.plan.id);
        } else if (id == 12) {
            check(!s.host, "FO saves the received route");
            if (s.route.plan.ready())
                s.nav.requirePlanFor(s.route.plan.cycle, s.me);
            s.route.accept(planFolder());
            say("Saved / CO ROUTE " + s.route.plan.id);
        } else {
            check(s.route.plan.ready(), "No shared route");
            auto &plan = s.route.plan;
            say(plan.from + "-" + plan.to + " / " + plan.id +
                (s.route.confirmed ? " / saved" : " / pending"));
        }
    }
    enum class Review { None, Activity, Weight, Radio, Autopilot, Controls, Gauges, Systems, CDU,
                        FF, Engine, Timers, State, Route };
    struct Notice {
        string text;
        Review destination = Review::None;
        bool warning = false;
        bool transient = false;
    };
    bool toolsOpen = false;
    Review displayedReview = Review::None;
    double yokeUntil = 0;
    float lastRoll = 0, lastPitch = 0;
    int currentMenu = -1;
    int panelHeight() const {
        if (bugPage || (s.active && (page || toolsOpen))) return H;
        return s.active ? HomeH : LobbyH;
    }
    // Resize only on a change of view. Retain the top-left position whenever possible.
    void fitPanel() {
        if (!win) return;
        int l,t,r,b;
        XPLMGetWindowGeometry(win,&l,&t,&r,&b);
        const int h=panelHeight();
        if (r-l==W && t-b==h) return;
        int leftEdge,topEdge,rightEdge,bottomEdge;
        XPLMGetScreenBoundsGlobal(&leftEdge,&topEdge,&rightEdge,&bottomEdge);
        l=std::clamp(l,leftEdge,std::max(leftEdge,rightEdge-W));
        t=std::clamp(t,std::min(topEdge,bottomEdge+h),topEdge);
        XPLMSetWindowGeometry(win,l,t,l+W,t-h);
    }
    void navigate(int next=0, bool expand=false) {
        page=next;
        toolsOpen=expand;
        bugPage=enginePage=mirrorOpen=false;
        clearTerminal();
        detail=0;
        displayedReview=Review::None;
        displayedOffer=-1;
        // Discard old hit regions before an input can reach the new screen.
        boxes.clear();
    }
    bool towing() const {
        auto &a=s.motion.extra, &b=s.other.extra;
        return a.tugBusy() || b.tugBusy() || ((a.consent | b.consent) & ExtraSystems::Tow);
    }
    bool canTransfer(double t) const {
        if (!s.active) return false;
        if (s.host && s.pf.fo) return true;
        if (!s.live(t) || towing() || s.shared.selected() >= 0) return false;
        return s.host ? s.pf.requestedUntil>t : (s.pf.fo || s.pf.requestedUntil<=t);
    }
    void transferButton(int x, int y, int width, double t) {
        const bool requested=s.pf.requestedUntil>t;
        const char *name = s.host ? (s.pf.fo ? "Take control" : requested ? "Give FO control" : "Await FO request")
                                   : (s.pf.fo ? "Return to CAPT" : requested ? "Requested" : "Request control");
        if (s.shared.selected() >= 0 && !s.pf.fo) name = "CAPT flies / FMC";
        bool allowed=canTransfer(t);
        button(x,y,width,20,name,allowed,allowed);
    }
    // This summary never issues commands, accepts files, or enables a training option.
    Notice attention(double t, bool strip=false) const {
        if (!s.live(t)) {
            if (!s.clock.fresh(t)) return {"Link stale. Check both connections.",Review::None,true,true};
            return {s.motion.paused ? "Paused here. Controls suspended." : "Other seat paused. Controls suspended.",
                    Review::None,true,true};
        }
        if (auto cue=s.drillCue(t); !cue.empty()) return {cue,Review::None,true,true};
        if (s.handingOver()) return {"Waiting for FO confirmation",Review::None,true,true};
        if (s.pf.requestedUntil>t && !s.pf.fo)
            return {s.host ? "FO requests control. Match controls first." : "Waiting for the Captain to confirm.",
                    Review::None,true,true};
        if (s.radio.held || s.radio.remoteKeyed) return {s.pttStatus(),Review::Radio,false,true};
        const bool ff=s.profile.ff();
        if (!sim.mcpAlert.empty()) {
            Review dest=Review::Activity;
            if (sim.mcpAlert==sim.loadProblem) dest=Review::Weight;
            else if (ff && sim.readingMonitor.different && sim.mcpAlert=="XP / "+sim.readingMonitor.warning)
                dest=Review::Gauges;
            else if (ff && sim.mcpAlert=="CHECK / "+sim.systemDifference) dest=Review::Systems;
            else if (ff && sim.mcpAlert==sim.monitor.warning) dest=Review::Autopilot;
            else if (sim.mcpAlert==sim.warning) dest=Review::Controls;
            else if (ff) dest=Review::Autopilot;
            return {sim.mcpAlert,dest,true,true};
        }
        for (const auto &e:s.history) {
            if (t-e.when>4) break;
            if (e.message.find("CHECK CDU")==0) return {e.message,ff?Review::CDU:Review::Controls,true,true};
            if (e.message.find("CHECK MCP")==0) return {e.message,ff?Review::Autopilot:Review::Controls,true,true};
            if (e.message.find("NO COMMAND")!=string::npos) return {e.message,Review::Controls,true,true};
        }
        if (ff && !s.host && s.exchange.valid(t)) {
            if (s.exchange.stage==FFExchange::Offered) return {"Captain offered a saved FF state",Review::State,false,true};
            if (s.exchange.stage==FFExchange::Ready) return {"FF state ready for review",Review::State,false,true};
        }
        if (ff && !s.host && s.timers.ready(t)) {
            if (s.timers.plan.active()) return {s.timers.plan.label(),Review::Engine,false,true};
            return {"Captain shared FF timers",Review::Timers,false,true};
        }
        if (std::abs(s.other.mass-s.motion.mass)>500 && s.motion.mass>0 && s.other.mass>0)
            return {"Weight differs by over 500 kg",Review::Weight,true,true};
        if (ff && (s.motion.extra.engines.applied || s.other.extra.engines.applied))
            return {"Engine follow active. Check EICAS.",Review::Engine,true,true};
        // The home screen keeps its Review link. A standing reminder should
        // not hide a new cockpit action on the small activity strip.
        const bool recent=!s.history.empty() && t-s.history.front().when<3;
        if (strip && recent) return {s.history.front().message,Review::None,false,true};
        if (ff && (s.liveFaults.different || s.liveFaults.savedDifferent(t)))
            return {s.liveFaults.different ? "Check FF indications" : "Saved FF faults differ",Review::FF,true,false};
        if (!s.host && s.route.plan.ready() && !s.route.confirmed)
            return {"Flight plan ready to review",Review::Route,false,false};
        if (ff && s.me.xp==12 && s.other.extra.engines.armed && !s.motion.extra.engines.armed)
            return {"Other seat enabled engine follow",Review::Engine,false,false};
        if (recent) return {s.history.front().message,Review::None,false,true};
        return {};
    }
    bool showStrip(double t) {
        if (mini || t<until) return true;
        if (!s.active) return false;
        if (s.live(t) && !s.flying()) {
            auto &axis=s.other.stick;
            if (std::abs(axis[0]-lastPitch)>.025 || std::abs(axis[1]-lastRoll)>.025) {
                lastPitch=axis[0]; lastRoll=axis[1];
                yokeUntil=t+2;
            }
        } else yokeUntil=0;
        return showFeed || t<yokeUntil || attention(t,true).transient;
    }
    void reviewNotice(double t) {
        if (!s.active || page || bugPage || displayedReview==Review::None) return;
        auto dst=attention(t).destination;
        if (dst!=displayedReview) return;
        switch(dst) {
        case Review::Weight: navigate(4); break;
        case Review::Radio: navigate(3); break;
        case Review::Route: navigate(9); break;
        case Review::Controls: navigate(s.profile.ff()?5:2); break;
        case Review::Autopilot: navigate(1); modePage=-1; showKeys=false; break;
        case Review::CDU: navigate(2); detail=2; break;
        case Review::Gauges:
            navigate(10); groundTab=4; groundList=int(sim.readingMonitor.first)/6; break;
        case Review::Systems: navigate(6); break;
        case Review::FF: navigate(7); detail=7; break;
        case Review::State: case Review::Timers:
            navigate(7); sharedState=dst==Review::State; timing=dst==Review::Timers; break;
        case Review::Engine: navigate(7); detail=7; enginePage=true; break;
        case Review::Activity: navigate(11); break;
        case Review::None: break;
        }
    }
    int menuMode() const { return s.active?2:s.wire.open()?1:0; }
    int menuState() const { return menuMode()+(bugs.active()?4:0); }
    void menuItems() {
        currentMenu=menuState();
        if (!menuMode()) {
            menuIPs = tail.addresses();
            refreshAddresses(menuIPs);
        }
        XPLMClearAllMenuItems(menu);
        auto add = [&](string title, uintptr_t id) {
            XPLMAppendMenuItem(menu, title.c_str(), reinterpret_cast<void *>(id), 1);
        };
        add("Open crew panel",0);
        if (s.active) {
            add("Tools",24);
            if (s.profile.ff()) add("Move to my seat",3);
            add("Request, give or return control",4);
            if (s.host) add("Captain take control",5);
            add("Toggle activity strip",6);
        } else if (!s.wire.open()) {
            for (size_t i=0;i<menuIPs.size();++i)
                add((tail.owns(menuIPs[i]) ? "Host via Tailscale  /  " : "Host & copy invite  /  ")+menuIPs[i],100+i);
            add("Join from clipboard  /  FO",1);
            add("Refresh LAN and VPN addresses",2);
        }
        add("Bug recorder / local only",21);
        if (bugs.active()) add("Mark bug now",22);
        if (s.active || s.wire.open()) add(s.active?"Disconnect":"Cancel pairing",7);
    }
    string ip, code, info, error;
    int focus = 0, page = 0, cdu = 0, left = 0, top = 0;
    int groundTab = 0, groundList = 0;
    bool webList = false;
    size_t shownBreaker = Breakers::count;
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
        try {
            checkTail();
            refreshAddresses(tail.addresses());
            info = aircraft().panelLabel();
        } catch (const std::exception &e) {
            info = e.what();
        }
    }
    void show() {
        if (!s.wire.open())
            status();
        mini = false;
        fitPanel();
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
    void disconnect(string notice = {}) {
        bugs.stop(s, sim, now(), &notice);
        bugPage = false;
        if (banner)
            XPLMSetWindowIsVisible(banner, 0);
        select(0);
        checkpoint.reset();
        detail = 0;
        watch = false;
        monitor.reset(s.liveFaults);
        monitorRoot.clear();
        enginePage = mirrorOpen = false;
        savingOffer = -1;
        clearTerminal();
        engineResult.clear();
        displayedOffer = -1;
        sharedState = false;
        navJob.stop();
        s.stop();
        s.motion = {};
        s.pilot = {};
        yokeUntil=lastPitch=lastRoll=0;
        s.shareCallsign = false;
        firstButton = 0;
        groundTab = groundList = 0;
        webList = false;
        shownBreaker = Breakers::count;
        preview = {};
        sim.clear();
        if (menu && currentMenu!=menuState()) menuItems();
        wipe(code);
        manual = mini = inviteCopied = timing = showKeys = false;
        modePage = -1;
        navigate();
        fitPanel();
        error.clear();
        until = 0;
        // Keep the aircraft identity visible while the disconnect reason expires.
        if (!notice.empty())
            say(std::move(notice));
    }
    void connect() {
        select(0);
        inviteCopied = false;
        auto plane = aircraft();
        if (captain) {
            check(hasAddress(), "Choose a private IPv4");
            code = newCode();
        }
        try {
            const auto &dest = captain ? addresses[choice] : ip;
            check(!tailIPv4(dest) || !tailJob.pending(), "Checking Tailscale. Try again in a moment");
            auto path = tail.route(captain, dest);
            auto caps = sim.bind(plane);
            s.start(captain, path.socketIP, code, plane, caps, now(), Port, path.localSocks);
            if (plane.ff() || plane.checkXPNav()) {
                char file[512]{}, path[4096]{}, root[4096]{};
                XPLMGetSystemPath(root);
                XPLMGetNthAircraftModel(0, file, path);
                navJob.start(fs::u8path(root), fs::u8path(path).parent_path(), plane.checkXPNav());
            }
            info = plane.panelLabel();
            navigate();
            until = 0;
        } catch (...) {
            if (captain)
                wipe(code);
            s.stop();
            sim.clear();
            throw;
        }
    }
    void joinClipboard() {
        auto invite = parseInvite(pasteInvitation());
        captain = false;
        ip = std::move(invite.first);
        wipe(code);
        code = std::move(invite.second);
        try {
            connect();
        } catch (...) {
            wipe(code);
            throw;
        }
        wipe(code);
    }
    void update() {
        sim.bp.retire();
        if (menu && currentMenu!=menuState()) menuItems();
        if (s.diagnostics.enabled) {
            if (bugs.active())
                bugs.update(s, sim, now());
            else {
                s.diagnostics.enabled = false;
                say(bugs.full() ? "Bug log reached 32 MiB. Recording stopped." :
                                  "Bug recording stopped. Check the local log.");
            }
        }
        if (!s.wire.open()) {
            if (tailJob.pending()) {
                try {
                    if (tailJob.collect(tail))
                        menuItems();
                } catch (...) {
                    say("Check Tailscale, then refresh");
                }
            }
            checkpoint.discardFinished();
            pollTimerSave();
            if (banner && !mini && now() > until && XPLMGetWindowIsVisible(banner))
                XPLMSetWindowIsVisible(banner, 0);
            return;
        }
        try {
            if (!s.nav.readyFor(s.me))
                navJob.poll(s.nav);
            bool wasActive = s.active;
            sim.tick(now());
            pollTimerSave();
            if (watch || monitor.busy()) {
                auto t = now();
                watch = watch && s.live(t) && s.profile.ff() && s.practice();
                auto notice = monitor.poll(monitorRoot, s.me, t, watch, s.liveFaults);
                if (!notice.empty()) s.note(notice, t);
            }
            pollCheckpoint();
            if (!s.route.notice.empty()) {
                say(s.route.notice);
                s.route.notice.clear();
            }
            if (!wasActive && s.active) {
                wipe(code);
                navigate();
                mini=false;
                XPLMSetWindowIsVisible(win, 0);
                fitPanel();
                say(s.me.xp != s.peer.xp ? "Connected / mixed XP versions" : "Connected / Captain flying");
            }
            if (banner) {
                double time = now();
                bool visible = !XPLMGetWindowIsVisible(win) && showStrip(time);
                if (visible != bool(XPLMGetWindowIsVisible(banner)))
                    XPLMSetWindowIsVisible(banner, visible);
            }
        } catch (const std::exception &e) {
            disconnect(e.what());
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
                const bool viaTail = hasAddress() && tail.owns(addresses[choice]);
                label(22, 211, viaTail ? "Tailscale" : "LAN or VPN");
                button(146, 191, 241, 12,
                       addresses.empty() ? "No private IPv4"
                       : hasAddress()    ? addresses[choice] + "    >"
                                         : "Select a new address    >", false,
                       !addresses.empty());
                button(398, 191, 101, 13, "Refresh");
                text(22, 253, viaTail ? "Tailscale / using your existing local service."
                    : tail.ready() ? "Click the address for Tailscale or your local network."
                    : tail.enabled ? "Tailscale unavailable. Check the service, then refresh."
                                   : "Choose an address your first officer can reach.", tail.enabled && !tail.ready() ? gold : dim);
                text(22, 275, "The invitation includes a private key and expires in 5 minutes.", dim);
                button(22, 308, 477, 3, "Host & copy invite", true, hasAddress());
                text(22, 367, "Show a code instead", blue, 477, PanelFont::Medium, true);
                if (hasAddress())
                    hit(22, 344, 477, 34, 14);
            } else if (!manual) {
                label(22, 194, "Join the captain");
                text(22, 227, tail.ready() ? "Tailscale ready. Copy the Captain's full invitation."
                    : tail.enabled ? "Tailscale unavailable. Check your local service."
                                   : "Copy the entire invitation from your private chat.",
                     tail.enabled && !tail.ready() ? gold : dim);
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
            label(22, 211, !captain ? ip : hasAddress() ? addresses[choice] : "Check host address");
            if (captain && !code.empty())
                text(22, 245, spaced(), blue);
            else
                text(22, 245,
                     inviteCopied ? "Invitation copied. Send it privately to your first officer."
                                  : "Checking aircraft and plugin versions.",
                     dim);
            text(22, 281, s.me.checkXPNav() ? (!s.nav.xpReady() ? "Checking XP12 AIRAC and CIFP files..." :
                                         "XP AIRAC " + s.nav.xpCycle + "   Waiting for matching aircraft") :
                          s.me.ff() && !s.nav.ready() ? "Checking FF, X-Plane AIRAC and CIFP files..." :
                          s.me.ff() ? "FF " + s.nav.ffCycle + " / XP " + s.nav.xpCycle + "   Waiting for matching files" :
                          "Pairing expires in 5 minutes. Keep xPilot offline.", dim, 477);
            button(22, 336, 477, 15, "Cancel pairing");
        }
        text(8,422,"Park at the same stand with brakes set and xPilot offline.",dim,504,PanelFont::Body,true);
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
        transferButton(270,111,229,t);
        text(22, 170, captain ? "FO INPUTS" : "CAPT INPUTS", dim);
        text(182, 170, s.pttStatus(), s.radio.keyed ? mint : s.radio.held ? gold : dim);
        const char *labels[] = {"PITCH", "ROLL", "YAW", "THR L", "THR R"};
        const int engines = s.profile.engineCount(), stride = 485 / (3 + engines);
        for (int j = 0; j < 3 + engines; j++) {
            const int x = 22 + stride * j;
            string label = j < 3 || engines == 2 ? labels[j] :
                           engines == 1 ? "THR" : "THR " + std::to_string(j - 2);
            text(x, 194, label, dim, stride - 4);
            bar(x, 204, stride - 10, j < 3 ? m.stick[j] : m.thrust[j - 3], j < 3);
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
        else if (!sim.warning.empty() && t<sim.warningUntil)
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
            bool small = s.profile.model == "C172" || s.profile.model == "BE58" || s.profile.stockGlassSingle();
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
    void markBug() {
        if (!bugs.active()) {
            say("Open Bug recorder and start a local log first.");
            return;
        }
        if (bugs.update(s, sim, now(), true))
            say("Bug marked  /  #" + std::to_string(bugs.marks) + "  /  Recording continues");
        else
            say("Marker not recorded. Wait a moment and retry.");
    }
    void toggleBugLog() {
        if (bugs.active()) {
            bugs.stop(s, sim, now());
            say("Finishing log in Output/CrewLink777");
            return;
        }
        char path[4096]{};
        int xpVersion = 0, sdk = 0;
        XPLMHostApplicationID host{};
        XPLMGetSystemPath(path);
        XPLMGetVersions(&xpVersion, &sdk, &host);
        try {
            bugs.start(s, fs::u8path(path) / "Output", xpVersion, now());
            bugs.update(s, sim, now());
            say("Recording locally. Use Mark bug now when a problem occurs.");
        } catch (...) {
            // Recorder errors must never drop a crew connection or show a private path.
            say("Cannot start log. Check Output/CrewLink777 permissions.");
        }
    }
    void drawBugs() {
        const bool recording = bugs.active(), saving = bugs.saving();
        const bool file = !bugs.filename.empty();
        card(5, 93, 512, 305);
        const char *status = recording ? "Recording" : saving ? "Saving" : bugs.failed() ? "Write failed" :
                             bugs.full() ? "Size limit reached" : file ? "Saved" : "Ready to record";
        label(22, 128, status, recording ? mint : bugs.full() || bugs.failed() ? gold : white, 290);
        text(332, 128, std::to_string(bugs.marks) + " markers", dim, 156);
        text(22, 155, "Link timing, control handoffs, CDU and system differences.", dim, 475);
        text(22, 177, "No callsigns, routes, IP addresses or typed CDU text.", dim, 475);
        button(22, 196, 222, 93, recording ? "Stop and save" : "Start local log", !recording, !saving);
        button(257, 196, 241, 94, "Mark bug now", recording, recording);
        box(22, 243, 475, 1, rule);
        caption(22, 267, "X-PLANE   /   OUTPUT   /   CREWLINK777");
        text(22, 292, file ? bugs.filename : "A new .log file is created when you start.", file ? blue : dim, 475);
        if (bugs.lost())
            text(22, 323, "Log busy. Skipped rows   " + std::to_string(bugs.lost()), gold, 475);
        else if (file) {
            auto &row = bugs.sample();
            text(22, 323, "RTT   " + std::to_string(row.rtt) + " ms     /     Blocked   " +
                 std::to_string(row.input.rejected) + "     /     Readback warnings   " +
                 std::to_string(row.missed), dim, 475);
        } else
            text(22, 323, "You can start before pairing to diagnose a failed connection.", dim, 475);
        text(22, 357, "Disconnect ends recording. Send logs only if you choose.", dim, 475);
        text(8, 430, "Bind Mark bug now in X-Plane keyboard or joystick settings.", dim, 505);
        box(6, 452, 510, 1, rule);
        button(8, 466, 157, 95, s.active ? "Back to crew" : "Back to pairing");
        button(181, 466, 157, 23, "Hide panel");
        if (s.active || s.wire.open()) button(356, 466, 158, 15, "Disconnect");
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
        if (s.profile.generic()) {
            text(22, 220, "XP12 generic controls", white, 460, PanelFont::Medium);
            text(22, 249, "Only standard simulator controls are shared.", dim, 463);
            text(22, 273, "Custom avionics and switch animations may stay local.", dim, 463);
            text(22, 313, "Value readback warnings", dim);
            text(310, 313, std::to_string(sim.missed), sim.missed ? gold : white);
            text(22, 357, "Write a local report below to check individual controls.", dim);
            return;
        }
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
        text(22, 357, "Write a local report below to check individual controls.", dim);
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
                 std::to_string(fo.pairedPulls(cap)) + " FO  /  " +
                 std::to_string(cap.pairedPulls(fo)) + " CAPT commands");
        text(22, 180,
             d.different ? std::to_string(d.different) +
                               (d.different == 1 ? " mismatch / " : " mismatches / ") + breakerNames[d.first]
             : d.common ? "Observed positions match"
                        : "No common FF positions",
             d.different ? gold : dim);
        box(22, 203, 477, 1, rule);
        text(22, 225, "Both opt in while parked. Only new single pulls can follow.", dim);
        text(22, 248, "Check the cause before confirming any reset on this seat.", gold);
        bool on = (sim.training.consent & ExtraSystems::Pulls) != 0;
        bool shared = (peer.consent & ExtraSystems::Pulls) != 0;
        toggle(22, 265, 475, 57, "FF breaker pulls", on, shared,
               s.timerWindow(now()) && (fo.pairedPulls(cap) || cap.pairedPulls(fo)));
        toggle(22, 301, 475, 116, "Also follow FO pulls on CAPT", local.options & ExtraSystems::ReverseCB,
               peer.options & ExtraSystems::ReverseCB, on && s.timerWindow(now()) && cap.pairedPulls(fo));
        shownBreaker = sim.training.cb.resetCandidate(s, now());
        if (shownBreaker != Breakers::count)
            button(22, 342, 476, 115, string(s.host ? "Confirm CAPT reset / " : "Confirm FO reset / ") + breakerNames[shownBreaker]);
        else
            text(22, 353, sim.training.cb.result.empty() ? "Check each breaker and its system in FF."
                                                         : sim.training.cb.result, dim, 475);
    }
    bool sharedState = false;
    FFCheckpointJob checkpoint;
    uint32_t displaySerial = 0;
    Bytes displayId;
    fs::path ffRoot() const {
        auto plane = aircraft();
        check(plane.ff() && plane.model == s.me.model && plane.version == s.me.version && plane.xp == s.me.xp,
              "The aircraft changed. Pair again");
        char file[512]{}, path[4096]{};
        XPLMGetNthAircraftModel(0, file, path);
        return fs::u8path(path).parent_path();
    }
    void pollCheckpoint() {
        try {
            checkpoint.guard(s, now());
            checkpoint.discardFinished();
            if (!checkpoint.complete())
                return;
            auto root = ffRoot();
            checkpoint.finish(s, root, now());
            if (s.exchange.stage == FFExchange::Saved)
                say("CLCREW saved. Disconnect before loading it in FF.");
        } catch (const std::filesystem::filesystem_error &) {
            checkpoint.reset();
            bugs.issue(BugLog::Issue::Situation, now());
            checkpoint.message = "Check FF Situations folder access";
            say(checkpoint.message);
        } catch (const std::exception &e) {
            checkpoint.reset();
            bugs.issue(BugLog::Issue::Situation, now());
            checkpoint.message = e.what();
            say(checkpoint.message);
        }
    }
    void stateAction(int id) {
        check(page == 7 && sharedState && s.profile.ff(), "Open FF situations / Shared state");
        auto &x = s.exchange;
        check(x.serial == displaySerial && x.id == displayId, "State changed. Review the new offer");
        if (id == 91) {
            checkpoint.cancel(s);
            return;
        }
        check(!checkpoint.busy(), "Wait for the current file check");
        if ((id >= 84 && id <= 86) || id == 170) {
            check(id != 170 || s.me.xp == 12, "Fault copies need XP12");
            check(s.host && x.stage == FFExchange::Idle, "Select a group before offering");
            checkpoint.scope = id == 170 ? unsigned(FFCheckpoint::Faults) : unsigned(id - 83);
            checkpoint.message.clear();
            return;
        }
        if (id == 171) {
            checkpoint.compareFmc(s, ffRoot(), now());
            return;
        }
        const int expected = s.host                           ? 87
                             : x.stage == FFExchange::Offered ? 88
                             : checkpoint.reviewed(s)         ? 90
                                                              : 89;
        check(id == expected, "Review the state before saving");
        auto root = ffRoot();
        checkpoint.begin(s, root, now());
    }
    void statePage(double t) {
        const auto &x = s.exchange;
        displayId = x.id;
        displaySerial = x.serial;
        const bool eligible = s.exchangeWindow(t), busy = checkpoint.busy();
        const bool idle = x.stage == FFExchange::Idle, saved = x.stage == FFExchange::Saved;
        const bool reviewing = checkpoint.reviewed(s);
        label(22, 166, "Share a saved FF situation", white, 474);
        text(22, 189, "Both save CLCHECK in the EFB. Use a fresh save within 5 minutes.", dim, 477);
        if (s.host) {
            const bool select = idle && !busy;
            button(22, 204, 90, 84, "FMC", checkpoint.scope == FFCheckpoint::Fmc, select);
            button(118, 204, 106, 170, "Faults only", checkpoint.scope == FFCheckpoint::Faults,
                   select && s.me.xp == 12);
            button(230, 204, 176, 85, "AFDS, systems, faults", checkpoint.scope == FFCheckpoint::Systems, select);
            button(412, 204, 87, 86, "All three", checkpoint.scope == FFCheckpoint::Both, select);
        } else if (reviewing) {
            const auto &sum = checkpoint.summary;
            text(22, 214, sum.label(), sum.differs() || sum.active ? gold : mint, 477, PanelFont::Medium);
            string detail = sum.scope == FFCheckpoint::Fmc
                                ? "Local systems and faults stay unchanged."
                                : "Differences    Values " + std::to_string(sum.changedValues) +
                                      "   /   Timers " + std::to_string(sum.changedTimers) +
                                      "   /   Faults " + std::to_string(sum.changes);
            text(22, 235, detail, sum.differs() ? gold : dim, 477);
        } else {
            text(22, 215, "Only accept an offer from a trusted captain.", gold, 477);
            text(22, 235, "You can review it before creating a new situation.", dim, 477);
        }
        string status, action;
        int id = 0;
        if (saved) {
            status = s.host ? "The first officer saved CLCREW." : "CLCREW saved. Your original is unchanged.";
        } else if (idle) {
            status = s.host ? "The FO must accept before the transfer starts." : "Waiting for the captain's offer.";
            if (s.host) {
                id = 87;
                action = "Offer selected state";
            }
        } else if (x.stage == FFExchange::Offered) {
            status = std::to_string((x.total + 1023) / 1024) + " KiB   /   " +
                     (s.host ? "Waiting for FO consent" : "Offer from the captain");
            if (!s.host) {
                id = 88;
                action = "Receive into memory";
            }
        } else if (x.stage == FFExchange::Transferring) {
            status =
                "Transferring   " + std::to_string(100 * x.progress / std::max(size_t(1), x.total)) + "%";
        } else if (s.host)
            status = "Received by FO. Waiting for a local save.";
        else {
            status = reviewing ? "Only CLCREW will be created. No automatic load."
                               : "Received. Check the local CLCHECK for a match.";
            id = reviewing ? 90 : 89;
            action = reviewing ? "Save new CLCREW" : "Review with CLCHECK";
        }
        if (busy)
            status = "Checking local files. Keep both aircraft parked.";
        if (!checkpoint.message.empty() && !busy)
            status = checkpoint.message;
        if (!eligible)
            status = "Match XP and FF, park with brakes set and disconnect xPilot.";
        text(22, 265, status, !eligible || !checkpoint.message.empty() ? gold : saved ? mint : blue, 477);
        if (id || busy)
            button(22, 281, 314, id, busy ? "Working..." : action, true, !busy && eligible && id);
        if (!idle || busy)
            button(346, 281, 153, 91, saved ? "Done" : "Cancel");
        else {
            button(346, 281, 153, 171, "Check saved FMC", false, eligible);
            if (!s.host)
                text(22, 301, "Compares saved data by digest only.", dim, 314);
        }
        box(22, 327, 477, 1, rule);
        text(22, 351,
             saved ? "Disconnect first. Load together in FF Situations."
                   : "May include route, flight ID, position and active failures.",
             gold, 477);
        const auto &f = s.savedFmc;
        if (idle && eligible && (f.local.ready() || f.peer.ready())) {
            const bool match = f.fresh(t) && std::abs(f.sent - f.received) <= 30 && f.local.id == f.peer.id;
            text(22, 376, f.result(FFCheck::SavedFmc, t) + "  /  CLCHECK only", match ? mint : gold, 477);
            return;
        }
        text(22, 376,
             saved ? "Captain loads CLCHECK. First officer loads CLCREW."
                   : "Experimental. No in-flight restore or automatic reload.",
             dim, 477);
    }
    unsigned engineChoice = 2, engineDelay = 1; // Left flameout, ten minutes.
    bool enginePage = false;
    EnginePlan displayedEngine{};
    double displayedOffer = -1;
    std::future<void> timerSave;
    double savingOffer = -1;
    string engineResult;
    void startTimerSave(const fs::path &root) {
        const auto &q = s.timers;
        // Both copies use CLCHECK. Only the main thread touches XPLM and the live offer.
        timerSave = std::async(std::launch::async,
            [root, plane = s.me, layout = q.layout, times = q.times, plan = q.plan] {
                FFTimers::makeCopy(root, plane, layout, times, plan);
            });
        savingOffer = q.started;
        engineResult.clear();
    }
    void pollTimerSave() {
        if (!timerSave.valid() || timerSave.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        // Offers have distinct start times within a session. Disconnect invalidates this one.
        const bool current = savingOffer >= 0 && s.active && s.timers.started == savingOffer && s.timers.ready(now());
        savingOffer = -1;
        if (!current) {
            timerSave = {};
            return;
        }
        const bool engine = s.timers.plan.active();
        string result;
        try {
            timerSave.get();
            result = engine ? "CLENGINE saved / disconnect before loading in FF" :
                              "CLTIMERS saved. Disconnect before loading in FF.";
            if (!engine)
                s.timers = {};
        } catch (const std::filesystem::filesystem_error &) {
            result = "Check your FF situation folder";
        } catch (const std::exception &e) {
            result = e.what();
        } catch (...) {
            result = "Could not save FF training copy";
        }
        if (engine)
            engineResult = result;
        say(result);
    }
    void engineAction(int id) {
        if (!s.active || !s.profile.ff() || page != 7 || s.me.xp != 12) return;
        if (id == 157) {
            detail = 7;
            enginePage = true;
            return;
        }
        if (detail != 7 || !enginePage) return;
        double t=now();
        auto &e=sim.training.engines;
        if (id==158) {
            e.toggle(s,t);
            return;
        }
        if (id==165) {
            enginePage=false;
            return;
        }
        check(!timerSave.valid(), "Wait for the new copy to finish");
        if (id==164) {
            s.timers={};
            displayedOffer=-1;
            return;
        }
        check(EngineLink::canArm(s,t), "Park together with xPilot offline and tow disabled");
        auto &q = s.timers;
        if (id==163) {
            check(q.ready(t) && q.plan.active() && q.plan==displayedEngine &&
                  displayedOffer==q.started && (!s.host || q.index==q.total),
                  "Offer changed. Review the FF exercise first");
            startTimerSave(ffRoot());
            return;
        }
        check(s.host && !(q.ready(t) && q.plan.active()), "Captain only / close the previous offer first");
        if (id==159) engineChoice ^= 1;
        if (id==160) engineChoice = (engineChoice+2)%engineSlots;
        if (id==161) engineDelay = (engineDelay+1)%std::size(engineMinutes);
        if (id==162) {
            EnginePlan plan{uint8_t(engineChoice+1), uint8_t(engineMinutes[engineDelay])};
            auto list=FFTimers::read(ffRoot(),s.me);
            list.schedule(plan);
            q.offer(list,t,plan);
            engineResult.clear();
            say("Review the same engine and delay on both sides");
        }
    }
    void engineView() {
        const double t=now();
        const auto &e=sim.training.engines;
        const auto &cap=(s.host?s.motion:s.other).extra.engines;
        const auto &fo=(s.host?s.other:s.motion).extra.engines;
        bool ok=EngineLink::canArm(s,t);
        toggle(22,104,476,158,"Engine follow / CAPT to FO",e.armed,e.paired,ok);
        caption(22,156,"ENGINE");
        caption(132,156,"CAPTAIN");
        caption(329,156,"FIRST OFFICER");
        for(unsigned i=0;i<2;++i) {
            int y=178+22*i;
            text(22,y,i?"Right":"Left",dim);
            text(132,y,cap.status(i),white,190);
            text(329,y,fo.status(i),white,168);
        }
        text(22,222, e.message.empty() ? "XP fallback only. Check FF EICAS and FAILED ONLY." : e.message,
             e.message.empty() ? dim : gold, 475);
        box(22,236,477,1,rule);
        auto &q=s.timers;
        bool offer=q.ready(t) && q.plan.active();
        bool saving=timerSave.valid();
        displayedOffer=offer?q.started:-1;
        displayedEngine=offer?q.plan:EnginePlan{};
        caption(22,257,"OPTIONAL FF EXERCISE   /   NEW CLENGINE COPY");
        if (offer) {
            label(22,282,q.plan.label(),gold,383);
            text(418,282,std::to_string(std::max(0,int(90-(t-q.started))))+" s",dim,77);
            button(22,294,305,163,"Save new CLENGINE",true,
                   ok && !saving && (!s.host || q.index==q.total));
            button(335,294,164,164,"Close offer",false,!saving);
        } else if (s.host) {
            button(22,267,86,159,engineChoice%2?"Right":"Left",false,ok && !saving);
            button(116,267,249,160,engineFaults[engineChoice/2].ff[engineChoice%2],false,ok && !saving);
            button(373,267,126,161,std::to_string(engineMinutes[engineDelay])+" min",false,ok && !saving);
            button(22,305,477,162,"Offer exercise with CAPT timers",true,ok && !saving);
        } else {
            text(22,280,"Save a fresh, fault-free CLCHECK in FF Situations.",white,475);
            text(22,310,"Waiting for the Captain to offer a side, event and delay.",dim,475);
        }
        text(22,358,saving ? "Writing a new FF copy..." :
             !engineResult.empty() ? engineResult : ok ? "Both need a new CLCHECK. Other timers follow CAPT." :
             "Park offline with tow off to set up an exercise.",dim,477);
        text(22,382,"Only loading CLENGINE in FF can start the native timer.",gold,477);
    }
    bool timing = false, showKeys = false;
    int modePage = -1;
    void timerAction(bool verify = false) {
        auto t = now();
        check(!timerSave.valid(), "Wait for the new copy to finish");
        check(s.timerWindow(t), "Park both FF aircraft with xPilot offline");
        check(!s.timers.plan.active() || !s.timers.ready(t), "Close the engine exercise offer first");
        auto root = ffRoot();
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
                startTimerSave(root);
            }
        } catch (const std::filesystem::filesystem_error &) {
            throw std::runtime_error("Check FF situation folder access");
        }
    }
    void ffFaults() {
        double t = now();
        bool enabled = s.live(t) && s.practice();
        box(22, 105, 477, 34, slate, 9);
        const char *tabs[] = {"Scenarios", "Random timers", "Shared state"};
        const int ids[] = {60, 61, 83};
        for (int k = 0; k < 3; ++k) {
            int x = 22 + 159 * k;
            bool selected = (sharedState ? 2 : int(timing)) == k;
            if (selected)
                box(x+3, 108, 153, 28, paper, 7);
            text(x,127,tabs[k],selected ? white : dim,159,PanelFont::Medium,true);
            hit(x,105,159,34,ids[k]);
        }
        if (sharedState)
            return statePage(t);
        if (timing) {
            label(22, 168, "Shared countdowns in a separate FF situation");
            text(22, 193, "1. Both save a fresh, fault-free CLCHECK in FF Situations.", dim);
            text(22, 216, "2. Captain sends the saved times. FO saves a new local copy.", dim);
            text(22, 239, "3. Disconnect. Load CLCHECK and CLTIMERS together, then pair.", dim);
            box(22, 255, 477, 1, rule);
            if (s.timers.ready(t) && s.timers.plan.active()) {
                text(22,277,"Open Engine link below to review the FF engine exercise.",gold,475);
                return;
            }
            bool ready = s.timers.ready(t);
            const bool saving = timerSave.valid();
            string state = !s.timerWindow(t) ? "Both park, set brakes and disconnect xPilot"
                           : ready           ? std::to_string(s.timers.total) + " saved timers / " +
                                         std::to_string(int(90 - (t - s.timers.started))) + " s left"
                           : s.host ? "Send times only. No other situation files are shared."
                                    : "Waiting for the captain's saved timers";
            if (ready && !s.timers.comparison.empty())
                state = s.timers.comparison;
            text(22, 280, saving ? "Writing a new FF copy..." : state, ready ? blue : dim, 475);
            if (s.host)
                button(22, 299, 477, 62, "Send CLCHECK timers", true,
                       !saving && s.timerWindow(t) && t - s.timers.started >= 3);
            else {
                button(22, 299, 190, 73, "Check saved times", false, !saving && s.timerWindow(t) && ready);
                button(223, 299, 276, 62, "Create local CLTIMERS copy", true, !saving && s.timerWindow(t) && ready);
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
        if (s.me.ff() && s.nav.ready())
            text(152, 127, "AIRAC   FF " + s.nav.ffCycle + "." + s.nav.revision + "   XP " + s.nav.xpCycle +
                     (s.nav.ffCycle == s.nav.xpCycle ? "   /   Peer matched" : "   /   Check cycles"),
                 s.nav.ffCycle == s.nav.xpCycle ? mint : gold, 347);
        if (s.me.checkXPNav() && s.nav.xpReady())
            text(152, 127, "XP AIRAC " + s.nav.xpCycle + "   /   Peer matched", mint, 347);
        if (s.profile.ff()) {
            label(22, 155, "Using the aircraft CDU");
            text(22, 179, "Retrieve the same briefing in both EFBs. Press REQUEST once.", dim);
            text(22, 201, "Wait for LOAD on both CDUs, then check the route before EXEC.", dim);
        } else {
            label(22, 155, "Check the route in each aircraft");
            text(22, 179, "Load the plan on each GPS or FMS if supported.", dim);
            text(22, 201, "Compare the active leg and procedure before departure.", dim);
        }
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
    void liveAction(int id) {
        const double t = now();
        if (id>=157) return engineAction(id);
        if (id == 150) { detail = 0; enginePage = mirrorOpen = false; return; }
        if (id == 151) {
            enginePage = mirrorOpen = false;
            if (page == 3 || (s.profile.ff() && (page == 2 || page == 7 ||
                    (page == 10 && groundTab == 5 && s.me.xp == 12))))
                detail = page;
            return;
        }
        if (detail != page || !detail) return;
        if (page == 3 && id == 152 && s.voiceLive(t)) {
            s.voice.confirm(t);
        } else if (page == 7 && id == 153) {
            if (watch) {
                watch = false;
                monitor.reset(s.liveFaults);
                monitorRoot.clear();
            } else {
                check(s.profile.ff() && s.live(t) && s.practice(), "Connect offline first");
                monitorRoot = ffRoot();
                watch = true;
            }
        } else if (page == 10 && groundTab == 5 && id >= 154 && id <= 156) {
            if (id == 154 && s.touch.enabled(t)) { s.touch.reset(); return; }
            check(s.touchWindow(t) && touchRefs.available(), "Park together offline with tow disabled");
            int port = ffWebPort(ffRoot()) + 3;
            if (id == 154) {
                s.touch.arm(port, t);
            } else {
                auto url = "http://127.0.0.1:" + std::to_string(port) + ffDevices[id-155].suffix;
                check(copyInvitation(url), "Cannot copy device URL");
                say("Local FF link copied / open on this computer only");
            }
        }
    }
#include "shared_fmc_panel.inc"
    void terminalFooter(double t) {
        if (s.shared.selected() >= 0) {
            button(199,410,315,SharedKeysEnd,"End shared keys / CAPT flies",true);
            return;
        }
        const bool eligible = s.canStartKeys(t);
        const char *hint = s.mirror.selected()<0 ? "Select a CDU to share keys" :
            !s.sharedFlight(t) || !s.exchangeWindow(t) ? "Park offline / CAPT flies / tow off" :
            !s.mirror.view(t) ? "Both select the same live CDU" :
            s.host ? "Allow FO keys / CAPT flies" : "Use CAPT FMC / CAPT flies";
        button(199,410,315,SharedKeysStart,hint,false,eligible);
    }
    void terminalAction(int id) {
        if (page != 2 || detail != 2 || !mirrorOpen || !s.mirrorCapable()) return;
        const double t = now();
        if (id == SharedKeysEnd) {
            s.endKeys(t);
            clearTerminal();
            boxes.clear();
            return;
        }
        if (id == SharedKeysStart) {
            if (s.canStartKeys(t) && displayedFmcUnit == s.mirror.selected() &&
                displayedFmcAt >= 0 && t >= displayedFmcAt && t-displayedFmcAt < .5) {
                s.startKeys(t);
                sharedFmcLayout = 0;
                clearTerminal();
                boxes.clear();
            }
            return;
        }
        if (s.host || s.shared.selected()<0 || sharedFmcTab(id)) return;
        if (id < SharedKeyBase || unsigned(id-SharedKeyBase)>=SharedFmc::keyCount) return;
        auto p = s.mirror.view(t);
        if (!p || displayedFmcUnit != s.shared.selected() || displayedFmcAt < 0 || t < displayedFmcAt ||
            t-displayedFmcAt >= .5 || !displayedGrant || displayedGrant != s.shared.grantId() ||
            !(displayedFmc == *p) ||
            !s.queueKey(unsigned(id-SharedKeyBase),t))
            say("CAPT page changed / verify before pressing again");
        clearTerminal();
        boxes.clear();
    }
    void displayResults(double t) {
        const auto &m = s.mirror;
        const bool live = s.live(t);
        const int mine = m.selected(), peer = m.peer(t);
        const auto *p = live ? m.view(t) : nullptr;
        bool enabled = s.shared.selected() >= 0;
        bool ready = !s.host && enabled && s.sharedFlight(t) && s.pairedKeys && s.shared.ready(t,p);
        if (p && (ready || !enabled)) {
            displayedFmc = *p;
            displayedFmcAt = t;
            displayedGrant = ready ? s.shared.grantId() : 0;
            displayedFmcUnit = mine;
        }
        if (enabled && !s.host) {
            auto hint = s.shared.status(t);
            if (ready) hint += s.shared.scratchEmpty(t) ? " / entry empty" : " / check entry";
            return sharedFmcPanel(t,p,mine,ready,hint);
        }
        const int diff = !s.host && p ? m.differences(t) : -1;
        label(22,122,s.host ? "Share my FMC results" : "Captain's FMC results",white,241);
        string state = !live ? "Link paused" : mine < 0 ? "Off" :
                       peer != mine ? "Waiting for same CDU" : !p ? "No shareable page" :
                       s.host ? "Live preview" : diff < 0 ? "Local page not compared" :
                       diff ? "Amber marks different rows" : "Visible text matches";
        if (enabled) state = s.pairedKeys ? "FO keys on / EXEC here" : "Waiting for FO keys";
        text(266,122,state,!p ? dim : diff > 0 ? gold : mint,232,PanelFont::Medium,true);
        for (int i=0;i<3;i++)
            button(22+120*i,133,111,ResultsLeft+i,string("CDU ")+"LRC"[i],mine==i,live);
        button(382,133,115,ResultsStop,"Stop",false,mine>=0);
        if (!p) {
            box(22,177,475,203,slate,10);
            label(39,209,!live ? "Reconnect or resume before selecting a CDU." :
                peer<0 ? "Both pilots choose the same CDU above." :
                peer!=mine ? string(s.host ? "FO requests CDU " : "CAPT offers CDU ")+"LRC"[peer] :
                "Open PROG, LEGS or PERF INIT on the captain's CDU.",white,444);
            text(39,246,"Shares supported navigation pages, including flight data.",dim,442);
            text(39,270,"Scratchpad, messages and unrecognized pages stay hidden.",dim,442);
            text(39,310,"Back leaves sharing on. Stop or disconnect ends it.",dim,442);
            text(39,351,"Each seat can still use its own CDU in the cockpit.",dim,442);
            return;
        }
        constexpr auto screen = rgb(0x101a27);
        constexpr Color ink[]{paper,paper,rgb(0xff82ef),rgb(0x77f5a3),rgb(0x7de8fc),rgb(0xaab7c9),rgb(0x82afff)};
        box(22,171,475,218,screen,10);
        for (int row=0;row<13;++row) {
            const int y=188+row*16;
            if (diff>0 && (diff & (1<<row))) box(32,y-9,5,9,orange,2);
            for (int col=0;col<24;++col) {
                const int i=row*24+col, x=55+col*17;
                const bool reverse=p->effects[i]==2;
                const Color fg=ink[p->colors[i]];
                if (reverse) box(x,y-12,17,15,fg);
                if (p->symbols[i]!=' ')
                    text(x,y,string(1,p->symbols[i]),reverse?screen:fg,17,
                         p->sizes[i]==2?PanelFont::Caption:PanelFont::Medium,true);
                if (p->effects[i]==1) box(x+1,y+1,15,1,fg);
            }
        }
    }
    void livePage() {
        double t = now();
        auto &a = (s.host ? s.motion : s.other).extra;
        auto &b = (s.host ? s.other : s.motion).extra;
        auto header = [&](const string &title, const string &hint) {
            label(22, 124, title, white, 476);
            text(22, 147, hint, dim, 476);
            box(22, 161, 477, 1, rule);
        };
        if (detail == 2) {
            if (mirrorOpen) return displayResults(t);
            header("Route coverage", "Compare the same CDU on both aircraft. Pages expire after 120 s.");
            for (unsigned i = 0; i < 3; ++i) {
                int y = 188 + 35*i;
                caption(22, y, string("CDU ") + "LRC"[i]);
                auto issue = a.fmc.cdu[i].difference(b.fmc.cdu[i]);
                text(94, y, s.live(t) ? a.fmc.ffStatus(b.fmc, i) : "Link paused",
                     issue.empty() ? white : gold, 402);
            }
            box(22, 278, 477, 1, rule);
            label(22, 306, s.live(t) ? a.fmc.xpStatus(b.fmc) : "XP FMS unavailable", white, 475);
            text(22, 340, "XP may use a separate plan. Check both FF routes before EXEC.", dim, 475);
            text(22, 366, "Only visited route pages are compared. Each FMC still computes locally.", dim, 475);
        } else if (detail == 3) {
            using V = VoiceCheck::State;
            auto &v = s.voice;
            header("Voice check", s.voiceLive(t) ? v.status() : "Requires CAPT Pilot and FO Observer in xPilot.");
            auto seat = [&](int x, const string &name, const V &src, const V &peer) {
                caption(x, 186, name);
                label(x, 210, src.selector(), white, 230);
                text(x, 233, "PTT  " + src.label(V::Key) + "    RX  " + src.label(V::Rx1) +
                     " / " + src.label(V::Rx2), src.test(V::Key) ? mint : dim, 230);
                text(x, 255, "Listen  " + src.label(V::Listen1) + " / " + src.label(V::Listen2), dim, 230);
                text(x, 277, "Power  " + src.label(V::Power1) + " / " + src.label(V::Power2), dim, 230);
                bool ok = src.turn && src.turn == peer.heard;
                text(x, 299, ok ? "Crew confirmed hearing you" : "No crew confirmation", ok ? mint : dim, 230);
            };
            seat(22, "CAPTAIN", s.host ? v.mine : v.other, s.host ? v.other : v.mine);
            seat(266, "FIRST OFFICER", s.host ? v.other : v.mine, s.host ? v.mine : v.other);
            button(22, 316, 220, 152, s.host ? "I heard FO" : "I heard CAPT", false,
                   s.voiceLive(t) && v.canConfirm(t));
            text(22, 372, "COM1 / COM2. RX cannot identify a speaker or confirm ATC reception.", dim, 473);
        } else if (detail == 7) {
            if (enginePage) return engineView();
            auto &f = s.liveFaults;
            header("FF indications", "Damage, caution lights and circuit breakers. Lamps may reflect tests.");
            label(22, 188, std::to_string(f.common) + " paired     CAPT on " + std::to_string(f.activeCAPT) +
                  "     FO on " + std::to_string(f.activeFO) + "     Check " + std::to_string(f.different),
                  f.different ? gold : white, 474);
            text(22, 215, f.first.empty() ? "No persistent difference detected" : f.first, f.first.empty()? dim: gold, 475);
            text(22, 239, f.last.empty() ? "Waiting for an indication to change" : f.last, dim, 475);
            box(22, 254, 477, 1, rule);
            toggle(22, 264, 474, 153, "Watch new CLCHECK saves", watch, f.peerWatching(), s.live(t) && s.practice());
            label(22, 318, f.saved(t), f.savedDifferent(t) ? gold : white, 474);
            if (s.me.xp == 12) {
                auto &sensor = sim.training.follow;
                const bool on = sim.training.options & ExtraSystems::DamageFollow;
                toggle(22, 331, 474, SensorFollow, "FF sensor damage to FO / XP effects", on, sensor.paired,
                       EngineLink::canArm(s,t));
                text(22, 382, on && !sensor.message.empty() ? sensor.message :
                     "AOA, TAT, both ice detectors. Repair XP failures manually.", on ? gold : dim, 475);
            } else {
                text(22, 345, "Both save CLCHECK in FF after enabling. Flags expire after 90 s.", dim, 475);
                text(22, 371, "Monitoring never triggers a failure or moves a breaker.", dim, 475);
            }
        } else if (detail == 10) {
            bool ready = s.touchWindow(t) && touchRefs.available();
            bool armed = s.touch.enabled(t) && ready;
            header("EFB touch link    /    Experimental", !touchRefs.available() ? "XP touch datarefs unavailable" :
                   ready ? "Open the same local FF page with the optional browser extension." :
                           "Park offline on both sides. Apply brakes and disable tow.");
            button(22, 176, 230, 155, "Copy local left EFB", false, ready);
            button(266, 176, 230, 156, "Copy local right EFB", false, ready);
            for (unsigned i = 0; i < 2; ++i) {
                const auto &d = s.touch.side[i];
                bool here = armed && d.present(t), there = armed && (s.touch.peerMask & (1u << i));
                int y = 237 + 27*i;
                caption(22, y, i ? "RIGHT" : "LEFT");
                text(90, y, !here ? "Local tab off" : !there ? "Waiting for peer" : "Both tabs active",
                     here && there ? mint : dim, 150);
                text(250, y, armed ? "Sent " + std::to_string(d.sent) + "   Last ACK " + std::to_string(d.peerAck)
                                    + "   RX " + std::to_string(d.ack) : "--", dim, 242);
            }
            button(22, 284, 218, 154, armed ? "Stop touch link" : "Arm for 60 seconds", armed, ready);
            if (armed) label(261, 304, std::to_string(int(std::ceil(s.touch.until - t))) + " seconds left", gold, 222);
            text(22, 343, "Use matching pages only. A tap can change aircraft settings.", gold, 475);
            text(22, 369, "ACK means the browser sent an event. Verify both EFBs by sight.", dim, 475);
        }
    }
    void modes() {
        auto &cap = s.host ? s.motion.deck : s.other.deck;
        auto &fo = s.host ? s.other.deck : s.motion.deck;
        size_t total = cap.modes.size() + cap.lamps.size() + AFDS::count;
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
            if (i >= cap.modes.size() + cap.lamps.size()) {
                auto k = i - cap.modes.size() - cap.lamps.size();
                int y = 186 + 22 * row;
                auto color = !s.live(now()) || !cap.afds.has(k) || !fo.afds.has(k) ? dim :
                             cap.afds.differs(k, fo.afds) ? gold : white;
                text(22, y, afdsNames[k], dim, 204);
                label(231, y, cap.afds.text(k), color, 104);
                label(338, y, fo.afds.text(k), color, 153);
                continue;
            }
            bool lamp = i >= cap.modes.size();
            size_t j = lamp ? i - cap.modes.size() : i;
            int y = 186 + 22 * row;
            auto a = lamp ? cap.lamps[j] : cap.modes[j], b = lamp ? fo.lamps[j] : fo.modes[j];
            Color color = a == unknown || b == unknown || !s.live(now()) ? dim : a == b ? white : gold;
            text(22, y, lamp ? string("MCP / ") + lampNames[j] : modeNames[j], dim, 204);
            label(231, y, lamp ? status(a, true) : cap.modeText(j), color, 104);
            label(338, y, lamp ? status(b, true) : fo.modeText(j), color, 153);
        }
        text(22, 340, "XP indications and FF lamps. Check the FMA on both PFDs.", dim, 477);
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
            if ((i == 0 && m.deck.windows[3] == 1) ||
                !m.deck.available(i) || !m.deck.targetValid(i, m.dials[i]))
                return string("--");
            char buf[20];
            snprintf(buf, sizeof buf, (i == 2 && m.deck.mach()) ? "%.3f" :
                     i == 3 && m.deck.fpa() ? "%.1f" : "%.0f", m.dials[i]);
            return string(buf);
        };
        for (int i = 0; i < 4; ++i) {
            int y = 194 + i * 25;
            auto x = val(cap, i), z = val(fo, i);
            bool read = live && cap.deck.commonUnits(i, fo.deck) && x != "--" && z != "--";
            bool same =
                read && std::abs(dialError(i, cap.dials[i], fo.dials[i])) <= cap.deck.targetTolerance(i);
            text(22, y, cap.deck.targetLabel(i), dim);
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
        for (size_t i = 0; i < AFDS::count; ++i)
            if (cap.deck.afds.has(i) && fo.deck.afds.has(i)) {
                ++shared;
                disagree += unsigned(cap.deck.afds.differs(i, fo.deck.afds));
            }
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
    void publishInstruments() {
        check(s.host && s.profile.ff(), "Captain only");
        auto &port = sim.training.webPort;
        if (port) {
            port = 0;
            say("Link sharing off. Close existing FF browser sessions separately.");
        } else {
            check(s.timerWindow(now()), "Both park with xPilot offline first");
            char file[512]{}, path[4096]{};
            XPLMGetNthAircraftModel(0, file, path);
            port = ffWebPort(fs::u8path(path).parent_path());
            say("FF links available to FO / trusted private networks only");
        }
        s.motion.extra.webPort = port;
    }
    void copyInstrument(size_t device) {
        check(s.profile.ff() && s.live(now()) && s.practice(), "Connect offline to use FF links");
        check(!s.host || hasAddress(), "Missing CAPT address");
        auto port = (s.host ? s.motion : s.other).extra.webPort;
        auto url = ffDeviceAddress(s.host ? addresses[choice] : ip, port, device);
        check(copyInvitation(url), "Cannot copy FF address");
        say(string("Copied CAPT ") + ffDevices[device].label + " / open privately in your browser");
    }
    void instrumentsPage() {
        const auto &a = s.motion.extra, &b = s.other.extra;
        double t = now();
        auto port = (s.host ? a : b).webPort;
        bool ready = s.live(t) && s.practice() && port;
        if (webList) {
            caption(22, 164, "CAPTAIN'S FF INSTRUMENTS   /   COPY A LINK", blue);
            for (int i = 0; i < int(std::size(ffDevices)); ++i)
                button(22 + (i % 3) * 161, 176 + (i / 3) * 40, 154, 130 + i,
                       ffDevices[i].label, false, ready);
            button(344, 296, 154, 120, "Back to EFB", true);
            text(22, 351, "Use a trusted LAN or encrypted VPN. FF uses HTTP.", gold, 477);
            text(22, 373, "Close the browser when done. These links control CAPT's aircraft.", dim, 477);
            return;
        }
        toggle(22, 150, 475, 102, "EFB navigation keys", a.consent & ExtraSystems::Efb,
               b.consent & ExtraSystems::Efb, s.timerWindow(t));
        auto seconds = std::max(0, int(std::ceil(s.actionUntil - t)));
        toggle(22, 185, 475, 117, "Line keys, ENT, XFR and power" +
               (seconds ? "  /  " + std::to_string(seconds) + " s" : string{}),
               a.options & ExtraSystems::Actions, b.options & ExtraSystems::Actions, s.efbReady(t));
        text(22, 238, "Match both pages first. Action keys can confirm a selection.", gold, 477);
        box(22, 253, 475, 1, rule);
        caption(22, 276, "SHARE ONE FF SCREEN IN A BROWSER", blue);
        if (s.host)
            toggle(22, 284, 475, 119, "Share CAPT instrument links", port, true, s.timerWindow(t));
        else
            text(22, 305, ready ? "CAPT has shared instrument links." : "Waiting for CAPT to share links.",
                 ready ? mint : dim);
        button(22, 326, 154, 130, "Copy left EFB", false, ready);
        button(183, 326, 154, 131, "Copy right EFB", false, ready);
        button(344, 326, 154, 120, "All devices", false, ready);
        text(22, 378, "Browser inputs act on CAPT only. Keep passwords off shared screens.", dim, 477);
    }
    void gaugesPage() {
        auto &cap = (s.host ? s.motion : s.other).extra.readings;
        auto &fo = (s.host ? s.other : s.motion).extra.readings;
        const auto &checkup = sim.readingMonitor;
        constexpr int rows = 6, pages = int(SystemReadings::count / rows);
        groundList = std::clamp(groundList, 0, pages - 1);
        string group = systemReadingGroups[size_t(groundList) * rows / SystemReadings::groupSize];
        caption(22, 165, "XP   /   " + group, blue, 215);
        caption(231, 165, "CAPT");
        caption(369, 165, "FO");
        for (int row = 0; row < rows; ++row) {
            size_t i = size_t(groundList * rows + row);
            int y = 189 + 24 * row;
            bool diff = checkup.differs(i);
            if (diff)
                box(14, y - 15, 4, 17, orange, 2);
            text(22, y, systemReadingSpecs[i].label, diff ? gold : white, 201);
            text(231, y, cap.text(i), diff ? gold : cap.has(i) ? white : dim, 132);
            text(369, y, fo.text(i), diff ? gold : fo.has(i) ? white : dim, 129);
        }
        box(22, 324, 475, 1, rule);
        button(22, 343, 82, 108, "Previous", false, groundList > 0);
        text(109, 363, std::to_string(groundList + 1) + " / " + std::to_string(pages), dim, 63,
             PanelFont::Caption, true);
        button(178, 343, 68, 109, "Next", false, groundList + 1 < pages);
        button(262, 343, 235, 121, std::to_string(checkup.common) + " paired   /   " +
               std::to_string(checkup.different) + (checkup.different == 1 ? " difference" : " differences"),
               false, checkup.different > 0);
    }
    void rampPage() {
        auto &mine = s.motion.extra, &other = s.other.extra;
        const auto &cap = s.host ? mine : other, &fo = s.host ? other : mine;
        double t = now();
        bool parked = s.timerWindow(t);
        constexpr const char *names[] = {"Pushback", "Jetways", "Animation", "Systems", "Gauges", "EFB"};
        constexpr int widths[] = {88, 78, 91, 77, 76, 51};
        for (int i = 0, x = 21; i < 6; ++i) {
            button(x, 108, widths[i], i < 4 ? 97 + i : 111 + i - 4, names[i], groundTab == i);
            x += widths[i] + 4;
        }
        if (groundTab == 4) return gaugesPage();
        if (groundTab == 5) return instrumentsPage();
        auto option = [&](int y, int id, const string &name, uint8_t flag, bool ok) {
            toggle(22, y, 475, id, name, sim.training.consent & flag, other.consent & flag, ok);
        };
        auto seats = [&](const string &a, const string &b) {
            caption(22, 166, "CAPTAIN");
            caption(267, 166, "FIRST OFFICER");
            label(22, 188, a, white, 231);
            label(267, 188, b, white, 231);
            box(22, 201, 475, 1, rule);
        };
        if (groundTab == 0) {
            auto state = [](const TugState &v) {
                return Pushback::status(v) + (v.tug ? string("  /  ") + tugModels[v.tug] : "");
            };
            seats(state(cap.bp), state(fo.bp));
            option(210, 101, "Link BetterPushback", ExtraSystems::Tow, parked && Pushback::eligible(s));
            string hint = !s.practice() ? "Disconnect xPilot on both sides to link tugs." :
                          !cap.bp.compatible(fo.bp) || s.me.xp != s.peer.xp ? "Check XP, BP versions, datarefs and tug libraries." :
                          s.pf.fo ? "Captain must take control before pushback." :
                          !sim.bp.message.empty() && (sim.training.consent & ExtraSystems::Tow) ?
                              sim.bp.message :
                          cap.bridge.busy() || fo.bridge.busy() ? "Wait for both jetways to retract." :
                          cap.blockedForTow() || fo.blockedForTow() ? "Check doors, chocks and services under Animation." :
                          !parked ? "Set both parking brakes first." :
                          "Both opt in. Wait for FO Ready before starting.";
            text(22, 261, hint, fo.bp.has(TugState::Armed) ? mint : gold, 476);
            text(22, 284, "Only CAPT plans and starts BP. Leave the FF tug parked.", dim, 476);
            box(22, 301, 475, 1, rule);
            option(310, 52, "GPU and chock changes", ExtraSystems::Ground, parked);
            toggle(22, 348, 475, 118, "XP door changes / CAPT to FO", mine.options & ExtraSystems::Doors,
                   other.options & ExtraSystems::Doors, DoorSync::safe(s, t));
            return;
        }
        if (groundTab == 1) {
            auto state = [](const BridgeState &b) {
                string out = b.label();
                for (int i = 0; i < 5; ++i)
                    if (b.doors & (1u << i))
                        out += "  D" + std::to_string(i + 1);
                return out;
            };
            seats(state(cap.bridge), state(fo.bridge));
            bool eligible = Jetways::parked(s, t);
            auto &j = sim.jetways;
            toggle(22, 208, 475, 103, "Link openSAM jetways", j.enabled, other.bridge.consent, eligible);
            toggle(22, 242, 475, 104, "Auto dock once", j.automatic, other.bridge.automatic, eligible && j.enabled);
            button(22, 285, 147, 105, "Dock / CAPT", false, s.host && j.available(s, t, true));
            button(181, 285, 147, 106, "Undock / CAPT", false, s.host && j.available(s, t, false));
            button(340, 285, 157, 107, "Find DGS here", false,
                   s.me.xp == 12 && s.motion.ground && XPLMFindCommand("openSAM/activate"));
            text(22, 342, !s.practice() ? "Jetways are view only while xPilot is online." :
                 s.me.xp != 12 || s.peer.xp != 12 ? "Managed jetways require XP12 and openSAM on both seats." :
                 !j.message.empty() ? j.message :
                 j.enabled && !other.bridge.consent ? "Waiting for the other seat." :
                 !Jetways::safeToDock(s) ? "Stop engines and clear stairs before docking." :
                 "Park, brakes set, beacon off. Wait for Ready on both sides.", dim, 475);
            text(22, 367, "DGS guides parking. It does not drive the aircraft.", dim, 475);
            return;
        }
        const bool animation = groundTab == 2;
        const int n = animation ? int(Ramp::count) : int(Overhead::count + Damage::count + Cautions::count);
        const int per = 6;
        const int pages = (n + per - 1) / per;
        groundList = std::clamp(groundList, 0, pages - 1);
        caption(22, 165, animation ? "NATIVE POSITION" : "INDICATION");
        caption(252, 165, "CAPT");
        caption(387, 165, "FO");
        for (int row = 0; row < per; ++row) {
            size_t i = size_t(groundList * per + row);
            if (i >= size_t(n))
                break;
            int y = 189 + 24 * row;
            auto signal = [&](const auto &a, const auto &b, const char *name, size_t k) {
                bool percent = animation && k >= 5 && !(k >= 18 && k <= 21) && k != 26 &&
                               !(k >= 29 && k <= 34) && (k < 44 || k >= 46);
                auto v = cap.positions.at(percent ? k : 0), u = fo.positions.at(percent ? k : 0);
                bool diff = a.has(k) && b.has(k) && (a.on(k) != b.on(k) ||
                            (percent && v <= 100 && u <= 100 && std::abs(int(v) - u) > 5));
                if (diff)
                    box(14, y - 15, 4, 17, orange, 2);
                text(22, y, name, diff ? gold : white, 221);
                auto item = [&](int x, const auto &side, uint8_t val) {
                    if (percent && val <= 100) {
                        box(x, y - 8, 64, 5, slate, 2);
                        if (val)
                            box(x, y - 8, std::max(2, int(val) * 64 / 100), 5, diff ? orange : blue, 2);
                        caption(x + 71, y - 1, std::to_string(val) + "%", dim, 45);
                    } else
                        text(x, y, !side.has(k) ? "--" : side.on(k) ? "On" : "Off",
                             diff ? gold : side.on(k) ? blue : dim, 84);
                };
                item(252, a, v);
                item(387, b, u);
            };
            if (animation)
                signal(cap.ramp, fo.ramp, groundLabels[i], i);
            else if (i < Overhead::count)
                signal(cap.overhead, fo.overhead, overheadNames[i], i);
            else if ((i -= Overhead::count) < Damage::count)
                signal(cap.damage, fo.damage, damageNames[i], i);
            else {
                i -= Damage::count;
                signal(cap.cautions, fo.cautions, cautionNames[i], i);
            }
        }
        box(22, 324, 475, 1, rule);
        button(22, 343, 82, 108, "Previous", false, groundList > 0);
        text(110, 363, std::to_string(groundList + 1) + " / " + std::to_string(pages), dim, 63,
             PanelFont::Caption, true);
        button(178, 343, 68, 109, "Next", false, groundList + 1 < pages);
        if (animation)
            toggle(265, 343, 232, 110, "FO visuals (" + std::to_string(fo.availableMeshes(cap)) + ")",
                   sim.training.consent & ExtraSystems::Visual, other.consent & ExtraSystems::Visual,
                   parked && fo.availableMeshes(cap) && !fo.tugBusy() && !cap.tugBusy());
        else
            toggle(255, 343, 242, 122, "Guarded inputs", mine.options & ExtraSystems::Guarded,
                   other.options & ExtraSystems::Guarded, parked);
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
        if (page == 10)
            return rampPage();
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
        ox=oy=0;
        font.prepare();
        int bottom,right;
        XPLMGetWindowGeometry(banner,&left,&top,&right,&bottom);
        const double time=now();
        auto n=s.active?attention(time,true):Notice{};
        bool priority=s.active && (!s.live(time) || s.handingOver() || s.pf.requestedUntil>time ||
            s.radio.held || s.radio.remoteKeyed || !s.drillCue(time).empty());
        box(0,0,385,34,bg,9);
        if (!s.active || (time<until && !priority && !error.empty())) {
            box(0,0,4,34,mint);
            text(12,22,time>=until || error.empty()?"CrewLink 777   /   Click to reopen":error,white,360);
            return;
        }
        const bool monitoring=s.live(time) && !s.flying();
        box(0,0,4,34,n.warning?orange:mint);
        text(13,22,!s.live(time)?"CHECK":s.handingOver()?"PENDING":s.pf.fo?"PF   FO":"PF   CAPT",
             s.live(time)?mint:gold,85);
        text(105,22,n.text.empty()?"Open crew panel":n.text,n.warning?gold:white,monitoring?226:270);
        if (monitoring) yoke(s.other.stick[1],s.other.stick[0]);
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
        if (n == 10) {
            outline(0, 5, 13, 9, 2);
            outline(10, 8, 9, 6, 2);
            box(x + 3, y + 13, 4, 4, c, 2);
            box(x + 12, y + 13, 4, 4, c, 2);
            return;
        }
        if (n == 11) {
            outline(0,0,18,18,9);
            for(int j=0;j<6;++j) {
                double a=j*3.14159265/3;
                stroke(9,9,9+int(std::round(6*std::cos(a))),9+int(std::round(6*std::sin(a))));
            }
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
    void toolsTray() {
        caption(8,255,"TOOLS");
        text(85,255,"0.17.0 ALPHA 1",dim,160,PanelFont::Caption);
        button(392,235,122,92,bugs.active()?"Recording":"Bug log",bugs.active());
        int n=0;
        auto item=[&](int icon,int id,const string &name) {
            int x=6+172*(n%3), y=276+43*(n/3);
            ++n;
            box(x,y,164,36,rule,9);
            box(x+1,y+1,162,34,paper,8);
            symbol(x+10,y+9,icon,blue,paper);
            text(x+35,y+23,name,white,125,PanelFont::Medium);
            hit(x,y,164,36,id);
        };
        bool ff=s.profile.ff();
        if (ff) item(10,96,"Ground ops");
        item(9,49,"Flight plan");
        item(4,44,"Weight & fuel");
        item(1,41,ff?"Autopilot":"Controls");
        if (ff) item(2,42,"CDU");
        item(3,43,"VATSIM");
        if (ff) {
            if (s.me.xp==12) item(11,167,"Engine link");
            item(7,47,"FF situations");
            item(8,48,"Breakers");
        }
        item(6,46,"X-Plane");
        item(5,ff?45:42,"Shared controls");
        item(0,168,"Activity");
    }
    void overview(double t) {
        const int footer=panelHeight()-48;
        card(5,86,512,139);
        bool live=s.live(t);
        box(22,105,45,45,live?softBlue:slate,12);
        planeMark(28,111,33,live?blue:dim);
        const char *pf=s.handingOver()?"Handing over":!live?"Sync suspended":
                       s.pf.fo?"First Officer flying":"Captain flying";
        text(81,124,pf,white,237,PanelFont::Title);
        string sub= !live ? "Check your simulator" : towing() ? "Captain controls pushback" :
                    s.handingOver()?"Captain still has control":
                    s.flying()?"You have control":"You are monitoring";
        text(81,147,sub,dim,237);
        transferButton(326,112,171,t);
        box(22,166,475,1,rule);
        const auto notice=attention(t);
        displayedReview=notice.destination;
        bool review=displayedReview!=Review::None;
        const auto age=s.history.empty()?60.:std::max(0.,t-s.history.front().when);
        if (notice.text.empty() && age<60) {
            caption(22,201,"LAST",dim,50);
            text(76,201,s.history.front().message,white,342);
            text(426,201,std::to_string(int(age))+" s ago",dim,73);
        } else {
            const bool idle=notice.text.empty();
            box(23,192,8,8,notice.warning?orange:idle?muted:blue,4);
            if (idle) {
                auto inputs=std::count(s.common.begin(),s.common.end(),char(1));
                text(42,201,inputs?std::to_string(inputs)+" shared inputs available":"Checking shared inputs",dim,454);
            } else text(42,201,notice.text,notice.warning?gold:white,review?345:455);
        }
        if (review) button(397,181,100,169,"Review");
        if (toolsOpen) {
            toolsTray();
            button(8,footer,286,166,"Hide tools");
        } else {
            button(8,footer,137,166,"Tools");
            button(155,footer,139,15,"Disconnect");
        }
        button(304,footer,210,23,"Back to cockpit",true);
    }
    void header(double t) {
        int h=panelHeight();
        box(0,0,W,h,muted,17);
        box(1,1,W-2,h-2,bg,16);
        Color dots[]={rgb(0xff6058),rgb(0xffbc30),rgb(0x28c840)};
        for(int i=0;i<3;++i) {
            int x=18+21*i;
            box(x,19,13,13,dots[i],7);
            hit(x-3,16,19,19,80+i);
        }
        const bool ff=s.profile.ff(), connected=s.live(t);
        const char *titles[]={"CrewLink 777",ff?"Autopilot":"Controls",ff?"CDU":"Shared controls",
            "VATSIM","Weight & fuel","Shared controls","X-Plane training","FF situations",
            "Circuit breakers","Flight plan","Ground ops","Activity"};
        string title=bugPage?"Bug recorder":s.active && page==7 && detail==7 && enginePage?"Engine link":
                     s.active?titles[page]:"CrewLink 777";
        text(105,33,title,white,342,PanelFont::Title,true);
        Color statusColor=connected?mint:!s.wire.open() && !s.active?dim:gold;
        string state=connected?"Connected":s.active?(s.motion.paused||s.other.paused?"Paused":"Link stale"):
                     s.wire.open()?"Pairing":"Offline";
        box(W-127,12,108,28,connected?softGreen:slate,14);
        box(W-115,22,8,8,statusColor,4);
        text(W-100,31,state,statusColor,78,PanelFont::Medium);
        if (bugs.active()) {
            box(91,18,47,17,softBlue,8);
            box(96,23,7,7,coral,4);
            caption(106,30,"REC",blue,31);
        }
        ox=15;
        if (bugPage) text(7,69,"Local only. No screen or voice recording.",dim,506);
        else if (s.active) {
            char meta[128]{};
            snprintf(meta,sizeof meta,"%s    /    %s    /    XP %d    /    %d ms RTT",
                     s.host?"Captain":"First Officer",s.me.model.c_str(),s.me.xp,int(s.clock.rtt*1000));
            if (s.profile.generic()) {
                text(7,69,meta,dim,386);
                text(397,69,"Generic",blue,118,PanelFont::Medium,true);
            } else text(7,69,meta,dim,page?500:381);
            if (!page && ff) {
                text(403,69,"Seat view",blue,112,PanelFont::Medium,true);
                hit(403,49,112,29,22);
            }
        } else {
            text(7,69,info,dim,391);
            text(397,69,"Bug log",blue,118,PanelFont::Medium,true);
            hit(397,48,118,31,92);
        }
    }
    void draw() {
        int b,r;
        XPLMGetWindowGeometry(win,&left,&top,&r,&b);
        ox=oy=0;
        boxes.clear();
        displayedReview=Review::None;
        clearTerminal();
        font.prepare();
        const double t=now();
        const bool ff=s.profile.ff();
        header(t);
        if (bugPage) drawBugs();
        else if (!s.active) lobby();
        else if (!page) overview(t);
        else {
            card(5, 93, 512, 305);
            if (detail && detail != page) detail = 0;
            if (detail)
                livePage();
            else if (page == 11)
                flight();
            else if (page == 4)
                weight();
            else if (page == 3)
                radios();
            else if (page == 9)
                routes();
            else
                pad();
            if (detail) {
                button(8, 410, 180, 150, "Back");
                if (detail==2 && mirrorOpen)
                    terminalFooter(t);
                else if (detail==7 && s.me.xp==12)
                    button(199,410,315,enginePage?165:157,enginePage?"Live indications":"Engine link");
                else
                    text(203, 430, "Monitoring stops on disconnect.", dim, 306);
            } else if (page == 11) {
                toggle(8, 410, 218, 67, "Pin activity strip", showFeed, true, true);
                button(232, 410, 111, 92, "Bug log", bugs.active());
                if (ff)
                    button(350, 410, 164, 22, "Move to my seat");
            } else if (page == 3) {
                toggle(8, 410, 298, 68, "Share xPilot callsign", s.shareCallsign, true, true);
                button(317, 410, 197, 151, "Voice check");
            } else if (page == 2 && ff) {
                button(8, 410, 190, 151, "Route coverage");
                if (s.mirrorCapable()) {
                    int selected = s.mirror.selected();
                    string name = selected < 0 ? "Live FMC results" :
                        string(s.host ? "Sharing CDU " : "Viewing CAPT CDU ") + "LRC"[selected];
                    if (s.shared.selected()>=0) name = string("Shared CAPT FMC / CDU ")+"LRC"[s.shared.selected()];
                    button(210,410,304,ResultsOpen,name,selected >= 0);
                } else
                    text(214, 430, "Review the pages seen on each CDU.", dim, 300);
            } else if (page == 7 && ff) {
                button(8, 410, 190, 151, "Live indications");
                if (s.me.xp==12)
                    button(210,410,304,157,"Engine link",s.motion.extra.engines.armed);
                else
                    text(214, 430, "Compare FF signals and saved flags.", dim, 300);
            } else if (page == 10 && groundTab == 5 && ff && s.me.xp == 12) {
                button(8, 410, 190, 151, "EFB touch link");
                text(214, 430, "Optional local browser extension.", dim, 300);
            } else if (page == 5 || (!ff && page == 2)) {
                button(8, 410, 240, 69, "Write report to Log.txt");
                button(256, 410, 258, 92, "Bug recorder", bugs.active());
            } else if (page == 1 && ff) {
                text(8, 430, "To enable Auto align, park both aircraft and disconnect xPilot.", dim, 509);
            } else if (page == 10) {
                const char *notes[]{"Clear both ramps by sight. Missing data cannot confirm clearance.",
                    "Keep the beacon on for arrival guidance. Shut it off to dock.",
                    "FO visuals move service meshes only. Native positions stay visible here.",
                    "Guarded inputs need both covers open. Keep xPilot offline.",
                    "XP gauges can differ from FF. Select the count to find a mismatch.",
                    "FF links use HTTP outside CrewLink. Use a trusted LAN or VPN."};
                string hint = notes[groundTab];
                if (groundTab == 0 && !sim.training.doors.message.empty())
                    hint = sim.training.doors.message;
                if (groundTab == 2 && s.me.xp == 12)
                    hint = std::to_string(DoorSync::candidates(s)) +
                           " XP door slots. Confirm actual FF doors in both columns.";
                text(8, 430, hint, dim, 506);
            } else if (page == 7 || page == 6 || page == 8) {
                text(8, 430,
                     !s.practice() ? "Disconnect xPilot on both sides for training."
                     : page == 7 && sharedState
                         ? "Each FMC continues to run independently after loading."
                     : page == 7 ? "FF training is separate from X-Plane failures."
                                 : "Only enable training options you both want to use.",
                     dim, 504);
            } else
                text(8, 430, "You can close this panel and use the 3D cockpit.", dim, 502);
            box(6,452,510,1,rule);
            button(8,466,143,40,"Home");
            button(162,466,142,166,"Tools");
            button(315,466,199,23,"Back to cockpit",true);
        }
        if (t<until && !error.empty()) {
            int width=(!bugPage && !page && (!s.active || ff))?390:514;
            box(4,48,width,33,softBlue,8);
            text(13,69,error,blue,width-18,PanelFont::Medium);
        }
        ox=oy=0;
    }
    void click(int id) {
        handleClick(id);
        fitPanel();
    }
    void handleClick(int id) {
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
            int h=panelHeight();
            int x = l + std::max(0, (r - l - W) / 2), y = t - std::max(0, (t - b - h) / 2);
            XPLMSetWindowGeometry(win, x, y, x + W, y - h);
            return;
        }
        if (id == 92 || id == 95) {
            select(0);
            navigate();
            bugPage = id == 92;
            until = 0;
            return;
        }
        if (bugPage && (id == 93 || id == 94)) {
            if (id == 93) toggleBugLog();
            else markBug();
            return;
        }
        if ((s.wire.open() || s.active) && id < 15)
            return;
        if (!s.active && id > 15)
            return;
        if (id==166) { navigate(0,page || !toolsOpen); return; }
        if (id==167 && s.profile.ff() && s.me.xp==12) {
            navigate(7);
            engineAction(157);
            return;
        }
        if (id==168) { navigate(11); return; }
        if (id==169) { reviewNotice(now()); return; }
        if (id >= SharedKeysStart && id < SharedKeyBase + int(SharedFmc::keyCount)) {
            terminalAction(id);
            return;
        }
        if (id >= ResultsOpen && id <= SensorFollow) {
            if (id == SensorFollow) {
                if (page == 7 && detail == 7 && !enginePage && s.profile.ff() && s.me.xp == 12)
                    sim.training.toggleDamage(s, now());
            } else if (page == 2 && s.mirrorCapable()) {
                if (id == ResultsOpen && !detail) {
                    detail = 2;
                    mirrorOpen = true;
                } else if (id != ResultsOpen && detail == 2 && mirrorOpen && (id == ResultsStop || s.live(now()))) {
                    int unit = id == ResultsStop ? -1 : id - ResultsLeft;
                    if (s.shared.selected() >= 0 && unit != s.shared.selected()) s.endKeys(now());
                    s.mirror.select(unit);
                    clearTerminal();
                    boxes.clear();
                }
            }
            return;
        }
        if (id >= 150 && id <= 165) {
            liveAction(id);
            return;
        }
        if (id == 1 || id == 2) {
            select(id);
            return;
        }
        if (id == 14 && !captain) {
            // Return and the panel button must obey the same preflight checks.
            // Avoid binding aircraft controls on an incomplete manual attempt.
            if (!manual)
                return;
            try {
                address(ip);
            } catch (const std::exception &e) {
                select(1);
                say(e.what());
                return;
            }
            if (!validCode(code)) {
                select(2);
                say("Enter the 32-character pairing code");
                return;
            }
        }
        select(0);
        if (id == 3) {
            check(captain && hasAddress(), "Choose a private IPv4");
            connect();
            inviteCopied = copyInvitation(invitation(addresses[choice], code));
            if (inviteCopied)
                wipe(code);
            else
                say("Clipboard unavailable. Send the code privately.");
        } else if (id == 4) {
            joinClipboard();
        } else if (id == 5) {
            manual = !manual;
            if (manual)
                select(1);
            else
                wipe(code);
        } else if (id == 10 || id == 11) {
            manual = false;
            wipe(code);
            captain = id == 10;
            status();
        } else if (id == 12 && !addresses.empty())
            choice = hasAddress() ? (choice + 1) % addresses.size() : 0;
        else if (id == 13)
            status();
        else if (id == 14)
            connect();
        else if (id == 15)
            disconnect(s.active ? "Disconnected / local control" : "Pairing cancelled");
        else if (id == 20) {
            auto t=now();
            if (canTransfer(t)) s.control(t);
        }
        else if (id == 22) {
            check(s.profile.ff(), "Use the aircraft's own 3D view controls");
            Ref head("sim/graphics/view/pilots_head_x");
            check(head.writable && !Ref("sim/graphics/view/view_is_external").get(),
                  "Select a 3D cockpit view first");
            head.set(captain ? -.54 : .57);
        } else if (id >= 30 && id <= 32)
            cdu = id - 30;
        else if (id >= 40 && id <= 49)
            navigate(id - 40);
        else if (id == 96 && s.profile.ff())
            navigate(10);
        else if (page == 10 && (id == 111 || id == 112)) {
            groundTab = id - 107;
            groundList = 0;
            webList = false;
        } else if (page == 10 && groundTab == 5 && id == 119)
            publishInstruments();
        else if (page == 10 && groundTab == 5 && id == 120)
            webList = !webList;
        else if (page == 10 && groundTab == 5 && id >= 130 && id <= 140)
            copyInstrument(size_t(id - 130));
        else if (page == 10 && groundTab == 4 && id == 121) {
            for (int i = 1; i <= int(SystemReadings::count); ++i) {
                int target = (groundList * 6 + 5 + i) % int(SystemReadings::count);
                if (sim.readingMonitor.differs(size_t(target))) {
                    groundList = target / 6;
                    break;
                }
            }
        } else if (page == 10 && (id == 117 || id == 118 || id == 122))
            sim.training.option(s, id == 117 ? ExtraSystems::Actions : id == 118 ? ExtraSystems::Doors :
                                ExtraSystems::Guarded, now());
        else if (id == 116 && page == 8)
            sim.training.option(s, ExtraSystems::ReverseCB, now());
        else if (id == 115 && page == 8)
            sim.training.cb.confirmReset(s, shownBreaker, now());
        else if (page == 10 && id >= 97 && id <= 110) {
            if (id <= 100) {
                groundTab = id - 97;
                groundList = 0;
            } else if (id == 101 || id == 102 || id == 110) {
                sim.training.toggle(s, id == 101 ? ExtraSystems::Tow :
                                    id == 102 ? ExtraSystems::Efb : ExtraSystems::Visual, now());
                if (id == 101 && !(sim.training.consent & ExtraSystems::Tow))
                    sim.bp.cancel();
            } else if (id == 103 || id == 104)
                sim.jetways.toggle(s, now(), id == 104);
            else if ((id == 105 || id == 106) && s.host)
                sim.jetways.issue(s, now(), id == 105);
            else if (id == 107 && s.me.xp == 12 && s.motion.ground) {
                auto cmd = XPLMFindCommand("openSAM/activate");
                check(cmd, "openSAM arrival mode is unavailable");
                XPLMCommandOnce(cmd);
                say("Local DGS search / beacon on");
            } else if (id == 108 || id == 109)
                groundList += id == 108 ? -1 : 1;
        }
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
        else if (id == 60 || id == 61 || id == 83) {
            timing = id == 61;
            sharedState = id == 83;
        } else if ((id >= 84 && id <= 91) || id == 170 || id == 171)
            stateAction(id);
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
                 size_t(modePage + 1) * 7 < std::size(modePaths) + std::size(lampNames) + AFDS::count)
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
        if (cmd == a->keys[5]) {
            if (down)
                a->markBug();
        } else if (cmd == a->keys[4]) {
            if (down)
                a->disconnect("Disconnected / local control");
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
            int h=a->panelHeight();
            int y0 = std::clamp(y + a->dragY, std::min(t, b + h), t);
            XPLMSetWindowGeometry(a->win, x0, y0, x0 + W, y0 - h);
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
        a->bugs.issue(!a->s.active ? BugLog::Issue::Pairing : BugLog::Issue::Operation, now());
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
        if (id == 21) {
            a->click(92);
            a->show();
            return;
        }
        if (id == 22) {
            a->markBug();
            return;
        }
        if (!id || id==24) {
            a->navigate(0,id==24 && a->s.active);
            a->show();
            return;
        }
        if (id == 2) {
            a->checkTail();
            a->menuItems();
            return;
        }
        if (id >= 10 && id <= 13) {
            try {
                a->routeMenu(id);
            } catch (const fs::filesystem_error &) {
                a->bugs.issue(BugLog::Issue::Plan, now());
                a->say("Check local Output/FMS plans access");
            }
            return;
        }
        if (id == 14) {
            check(a->s.active, "Connect first");
            a->navigate(a->s.profile.ff() ? 5 : 2);
            a->show();
            return;
        }
        if (id == 18 || id == 19 || id == 20 || id == 23) {
            check(a->s.active && a->s.profile.ff(), "Connect both FF777 seats first");
            a->navigate(id == 23 ? 10 : id == 19 ? 8 : 7);
            a->sharedState = id == 20;
            a->timing = false;
            a->show();
            return;
        }
        if (id == 16) {
            check(a->s.active, "Connect first");
            a->navigate(6);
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
            a->navigate(4);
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
            return;
        }
        if (id == 6) {
            a->showFeed = !a->showFeed;
            a->say(a->showFeed ? "Activity strip pinned" : "Activity strip hides when idle");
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
            a->joinClipboard();
            XPLMSetWindowIsVisible(a->win, 0);
            a->say("Joining Captain...");
        } else if (id >= 100 && id - 100 < a->menuIPs.size()) {
            a->addresses = a->menuIPs;
            a->choice = id - 100;
            a->captain = true;
            a->connect();
            if (!copyInvitation(invitation(a->addresses[a->choice], a->code))) {
                a->disconnect("Cannot copy invite");
                return;
            }
            wipe(a->code);
            XPLMSetWindowIsVisible(a->win, 0);
            a->inviteCopied = true;
            a->say("Invite copied / send privately to FO");
        }
    } catch (const std::exception &e) {
        auto id = reinterpret_cast<uintptr_t>(arg);
        a->bugs.issue(id >= 10 && id <= 13 ? BugLog::Issue::Plan :
                      !a->s.active ? BugLog::Issue::Pairing : BugLog::Issue::Operation, now());
        a->say(e.what());
    }
}
// The SDK does not call XPluginStop after a rejected XPluginStart. Release
// only the resources created so far, while the application object is still alive.
void destroyResources() {
    if (!a)
        return;
    a->touchRefs.stop();
    if (a->visualLoop)
        XPLMDestroyFlightLoop(a->visualLoop);
    if (a->menu)
        XPLMDestroyMenu(a->menu);
    if (a->item >= 0)
        XPLMRemoveMenuItem(XPLMFindPluginsMenu(), a->item);
    if (a->banner)
        XPLMDestroyWindow(a->banner);
    if (a->win)
        XPLMDestroyWindow(a->win);
    a.reset();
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
        w.bottom = w.top - LobbyH;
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
        XPLMSetWindowResizingLimits(a->win, W, HomeH, W, H);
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
                a->disconnect();
                XPLMDebugString("[CrewLink 777] Activity strip unavailable\n");
            }
        };
        w.handleMouseClickFunc = [](XPLMWindowID, int, int, XPLMMouseStatus state, void *) {
            if (state == xplm_MouseDown) {
                a->navigate();
                a->show();
            }
            return 1;
        };
        a->banner = XPLMCreateWindowEx(&w);
        crew::check(a->banner != nullptr, "Activity strip creation failed");
        a->item = XPLMAppendMenuItem(XPLMFindPluginsMenu(), "CrewLink 777", nullptr, 1);
        crew::check(a->item >= 0, "Plugin menu item creation failed");
        a->menu = XPLMCreateMenu("CrewLink 777", XPLMFindPluginsMenu(), a->item, menu, nullptr);
        crew::check(a->menu != nullptr, "Crew menu creation failed");
        a->checkTail();
        a->menuItems();
        a->keys = {
            XPLMCreateCommand("crewlink777/radio_ptt", "CrewLink 777: Radio PTT (hold)"),
            XPLMCreateCommand("crewlink777/captain_priority_ptt",
                              "CrewLink 777: Captain priority PTT (hold)"),
            XPLMCreateCommand("crewlink777/captain_takeover", "CrewLink 777: Captain take control"),
            XPLMCreateCommand("crewlink777/handoff", "CrewLink 777: Request, give or return control"),
            XPLMCreateCommand("crewlink777/disconnect", "CrewLink 777: Disconnect and resume local control"),
            XPLMCreateCommand("crewlink777/mark_bug", "CrewLink 777: Mark bug now")};
        for (auto cmd : a->keys)
            crew::check(cmd != nullptr, "Crew command creation failed");
        XPLMCreateFlightLoop_t vis{};
        vis.structSize = sizeof vis;
        vis.phase = xplm_FlightLoop_Phase_AfterFlightModel;
        vis.callbackFunc = [](float, float, int, void *) -> float {
            if (a && a->s.active)
                a->sim.afterFlightModel(now());
            return -1;
        };
        a->visualLoop = XPLMCreateFlightLoop(&vis);
        crew::check(a->visualLoop != nullptr, "Yoke flight loop creation failed");
        a->touchRefs.start(a->s);
        // Register only after all fallible allocations have succeeded.
        for (auto cmd : a->keys)
            XPLMRegisterCommandHandler(cmd, handleCrewKey, 1, nullptr);
        XPLMScheduleFlightLoop(a->visualLoop, -1, 1);
        XPLMRegisterFlightLoopCallback(loop, -1, nullptr);
        return 1;
    } catch (const std::exception &e) {
        XPLMDebugString("[CrewLink 777] Startup failed / ");
        XPLMDebugString(e.what());
        XPLMDebugString("\n");
    } catch (...) {
        XPLMDebugString("[CrewLink 777] Startup failed\n");
    }
    destroyResources();
    crew::stopNetwork();
    return 0;
}
PLUGIN_API int XPluginEnable() {
    return 1;
}
PLUGIN_API void XPluginDisable() {
    if (a) {
        a->disconnect();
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
    XPluginDisable();
    destroyResources();
    crew::stopNetwork();
}
PLUGIN_API void XPluginReceiveMessage(XPLMPluginID from, int msg, void *param) {
    if (a && from == XPLM_PLUGIN_XPLANE &&
        (((msg == XPLM_MSG_PLANE_LOADED || msg == XPLM_MSG_PLANE_UNLOADED) && !param) ||
         msg == XPLM_MSG_PLANE_CRASHED)) {
        a->disconnect(a->s.wire.open() || a->s.active ? "Aircraft changed / pair again" : "");
        a->info = "Aircraft changed / refresh before pairing";
        if (msg == XPLM_MSG_PLANE_LOADED && XPLMGetWindowIsVisible(a->win))
            a->status();
    }
}
