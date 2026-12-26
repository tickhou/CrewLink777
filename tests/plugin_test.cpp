// A fake XPLM for callback and read/write tests. No X-Plane process or FF code is used.
#include "../src/plugin.cpp"
#include <cassert>
#include <iostream>

struct FakeRef {
    int type = xplmType_Float;
    double v = 0;
    std::string bytes;
    std::array<float, 4> vec{};
};
struct FakeCommand {
    void *context = nullptr;
    XPLMCommandCallback_f call = nullptr;
    int pressed = 0, released = 0;
};
std::map<string, FakeRef> data;
std::map<string, FakeCommand> cmds;
std::array<XPLMCreateWindow_t, 2> windows;
int windowCount = 0, loops = 0, draws = 0, registered = 0;
XPLMDataRef XPLMFindDataRef(const char *name) {
    auto it = data.find(name);
    return it == data.end() ? nullptr : (XPLMDataRef)&it->second;
}
FakeRef &get(XPLMDataRef ref) {
    assert(ref);
    return *reinterpret_cast<FakeRef *>(ref);
}
XPLMDataTypeID XPLMGetDataRefTypes(XPLMDataRef r) {
    return get(r).type;
}
int XPLMCanWriteDataRef(XPLMDataRef) {
    return 1;
}
int XPLMGetDatai(XPLMDataRef r) {
    return int(get(r).v);
}
float XPLMGetDataf(XPLMDataRef r) {
    return float(get(r).v);
}
double XPLMGetDatad(XPLMDataRef r) {
    return get(r).v;
}
void XPLMSetDatai(XPLMDataRef r, int v) {
    get(r).v = v;
}
void XPLMSetDataf(XPLMDataRef r, float v) {
    get(r).v = v;
}
void XPLMSetDatad(XPLMDataRef r, double v) {
    get(r).v = v;
}
int XPLMGetDatab(XPLMDataRef r, void *buf, int, int n) {
    auto &str = get(r).bytes;
    auto size = std::min(size_t(n), str.size());
    memcpy(buf, str.data(), size);
    return int(size);
}
int XPLMGetDatavf(XPLMDataRef r, float *to, int, int n) {
    assert(n <= 4);
    std::copy_n(get(r).vec.begin(), n, to);
    return n;
}
int XPLMGetDatavi(XPLMDataRef, int *out, int, int) {
    *out = 0;
    return 1;
}
void XPLMSetDatavf(XPLMDataRef r, float *from, int, int n) {
    assert(n <= 4);
    std::copy_n(from, n, get(r).vec.begin());
}
void XPLMGetVersions(int *v, int *sdk, XPLMHostApplicationID *) {
    *v = 12040;
    *sdk = 400;
}
void XPLMGetNthAircraftModel(int, char *name, char *path) {
    strcpy(name, "test.acf");
    strcpy(path, ".build/fixture/test.acf");
}
void XPLMWorldToLocal(double lat, double lon, double alt, double *x, double *y, double *z) {
    *x = lon * 100000;
    *y = alt;
    *z = -lat * 100000;
}
XPLMCommandRef XPLMCreateCommand(const char *name, const char *) {
    return (XPLMCommandRef)&cmds[name];
}
XPLMCommandRef XPLMFindCommand(const char *name) {
    auto it = cmds.find(name);
    return it == cmds.end() ? nullptr : (XPLMCommandRef)&it->second;
}
FakeCommand &cmd(XPLMCommandRef h) {
    return *reinterpret_cast<FakeCommand *>(h);
}
void XPLMRegisterCommandHandler(XPLMCommandRef h, XPLMCommandCallback_f f, int, void *p) {
    assert(!cmd(h).call);
    cmd(h).call = f;
    cmd(h).context = p;
    registered++;
}
void XPLMUnregisterCommandHandler(XPLMCommandRef h, XPLMCommandCallback_f f, int, void *p) {
    assert(cmd(h).call == f && cmd(h).context == p);
    cmd(h).call = nullptr;
    registered--;
}
void XPLMCommandBegin(XPLMCommandRef h) {
    cmd(h).pressed++;
    if (cmd(h).call)
        cmd(h).call(h, xplm_CommandBegin, cmd(h).context);
}
void XPLMCommandEnd(XPLMCommandRef h) {
    cmd(h).released++;
    if (cmd(h).call)
        cmd(h).call(h, xplm_CommandEnd, cmd(h).context);
}
void XPLMCommandOnce(XPLMCommandRef h) {
    XPLMCommandBegin(h);
    XPLMCommandEnd(h);
}
void XPLMRegisterFlightLoopCallback(XPLMFlightLoop_f, float, void *) {
    loops++;
}
void XPLMUnregisterFlightLoopCallback(XPLMFlightLoop_f, void *) {
    loops--;
}
void XPLMEnableFeature(const char *, int) {
}
XPLMMenuID XPLMFindPluginsMenu() {
    return nullptr;
}
XPLMMenuID XPLMCreateMenu(const char *, XPLMMenuID, int, XPLMMenuHandler_f, void *) {
    return nullptr;
}
void XPLMDestroyMenu(XPLMMenuID) {
}
int XPLMAppendMenuItem(XPLMMenuID, const char *, void *, int) {
    return 0;
}
void XPLMRemoveMenuItem(XPLMMenuID, int) {
}
XPLMCreateWindow_t &win(XPLMWindowID w) {
    return *reinterpret_cast<XPLMCreateWindow_t *>(w);
}
XPLMWindowID XPLMCreateWindowEx(XPLMCreateWindow_t *v) {
    assert(v->handleKeyFunc && v->handleMouseClickFunc && v->drawWindowFunc && v->handleCursorFunc &&
           v->handleMouseWheelFunc);
    windows.at(windowCount) = *v;
    return (XPLMWindowID)&windows[windowCount++];
}
void XPLMGetScreenBoundsGlobal(int *l, int *t, int *r, int *b) {
    *l = *b = 0;
    *t = 900;
    *r = 1440;
}
void XPLMGetWindowGeometry(XPLMWindowID w, int *l, int *t, int *r, int *b) {
    *l = win(w).left;
    *t = win(w).top;
    *r = win(w).right;
    *b = win(w).bottom;
}
void XPLMSetWindowIsVisible(XPLMWindowID w, int v) {
    win(w).visible = v;
}
int XPLMGetWindowIsVisible(XPLMWindowID w) {
    return win(w).visible;
}
void XPLMDestroyWindow(XPLMWindowID) {
    windowCount--;
}
void XPLMSetWindowTitle(XPLMWindowID, const char *) {
}
void XPLMSetWindowResizingLimits(XPLMWindowID, int, int, int, int) {
}
void XPLMTakeKeyboardFocus(XPLMWindowID) {
}
void XPLMBringWindowToFront(XPLMWindowID) {
}
float XPLMMeasureString(XPLMFontID, const char *, int n) {
    return float(n) * 7;
}
void XPLMSetGraphicsState(int, int, int, int, int, int, int) {
}
void XPLMDrawString(float *, int x, int y, const char *text, int *, XPLMFontID) {
    assert(x >= 0 && y >= 0 && x < 1440 && y < 900 && text);
    draws++;
}
void glColor4f(GLfloat, GLfloat, GLfloat, GLfloat) {
}
void glBegin(GLenum) {
}
void glVertex2i(GLint, GLint) {
}
void glEnd() {
}
int main() {
    std::filesystem::create_directories(".build/fixture");
    std::ofstream(".build/fixture/version-777.txt") << "020613";
    char name[256], sig[256], desc[256];
    assert(XPluginStart(name, sig, desc) && XPluginEnable() && windowCount == 2 && loops == 1);
    data["sim/aircraft/view/acf_author"] = {xplmType_Data, 0, "FlightFactor and StepToSky"};
    data["sim/aircraft/view/acf_ICAO"] = {xplmType_Data, 0, "B77W"};
    data["xpilot/login/status"] = {xplmType_Int, 2, ""};
    data["xpilot/login/callsign"] = {xplmType_Data, 0, "DAL456A"};
    for (auto n : {"latitude", "longitude", "elevation", "local_x", "local_y", "local_z", "local_vx",
                   "local_vy", "local_vz", "P", "Q", "R"})
        data[a->sim.pos + n].type = xplmType_Double;
    data[a->sim.pos + "q"] = {xplmType_FloatArray, 0, "", {1, 0, 0, 0}};
    data[a->sim.throttle].type = xplmType_FloatArray;
    data["sim/flightmodel/failures/onground_any"].v = 1;
    for (auto &d : a->s.specs)
        data[d.path].v = 0;
    for (auto &h : a->s.buttons) {
        cmds[h.path] = {};
        if (!h.button.empty())
            data[h.button].v = 0;
    }
    menu(nullptr, nullptr);
    assert(a->info.find("B77W") != string::npos);
    a->draw();
    a->click(11);
    a->draw();
    a->click(1);
    for (char ch : string("100.64.1.5"))
        key(a->win, ch, xplm_DownFlag, 0, nullptr, 0);
    assert(a->ip == "100.64.1.5");
    auto caps = a->sim.bind();
    assert(registered == 3 + int(a->s.buttons.size()));
    auto &s = a->s;
    s.common = caps;
    s.regs.resize(s.specs.size());
    s.active = s.helloSeen = true;
    s.clock.last = now();
    s.me = aircraft();
    s.pilot = a->sim.readPilot();
    assert(s.pilot.mode == 2 && s.pilot.call == "DAL456A");
    s.motion = a->sim.sample();
    s.other = s.motion;
    s.other.lat = .0001;
    s.other.thrust = {.3f, .4f};
    a->sim.t = now();
    a->sim.follow();
    assert(data[a->sim.pos + "local_z"].v == -10 && data[a->sim.throttle].vec[1] == .4f);
    auto &h = a->sim.hooks.at(0);
    XPLMCommandOnce(h.cmd);
    assert(s.events.size() == 2);
    s.events.clear();
    a->sim.apply(0, 0);
    assert(s.events.empty());
    data[s.buttons[0].button].v = 1;
    a->sim.observe();
    assert(s.events.empty());
    data[s.buttons[1].button].v = 1;
    a->sim.observe();
    assert(s.events.size() == 1 && s.events[0].phase == 0);
    for (int i = 0; i < 4; i++) {
        a->page = i;
        a->draw();
    }
    a->drawBanner();
    assert(draws > 100);
    a->sim.apply(0, 1);
    assert(cmd(h.cmd).pressed == cmd(h.cmd).released + 1);
    auto &xp = cmds["xpilot/ptt"];
    s.host = a->captain = true;
    s.pilot = {0, ""};
    s.otherPilot = {0, ""};
    s.clock.last = now();
    XPLMCommandBegin(a->keys[0]);
    assert(s.radio.keyed && s.practice() && xp.pressed == 0 && !a->sim.xpKeyed);
    XPLMCommandEnd(a->keys[0]);
    s.pilot = {1, "DAL456"};
    s.clock.last = now();
    s.pf.fo = true;
    s.pf.epoch = 1;
    XPLMCommandOnce(a->keys[2]);
    assert(!s.pf.fo && s.pf.epoch == 2 && xp.pressed == 0);
    XPLMCommandBegin(a->keys[0]);
    assert(xp.pressed == 1 && xp.released == 0 && a->sim.xpKeyed);
    XPLMCommandEnd(a->keys[0]);
    assert(xp.released == 1 && !a->sim.xpKeyed);
    XPLMCommandBegin(a->keys[1]);
    assert(xp.pressed == 2 && xp.released == 1);
    XPluginReceiveMessage(XPLM_PLUGIN_XPLANE, XPLM_MSG_PLANE_UNLOADED, nullptr);
    assert(!s.active && registered == 3);
    assert(xp.pressed == xp.released && !a->sim.xpKeyed);
    XPLMCommandEnd(a->keys[1]);
    for (auto &c : cmds)
        assert(c.second.pressed == c.second.released);
    XPluginDisable();
    XPluginStop();
    assert(windowCount == 0 && loops == 0 && registered == 0);
    std::cout << "Mock XPLM: startup, panel, callback suppression, motion, pilot mode and cleanup passed\n";
}
