// A fake XPLM for callback and read/write tests. No X-Plane process or FF code is used.
#include "../src/plugin.cpp"
#include <cassert>
#include <iostream>
#include <thread>

static string mockClipboard, mockReport;
void XPLMDebugString(const char *text) {
    mockReport += text;
}
bool crew::copyInvitation(const string &value) {
    mockClipboard = value;
    return true;
}
string crew::pasteInvitation() {
    return mockClipboard;
}
void XPLMClearAllMenuItems(XPLMMenuID) {
}
struct FakeRef {
    int type = xplmType_Float;
    double v = 0;
    std::string bytes;
    std::array<float, 9> vec{};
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
int XPLMGetDatavf(XPLMDataRef r, float *to, int offset, int n) {
    assert(offset >= 0 && n + offset <= 9);
    std::copy_n(get(r).vec.begin() + offset, n, to);
    return n;
}
int XPLMGetDatavi(XPLMDataRef r, int *out, int, int) {
    *out = int(get(r).v);
    return 1;
}
void XPLMSetDatavf(XPLMDataRef r, float *from, int offset, int n) {
    assert(offset >= 0 && n + offset <= 9);
    std::copy_n(from, n, get(r).vec.begin() + offset);
}
void XPLMGetVersions(int *v, int *sdk, XPLMHostApplicationID *) {
    *v = 12040;
    *sdk = 400;
}
static auto mockRoot = std::filesystem::absolute(".build/fixture");
void XPLMGetSystemPath(char *path) {
    strcpy(path, mockRoot.string().c_str());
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
XPLMCreateFlightLoop_t visual{};
XPLMFlightLoopID XPLMCreateFlightLoop(XPLMCreateFlightLoop_t *v) {
    assert(v->phase == xplm_FlightLoop_Phase_AfterFlightModel);
    visual = *v;
    return (XPLMFlightLoopID)&visual;
}
void XPLMScheduleFlightLoop(XPLMFlightLoopID, float, int) {
}
void XPLMDestroyFlightLoop(XPLMFlightLoopID) {
    visual = {};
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
void XPLMSetWindowGeometry(XPLMWindowID w, int l, int t, int r, int b) {
    win(w).left = l;
    win(w).top = t;
    win(w).right = r;
    win(w).bottom = b;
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
#ifdef CREW_PREVIEW
#include "panel_preview.inc"
#else
void glColor4f(GLfloat, GLfloat, GLfloat, GLfloat) {
}
void glBegin(GLenum) {
}
int vertices = 0;
void glVertex2f(GLfloat, GLfloat) {
    vertices++;
}
void glVertex2i(GLint, GLint) {
    ++vertices;
}
void glEnd() {
}
// Two independent fake dataref and command registries. Frames pass through
// the real TCP transport and both simulator adapters, without panel clicks.
void twinCockpits(Identity plane) {
    Session captain, officer;
    Simulator left(captain), right(officer);
    data.clear();
    cmds.clear();
    const string alt = "sim/cockpit2/autopilot/altitude_dial_ft";
    const string knob = "1-sim/ckpt/mcpAltRotary/anim";
    const string up = "1-sim/command/mcpAltRotary_rotary+";
    const string down = "1-sim/command/mcpAltRotary_rotary-";
    const string wheel = "1-sim/ckpt/rightYokeRoll/anim";
    const string pitch = "1-sim/ckpt/leftYokePitch/anim";
    const string roll = "sim/cockpit2/controls/yoke_roll_ratio";
    const string beacon = "1-sim/ckpt/beaconLightSwitch/stat";
    const string selector = "1-sim/ckpt/foHsiRangeSwitch/anim";
    const string raise = "1-sim/command/foHsiRangeSwitch_switch+";
    const string lower = "1-sim/command/foHsiRangeSwitch_switch-";
    const string beaconAnim = "1-sim/ckpt/beaconLightSwitch/anim";
    data[selector].v = 0;
    data[beaconAnim].v = 0;
    const string lnav = "1-sim/command/mcpLnavButton_button";
    const string weather = "1-sim/command/foHsiWxrButton_button";
    const string page = "1-sim/command/mfdPageFctlButtom_button";
    const string cdu = "1-sim/command/cduRlegsButton_button";
    for (auto n : {"local_x", "local_y", "local_z", "local_vx", "local_vy", "local_vz", "P", "Q", "R"})
        data[left.pos + n].type = xplmType_Double;
    data[left.pos + "q"] = {xplmType_FloatArray, 0, "", {1, 0, 0, 0}};
    data[left.throttle].type = xplmType_FloatArray;
    data["sim/flightmodel/failures/onground_any"].v = 1;
    data[wheel].v = data[pitch].v = data[roll].v = data[beacon].v = 0;
    data[alt].v = 10000;
    data["1-sim/output/mcp/ok"].v = 1;
    data[knob].v = 0;
    for (auto &action : captain.buttons) {
        cmds[action.path] = {};
        if (!action.button.empty())
            data[action.button].v = 0;
    }
    const string fuelTotal = "sim/flightmodel/weight/m_fuel_total", gross = "sim/flightmodel/weight/m_total";
    const string brake = left.control + "parking_brake_ratio",
                 ground = "sim/flightmodel/failures/onground_any";
    data[brake].v = 1;
    data["sim/aircraft/view/acf_ICAO"] = {xplmType_Data, 0, plane.model};
    data["sim/aircraft/overflow/acf_tank_rat"] = {xplmType_FloatArray, 0, "", {.215f, .57f, .215f}};
    data[Simulator::emptyPath].v = 150000;
    data[Simulator::tankPath] = {xplmType_FloatArray, 0, "", {18000, 24000, 18000}};
    data[Simulator::stationPath] = {xplmType_FloatArray, 0, "", {13000, 17000}};
    data[Simulator::payloadPath].v = 30000;
    data[Simulator::cgPath].v = .35;
    data[Simulator::percentPath].v = 27;
    auto total = [&]() {
        data[fuelTotal].v = sumKg(data[Simulator::tankPath].vec);
        data[gross].v = data[Simulator::emptyPath].v + data[fuelTotal].v + data[Simulator::payloadPath].v;
    };
    total();
    const string key3 = "1-sim/command/cduLLK3_button", anim3 = "1-sim/ckpt/cduLLK3/anim";
    const string symbols = "1-sim/cduL/display/symbols";
    auto pageText = [](string title, string prompt) {
        string display(14 * 24, ' ');
        display.replace(0, title.size(), title);
        display.replace(6 * 24, prompt.size(), prompt);
        return display;
    };
    data["1-sim/cduL/ok"].v = 1;
    data["1-sim/cduL/display/numOfLines"].v = 14;
    data["1-sim/cduL/display/numOfSymbolsInLine"].v = 24;
    data[symbols] = {xplmType_Data, 0, pageText("RTE 1", "<REQUEST")};
    const string groundKey = "1-sim/command/cduBLK3_button", groundAnim = "1-sim/ckpt/cduBLK3/anim";
    const string centerText = "1-sim/cduC/display/symbols";
    data["1-sim/cduC/ok"].v = 1;
    data["1-sim/cduC/display/numOfLines"].v = 14;
    data["1-sim/cduC/display/numOfSymbolsInLine"].v = 24;
    data[centerText] = {xplmType_Data, 0, pageText("GROUND", "<POWER")};
    const string failure = "sim/operation/failures/rel_genera0",
                 scheduled = "sim/operation/failures/rel_genera1";
    const string oldFailure = "sim/operation/failures/rel_auto_servos";
    const string timed = "sim/operation/failures/rel_com1";
    const string paused = "sim/time/paused";
    data[timed].type = xplmType_Int;
    data[paused].type = xplmType_Int;
    for (auto &f : {failure, scheduled, oldFailure})
        data[f].type = xplmType_Int;
    const string gpu = groundPaths[0], chock = groundPaths[1], door = groundPaths[5];
    const string chockOn = "sim/flight_controls/install_chocks",
                 chockOff = "sim/flight_controls/remove_chocks";
    data[door].v = 0;
    data[gpu].type = xplmType_Int;
    data[chock].type = xplmType_IntArray;
    cmds[chockOn] = {};
    cmds[chockOff] = {};
    data["xpilot/login/status"].type = xplmType_Int;
    data["sim/cockpit2/autopilot/flare_status"].type = xplmType_Int;
    const string cb = "1-sim/ckpt/cb/cduL/anim", readOnly = "1-sim/ckpt/cb/cduR/anim";
    const string cbOn = "1-sim/command/cb/cduL_set_1", cbOff = "1-sim/command/cb/cduL_set_0";
    data[cb].v = 0;
    data[readOnly].v = 0;
    cmds[cbOn] = {};
    cmds[cbOff] = {};
    auto otherData = data;
    otherData[oldFailure].v = 6;
    otherData[scheduled].v = 3;
    otherData[Simulator::tankPath].vec = {12000, 0, 12000};
    otherData[Simulator::payloadPath].v = 21000;
    otherData[Simulator::cgPath].v = .12;
    auto otherCommands = cmds;
    const string partialKey = "1-sim/command/mcpLocButton_button",
                 partialAnim = "1-sim/ckpt/mcpLocButton/anim";
    otherCommands.erase(partialKey);
    auto swapSeat = [&] {
        data.swap(otherData);
        cmds.swap(otherCommands);
    };
    double t = now();
    auto pin = newCode();
    int port = 57000 + int(uint8_t(randomBytes(1)[0]));
    captain.start(true, "127.0.0.1", pin, plane, left.bind(plane), t, port);
    swapSeat();
    officer.start(false, "127.0.0.1", pin, plane, right.bind(plane), t, port);
    swapSeat();
    int applied = 0, otherApplied = 0, rangeSteps = 0;
    bool rangeResponds = true;
    auto step = [&](int count) {
        while (count--) {
            t += .034;
            total();
            left.tick(t);
            left.afterFlightModel(t);
            // Stand in for FF's incremental command-to-dial response.
            int delta = cmds[up].pressed - cmds[down].pressed - applied;
            data[alt].v += delta * 100;
            data[knob].v += delta * 5;
            applied += delta;
            int rangeDelta = cmds[raise].pressed - cmds[lower].pressed - rangeSteps;
            rangeSteps += rangeDelta;
            if (rangeResponds)
                data[selector].v += rangeDelta;
            data[beaconAnim].v = data[beacon].v;
            swapSeat();
            total();
            right.tick(t);
            right.afterFlightModel(t);
            int moved = cmds[up].pressed - cmds[down].pressed - otherApplied;
            data[alt].v += moved * 100;
            data[knob].v += moved * 5;
            otherApplied += moved;
            swapSeat();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    step(20);
    assert(captain.live(t) && officer.live(t));
    assert(captain.timerWindow(t) && officer.timerWindow(t));
    FFTimers savedTimes;
    savedTimes.layout = fingerprint("fixture");
    savedTimes.times.assign(1225, 123456789);
    captain.timers.offer(savedTimes, t);
    step(12);
    assert(officer.timers.ready(t) && officer.timers.times == savedTimes.times);

    std::cout << "FF timer packet exchange over paired loopback passed\n";
    auto snapshot = [](int state) {
        return FFCheck::parseSnapshot("[failList/1]\ninfo>str=Test display fault\nstate>num=" +
                                      std::to_string(state) + ".000000\n[failList/1/group]\n1>str=test\n");
    };
    captain.snapshot.share(snapshot(0), t);
    officer.snapshot.share(snapshot(1), t);
    FFCheck scenario;
    scenario.id = fingerprint("native test event A");
    captain.scenario.share(scenario, t);
    officer.scenario.share(scenario, t);
    step(6);
    assert(captain.snapshot.result(FFCheck::Snapshot, t) == "1 mismatch / Test display fault");
    assert(officer.snapshot.result(FFCheck::Snapshot, t) == "1 mismatch / Test display fault");
    assert(captain.scenarioMatches(t) && officer.scenarioMatches(t));
    captain.countdown(t);
    step(6);
    assert(captain.drillCue(t) == officer.drillCue(t) &&
           captain.drillCue(t).find("ACTIVATE") != string::npos);
    assert(std::abs(captain.activateAt - officer.activateAt) < .12);
    step(26);
    officer.snapshot.share(snapshot(0), t);
    scenario.id = fingerprint("different native event");
    officer.scenario.share(scenario, t);
    step(6);
    assert(!captain.scenarioMatches(t) && captain.drillCue(t).empty());
    assert(captain.snapshot.result(FFCheck::Snapshot, t) == "1 saved states match");
    std::cout << "FF scenario comparison, timed EFB cue and mismatched saved fault detection passed\n";
    const string reverse = "1-sim/comm/thrustReverseHoldRegular1";
    swapSeat();
    XPLMCommandBegin(XPLMFindCommand(reverse.c_str()));
    swapSeat();
    step(4);
    assert(!cmds[reverse].pressed);
    swapSeat();
    XPLMCommandEnd(XPLMFindCommand(reverse.c_str()));
    swapSeat();
    XPLMCommandBegin(XPLMFindCommand(reverse.c_str()));
    step(4);
    assert(otherCommands[reverse].pressed == 2 && otherCommands[reverse].released == 1);
    otherData[ground].v = 0;
    step(4);
    assert(otherCommands[reverse].released == 2);
    XPLMCommandEnd(XPLMFindCommand(reverse.c_str()));
    otherData[ground].v = 1;
    step(4);
    assert(otherCommands[reverse].released == 2);
    std::cout
        << "FF idle reverse hold: monitoring input ignored, flying seat accepted, airborne release passed\n";
    assert(otherData[Simulator::tankPath].vec == data[Simulator::tankPath].vec);
    assert(otherData[Simulator::payloadPath].v == 30000);
    assert(std::abs(otherData[Simulator::cgPath].v - .35) < .001);
    assert(data[gross].v == 240000 && otherData[gross].v == 240000);
    otherData[beacon].v = 1;
    otherData[alt].v = 11300;
    otherData[knob].v = 65;
    for (auto &action : officer.buttons)
        if (action.path == lnav || action.path == weather || action.path == page || action.path == cdu)
            otherData[action.button].v = 1;
    step(3);
    for (auto &action : officer.buttons)
        if (!action.button.empty())
            otherData[action.button].v = 0;
    step(38);
    assert(data[beacon].v == 1 && data[alt].v == 11300 && applied == 13);
    for (auto &name : {lnav, weather, page, cdu}) {
        assert(cmds[name].pressed == 1 && cmds[name].released == 1);
        assert(otherCommands[name].pressed == 0);
    }
    assert(!otherCommands[up].pressed && !otherCommands[down].pressed);
    auto push3 = [&]() {
        otherData[anim3].v = 1;
        step(4);
        otherData[anim3].v = 0;
        step(8);
    };
    push3();
    assert(cmds[key3].pressed == 1);
    otherData[symbols].bytes = pageText("RTE 1", "<LOAD");
    step(3);
    push3();
    assert(cmds[key3].pressed == 1 && left.missed == 1);
    data[symbols].bytes = pageText("RTE 2", "<LOAD");
    step(3);
    push3();
    assert(cmds[key3].pressed == 1);
    data[symbols].bytes = pageText("RTE 1", "<LOAD");
    step(3);
    push3();
    assert(cmds[key3].pressed == 2);
    data[symbols].bytes = otherData[symbols].bytes = pageText("ACT RTE 1", "<LOAD");
    step(3);
    push3();
    assert(cmds[key3].pressed == 2);
    std::cout << "Native RTE REQUEST, LOAD, delayed prompt, inactive slot and active-route guard passed\n";
    auto pushCenter = [&] {
        otherData[groundAnim].v = 1;
        step(4);
        otherData[groundAnim].v = 0;
        step(8);
    };
    pushCenter();
    assert(cmds[groundKey].pressed == 1);
    otherData[centerText].bytes = pageText("GROUND", "<PUSHBACK");
    step(4);
    pushCenter();
    assert(cmds[groundKey].pressed == 1 && left.warning.find("service") != string::npos);
    otherData[centerText].bytes = data[centerText].bytes;
    step(4);
    pushCenter();
    assert(cmds[groundKey].pressed == 2);
    assert(captain.partialButton(3) && officer.partialButton(3));
    otherData[partialAnim].v = 1;
    step(4);
    otherData[partialAnim].v = 0;
    step(12);
    assert(cmds[partialKey].pressed == 1);
    data[partialAnim].v = 1;
    step(4);
    data[partialAnim].v = 0;
    step(4);
    assert(!otherCommands.count(partialKey));
    assert(officer.history.front().message.find("NO COMMAND") != string::npos);
    unsigned rangeIndex = 0, beaconIndex = 0;
    for (unsigned i = 0; i < captain.specs.size(); ++i) {
        if (captain.specs[i].label == "foHsiRangeSwitch")
            rangeIndex = i;
        if (captain.specs[i].label == "beaconLightSwitch")
            beaconIndex = i;
    }
    assert(rangeIndex && beaconIndex && left.detents[rangeIndex].stepped());
    assert(left.switchMotion[beaconIndex].seen == 1);
    otherData[selector].v = .45;
    step(6);
    assert(cmds[raise].pressed == 0);
    otherData[selector].v = 4;
    step(25);
    assert(cmds[raise].pressed == 4 && data[selector].v == 4 && left.switchMotion[rangeIndex].seen == 1);
    assert(otherCommands[raise].pressed == 0 && otherCommands[lower].pressed == 0);
    otherData[selector].v = 1;
    step(25);
    assert(data[selector].v == 1 && cmds[lower].pressed == 3 && left.switchMotion[rangeIndex].seen == 2);
    rangeResponds = false;
    otherData[selector].v = 5;
    step(35);
    assert(cmds[raise].pressed == 5 && data[selector].v == 1 && !left.detents[rangeIndex].busy());
    assert(left.warning.find("selector") != string::npos);
    std::cout << "Mouse-driven switch animation, feedback per step, reversal and no retry passed\n";
    std::cout << "CDU3 service keys and asymmetric animation-only buttons passed\n";
    data[alt].v = 11600;
    step(12);
    assert(otherData[alt].v == 11300);
    assert(left.matchMcp(t) == 1);
    step(30);
    assert(otherData[alt].v == 11600 && otherApplied == 3);
    assert(left.matchMcp(t) == 0);
    data["sim/cockpit2/autopilot/flare_status"].v = 2;
    step(45);
    assert(right.monitor.warning.find("FLARE") != string::npos);
    otherData["sim/cockpit2/autopilot/flare_status"].v = 2;
    step(4);
    assert(right.monitor.warning.empty());
    std::cout << "MCP re-alignment and armed/captured state disagreement passed\n";
    left.training.toggle(captain, ExtraSystems::Align, t);
    data[alt].v = 11800;
    step(70);
    assert(otherData[alt].v == 11600);
    swapSeat();
    right.training.toggle(officer, ExtraSystems::Align, t);
    swapSeat();
    data["sim/cockpit2/autopilot/flare_status"].v = 0;
    step(70);
    assert(otherData[alt].v == 11600);
    otherData["sim/cockpit2/autopilot/flare_status"].v = 0;
    step(75);
    assert(otherData[alt].v == 11800 && otherApplied == 5);
    left.training.toggle(captain, ExtraSystems::Align, t);
    swapSeat();
    right.training.toggle(officer, ExtraSystems::Align, t);
    swapSeat();
    std::cout << "Automatic MCP correction, bilateral consent and mode lock passed\n";
    officer.control(t);
    step(4);
    captain.control(t);
    step(6);
    assert(officer.flying() && !captain.flying());
    otherData[wheel].v = -30;
    otherData[pitch].v = 14;
    otherData[roll].v = -.5;
    step(14);
    assert(std::abs(data[wheel].v + 30) < .01 && std::abs(data[pitch].v - 14) < .01);
    assert(data[roll].v == -.5 && (left.matchedColumns & 17) == 17);
    data[roll].v = .4;
    left.afterFlightModel(t);
    assert(data[roll].v == -.5);
    left.columns[4].writable = false;
    data[wheel].v = 45;
    step(4);
    assert(!(left.matchedColumns & 16) && data[wheel].v == 45 && captain.other.stick[1] == -.5);
    left.columns[4].writable = true;
    captain.takeControl(t);
    otherData[wheel].v = 80;
    otherData[roll].v = 1;
    data[wheel].v = 4;
    data[roll].v = .25;
    step(10);
    assert(data[wheel].v == 4 && data[roll].v == .25 && captain.flying() && !officer.flying());
    assert(std::abs(otherData[wheel].v - 4) < .01 && otherData[roll].v == .25);
    // One-way ground loading, in-flight drift only, missing write support,
    // refused assignments, per-station distribution and real readback.
    data[ground].v = otherData[ground].v = 0;
    data[Simulator::payloadPath].v = 34000;
    data[Simulator::tankPath].vec[0] = 22000;
    step(36);
    assert(otherData[Simulator::payloadPath].v == 30000 && otherData[Simulator::tankPath].vec[0] == 18000);
    data[Simulator::payloadPath].v = 30000;
    data[Simulator::tankPath].vec[0] = 17992;
    step(36);
    assert(otherData[Simulator::tankPath].vec[0] == 17992);
    data[ground].v = otherData[ground].v = 1;
    data[Simulator::tankPath].vec[0] = 40000;
    step(36);
    assert(otherData[Simulator::tankPath].vec[0] == 17992 && right.loadCandidate == "CHECK LOAD LIMITS");
    data[Simulator::tankPath].vec[0] = 18500;
    right.ref(Simulator::tankPath).writable = false;
    step(36);
    assert(otherData[Simulator::tankPath].vec[0] == 17992 && right.loadCandidate == "TANK FUEL READ ONLY");
    right.ref(Simulator::tankPath).writable = true;
    step(36);
    assert(otherData[Simulator::tankPath].vec[0] == 18500);
    left.limits.stations = right.limits.stations = {18000, 26000};
    data[Simulator::stationPath].vec = {9000, 21000};
    step(36);
    assert(otherData[Simulator::stationPath].vec == data[Simulator::stationPath].vec);
    step(34);
    assert(!right.rejected && right.loadCandidate.empty());
    // Simulate a provider that accepts a setter but restores its own values.
    data[Simulator::stationPath].vec = {10000, 20000};
    for (int i = 0; i < 100; i++) {
        otherData[Simulator::stationPath].vec = {9000, 21000};
        step(1);
    }
    assert(right.rejected == 2 && right.loadProblem == "FF LOAD WRITE REJECTED");
    assert(otherData[Simulator::stationPath].vec[0] == 9000);
    std::cout << "Load tests: CG, payload, tanks, gross, stations, limits, flight lock and readback passed\n";
    data[door].v = 1;
    step(4);
    assert(officer.motion.extra.diff(officer.other.extra) == "DOOR L1" && otherData[door].v == 0);
    data[door].v = 0;
    assert(officer.motion.extra.pairedPulls(officer.other.extra) == 1);
    left.training.toggle(captain, ExtraSystems::Pulls, t);
    data[cb].v = 1;
    step(7);
    assert(otherCommands[cbOn].pressed == 0);
    swapSeat();
    right.training.toggle(officer, ExtraSystems::Pulls, t);
    swapSeat();
    step(8);
    assert(otherCommands[cbOn].pressed == 0);
    data[cb].v = 0;
    step(4);
    data[cb].v = 1;
    step(4);
    assert(otherCommands[cbOn].pressed == 1 && otherData[cb].v == 0);
    otherData[cb].v = 1;
    step(6);
    assert(right.training.cb.result.find("moved") != string::npos);
    data[cb].v = 0;
    step(33);
    assert(!otherCommands[cbOff].pressed && otherData[cb].v == 1);
    otherData[cb].v = 0;
    data[readOnly].v = 1;
    step(4);
    assert(otherData[readOnly].v == 0 && right.training.cb.result.find("Manual") != string::npos);
    data[readOnly].v = 0;
    data[cb].v = 1;
    step(39);
    assert(otherCommands[cbOn].pressed == 2 && right.training.cb.result.find("Check") != string::npos);
    data[cb].v = 0;
    step(3);
    std::cout
        << "FF CB dual consent, pull confirmation, unavailable command, no automatic reset or retry passed\n";
    left.training.toggle(captain, ExtraSystems::Ground, t);
    left.training.toggle(captain, ExtraSystems::Faults, t);
    step(4);
    data[failure].v = 6;
    data[gpu].v = 1;
    step(12);
    assert(otherData[failure].v == 0 && otherData[gpu].v == 0);
    for (auto bits : officer.other.extra.failures.known)
        assert(!bits);
    data[failure].v = 0;
    data[gpu].v = 0;
    step(12);
    swapSeat();
    right.training.toggle(officer, ExtraSystems::Ground, t);
    right.training.toggle(officer, ExtraSystems::Faults, t);
    swapSeat();
    step(12);
    data[timed].v = 3;
    step(12);
    assert(otherData[timed].v == 0);
    data[paused].v = 1;
    step(6);
    assert(!captain.live(t) && !officer.live(t));
    data[timed].v = 6;
    data[failure].v = 6;
    step(12);
    assert(otherData[timed].v == 0 && otherData[failure].v == 0);
    data[paused].v = 0;
    step(6);
    assert(otherData[timed].v == 6 && otherData[failure].v == 6);
    data[timed].v = 0;
    data[failure].v = 0;
    step(18);
    assert(otherData[timed].v == 0 && otherData[failure].v == 0);
    std::cout << "Paused XP failure setup, scheduled CAPT fault and joint two-fault delivery passed\n";
    data[gpu].v = 1;
    data[chock].v = 1;
    for (auto &f : {failure, oldFailure, scheduled})
        data[f].v = 6;
    step(18);
    assert(otherData[gpu].v == 1 && otherCommands[chockOn].pressed == 1);
    assert(otherData[failure].v == 6 && otherData[oldFailure].v == 6 && otherData[scheduled].v == 3);
    otherData[chock].v = 1;
    for (auto &f : {failure, oldFailure, scheduled})
        data[f].v = 0;
    data[chock].v = 0;
    step(18);
    assert(otherCommands[chockOff].pressed == 1);
    assert(otherData[failure].v == 0 && otherData[oldFailure].v == 6 && otherData[scheduled].v == 3);
    data[ground].v = otherData[ground].v = 0;
    data[gpu].v = 0;
    step(10);
    assert(otherData[gpu].v == 1);
    data[ground].v = otherData[ground].v = 1;
    step(10);
    assert(otherData[gpu].v == 1);
    data[failure].v = 6;
    step(12);
    assert(otherData[failure].v == 6);
    data["xpilot/login/status"].v = 1;
    step(8);
    assert(otherData[failure].v == 0 && otherData[oldFailure].v == 6 && otherData[scheduled].v == 3);
    assert(!left.training.consent && !right.training.consent);
    data["xpilot/login/status"].v = 0;
    data[failure].v = 0;
    step(12);
    left.training.toggle(captain, ExtraSystems::Faults, t);
    swapSeat();
    right.training.toggle(officer, ExtraSystems::Faults, t);
    swapSeat();
    step(12);
    data[failure].v = 6;
    step(12);
    assert(otherData[failure].v == 6);
    std::cout
        << "Ground checks, chocks, GPU, dual consent, preserved local failures, xPilot lockout passed\n";
    captain.stop();
    left.clear();
    swapSeat();
    officer.stop();
    assert(data[failure].v == 0 && data[oldFailure].v == 6 && data[scheduled].v == 3);
    right.clear();
    swapSeat();
    assert(registered == 0);
    std::cout << plane.model << " XP" << plane.xp
              << " Twin mock cockpits: FO mouse to CAPT MCP, EFIS, MFD, CDU and lights, Yoke handoff and "
                 "takeover passed\n";
}
// Two different registries and a loopback socket. Send a real command
// callback in each profile, including the indices reserved for FF rotaries.
void otherCockpits() {
    int port = 59000 + int(uint8_t(randomBytes(1)[0]));
    for (int version : {11, 12}) {
        for (string variant : {"B738", "A333", "A321", "C172S", "C172G", "BE58"}) {
            if (version == 11 && variant == "A333")
                continue;
            data.clear();
            cmds.clear();
            Session captain, officer;
            Simulator left(captain), right(officer);
            Identity plane{variant.substr(0, 4), variant + "-0123456789ABCDEF", version};
            const auto actions = aircraftActions(plane);
            for (const auto &action : actions)
                cmds[action.path] = {};
            for (auto axis :
                 {"local_x", "local_y", "local_z", "local_vx", "local_vy", "local_vz", "P", "Q", "R"})
                data[left.pos + axis].type = xplmType_Double;
            data[left.pos + "q"] = {xplmType_FloatArray, 0, "", {1, 0, 0, 0}};
            data[left.throttle] = {xplmType_FloatArray, 0, "", {.42f, .63f}};
            data["sim/flightmodel/failures/onground_any"].v = 1;
            const string flap = left.control + "flap_handle_request_ratio";
            const string roll = left.control + "yoke_roll_ratio";
            const string mixture = "sim/cockpit2/engine/actuators/mixture_ratio";
            data[flap].v = 0;
            data[roll].v = 0;
            data[mixture] = {xplmType_FloatArray, 0, "", {.7f, .9f}};
            // Residual FF registrations should be ignored after an aircraft switch.
            data["1-sim/ckpt/leftYokePitch/anim"].v = 12;
            data["1-sim/output/mcp/alt"].v = 25000;
            data[Simulator::tankPath] = {xplmType_FloatArray, 0, "", {123, 45}};
            auto others = data;
            others[left.throttle].vec[1] = .21f;
            others[mixture].vec[1] = .33f;
            others[Simulator::tankPath].vec[0] = 330;
            auto otherCommands = cmds;
            auto swap = [&] {
                data.swap(others);
                cmds.swap(otherCommands);
            };
            double t = now();
            string code = newCode();
            auto caps = left.bind(plane);
            captain.start(true, "127.0.0.1", code, plane, caps, t, ++port);
            swap();
            auto rightCaps = right.bind(plane);
            officer.start(false, "127.0.0.1", code, plane, rightCaps, t, port);
            swap();
            auto step = [&](int n) {
                while (n-- > 0) {
                    t += .034;
                    left.tick(t);
                    left.afterFlightModel(t);
                    swap();
                    right.tick(t);
                    right.afterFlightModel(t);
                    swap();
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            };
            step(16);
            assert(captain.live(t) && officer.live(t));
            assert(!captain.motion.columns.mask && !(captain.motion.deck.dials & 2));
            assert(!captain.motion.load.valid && !officer.motion.load.valid && right.loadProblem.empty());
            assert(others[left.throttle].vec[0] == .42f);
            assert(others[left.throttle].vec[1] == (plane.engineCount() == 1 ? .21f : .63f));
            assert(others[mixture].vec[1] == (plane.model == "BE58" ? .9f : .33f));
            assert(others[Simulator::tankPath].vec[0] == 330);
            const auto primary = actions[0].path, secondary = actions[16].path;
            swap();
            XPLMCommandOnce(XPLMFindCommand(primary.c_str()));
            XPLMCommandOnce(XPLMFindCommand(secondary.c_str()));
            data[flap].v = .5;
            swap();
            step(15);
            assert(cmds[primary].pressed == 1 && cmds[primary].released == 1);
            assert(cmds[secondary].pressed == 1 && cmds[secondary].released == 1);
            assert(otherCommands[primary].pressed == 1 && data[flap].v == .5);
            officer.control(t);
            step(4);
            captain.control(t);
            step(6);
            assert(officer.flying() && !captain.flying());
            others[roll].v = .48;
            step(6);
            assert(std::abs(data[roll].v - .48) < .001);
            captain.takeControl(t);
            step(6);
            assert(!officer.flying() && captain.flying());
            captain.stop();
            left.clear();
            swap();
            officer.stop();
            right.clear();
            swap();
            assert(registered == 0);
        }
    }
    std::cout << "11 extra aircraft/XP pairs: commands, axes, flap, indexed mix, handoff, single throttle "
                 "and FF isolation passed\n";
}

void bindingChecks() {
    data.clear();
    cmds.clear();
    Session session;
    Simulator sim(session);
    for (auto axis : {"local_x", "local_y", "local_z", "local_vx", "local_vy", "local_vz", "P", "Q", "R"})
        data[sim.pos + axis].type = xplmType_Double;
    data[sim.pos + "q"] = {xplmType_FloatArray, 0, "", {1, 0, 0, 0}};
    data[sim.throttle].type = xplmType_FloatArray;
    auto &generic = data["sim/cockpit2/autopilot/altitude_dial_ft"];
    auto &native = data["1-sim/output/mcp/alt"];
    generic.v = 9000;
    native.v = 15500;
    auto &anim = data["1-sim/ckpt/foHsiModeSwitch/anim"];
    for (int i = 0; i < 4; ++i)
        cmds["1-sim/command/foHsiModeSwitch_set_" + std::to_string(i)] = {};
    auto &cmd2 = cmds["1-sim/command/foHsiModeSwitch_set_2"];
    unsigned detent = 0, index = 0;
    for (unsigned i = 0; i < session.specs.size(); ++i)
        if (session.specs[i].label == "foHsiModeSwitch")
            detent = i;
    for (unsigned i = 0; i < session.buttons.size(); ++i)
        if (session.buttons[i].label == "CDU R legs")
            index = i;
    assert(index > 24 && detent > 10);
    auto &button = data[session.buttons[index].button];
    auto &press = cmds[session.buttons[index].path];
    data["1-sim/ckpt/leftYokePitch/anim"].v = 3;
    session.common = sim.bind();
    assert(session.allowed(detent) && session.allowed(session.key(index)));
    session.active = session.helloSeen = true;
    session.regs.resize(session.specs.size());
    sim.t = session.clock.last = now();
    session.motion = sim.sample();
    assert(session.motion.dials[1] == 15500 && session.motion.columns.mask == 1);
    native.v = 99999;
    assert(sim.sample().dials[1] == 9000);
    native.v = NAN;
    assert(sim.sample().dials[1] == 9000);
    session.set(detent, 2);
    assert(cmd2.pressed == 1 && cmd2.released == 1);
    anim.v = 2;
    session.set(detent, 2);
    assert(cmd2.pressed == 1);
    // Observe an actual rise through the after-physics callback. A second
    // click gets no animation feedback and must never generate an extra press.
    session.press(index, 0);
    assert(press.pressed == 1 && !press.released);
    button.v = 1;
    sim.afterFlightModel(sim.t + .02);
    assert(sim.hooks[index].observed == 1);
    sim.t += .12;
    sim.observe();
    assert(press.released == 1);
    button.v = 0;
    sim.t += .03;
    sim.observe();
    session.press(index, 1);
    session.press(index, 2);
    assert(press.pressed == 2 && press.released == 1);
    sim.t += .60;
    session.clock.last = sim.t;
    sim.observe();
    assert(sim.hooks[index].unconfirmed == 1 && press.pressed == 2 && press.released == 2);
    assert(sim.warning.find("No press seen") != string::npos);
    assert(session.events.empty());
    session.stop();
    sim.bind({"B738", "B738-0123456789ABCDEF", 12});
    assert(!sim.sample().columns.mask && sim.sample().dials[1] == 9000);
    sim.clear();
    assert(registered == 0);
    std::cout << "Native dial priority, bounded fallback, absolute detents, local animation feedback and no "
                 "repeated clicks passed\n";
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
    auto panel = [&] {
        a->draw();
        auto &v = a->boxes;
        for (size_t i = 0; i < v.size(); ++i) {
            auto b = v[i];
            assert(b.x >= 0 && b.y >= 0 && b.x + b.w <= W && b.y + b.h <= H);
            for (size_t j = 0; j < i; ++j) {
                auto c = v[j];
                assert(c.x + c.w <= b.x || b.x + b.w <= c.x || c.y + c.h <= b.y || b.y + b.h <= c.y);
            }
        }
    };
    auto tap = [&](int id) {
        panel();
        for (auto b : a->boxes)
            if (b.id == id) {
                int x = win(a->win).left + b.x + b.w / 2, y = win(a->win).top - b.y - b.h / 2;
                mouse(a->win, x, y, xplm_MouseDown, nullptr);
                mouse(a->win, x, y, xplm_MouseUp, nullptr);
                return;
            }
        assert(false);
    };
    tap(82);
    assert(win(a->win).left == (1440 - W) / 2);
    int oldX = win(a->win).left, oldY = win(a->win).top;
    mouse(a->win, oldX + 120, oldY - 15, xplm_MouseDown, nullptr);
    mouse(a->win, oldX + 135, oldY - 20, xplm_MouseDrag, nullptr);
    mouse(a->win, oldX + 135, oldY - 20, xplm_MouseUp, nullptr);
    assert(win(a->win).left == oldX + 15 && win(a->win).top == oldY - 5);
    tap(81);
    assert(!win(a->win).visible && win(a->banner).visible);
    win(a->banner).handleMouseClickFunc(a->banner, 0, 0, xplm_MouseDown, nullptr);
    assert(win(a->win).visible && !win(a->banner).visible && !a->mini);
    tap(80);
    assert(!win(a->win).visible);
    a->show();
    tap(11);
    tap(5);
    tap(1);
    for (char ch : string("100.64.1.5"))
        key(a->win, ch, xplm_DownFlag, 0, nullptr, 0);
    assert(a->ip == "100.64.1.5");
    for (auto path : columnPaths)
        data[string("1-sim/ckpt/") + path + "/anim"].v = 0;
    for (auto path : dialPaths)
        data[string("sim/cockpit2/autopilot/") + path].v = 0;
    for (auto path : knobBases)
        data[string("1-sim/ckpt/mcp") + path + "Rotary/anim"].v = 0;
    for (auto path : lampNames)
        data[string("1-sim/ckpt/lamps/mcp") + path].v = 0;
    for (auto path : systemLamps)
        data[string("1-sim/ckpt/lamps/") + path].v = 0;
    data["1-sim/output/mcp/ok"].v = 1;
    data["sim/cockpit2/autopilot/altitude_dial_ft"].v = 10000;
    data["1-sim/ckpt/lamps/mcpLNAV"].v = .8;
    data["1-sim/ckpt/lamps/batteryOFF"].v = 1;
    data["1-sim/ckpt/beaconLightSwitch/anim"].v = 0;
    data.erase("1-sim/ckpt/beaconLightSwitch/stat");
    cmds["1-sim/command/beaconLightSwitch_button"] = {};
    data["1-sim/cduR/ok"].v = 1;
    data["1-sim/cduR/display/numOfLines"].v = 3;
    data["1-sim/cduR/display/numOfSymbolsInLine"].v = 4;
    auto &display = data["1-sim/cduR/display/symbols"];
    display.type = xplmType_Data;
    display.bytes = "LEGS1234WXYZ";
    CduReader reader;
    reader.bind('R');
    auto before = reader.read();
    display.bytes = "LEGS9876WXYZ";
    assert(before.compare(reader.read()).empty());
    display.bytes = "LEGS9876ABCD";
    assert(before.compare(reader.read()) == "SCRATCHPAD");
    display.bytes = "RTE 9876ABCD";
    assert(before.compare(reader.read()) == "PAGE");
    display.bytes = "RTE ";
    assert(!reader.read().scratch);
    display.bytes = "LEGS1234WXYZ";
    data["1-sim/ckpt/parkbrake/anim"].v = 1;
    cmds["1-sim/command/parkbrake_trigger"] = {};
    auto caps = a->sim.bind();
    assert(registered == 5 + int(a->s.buttons.size()));
    auto &s = a->s;
    s.common = caps;
    s.regs.resize(s.specs.size());
    s.active = s.helloSeen = true;
    s.clock.last = now();
    s.me = aircraft();
    s.pilot = a->sim.readPilot();
    assert(s.pilot.mode == 2 && s.pilot.call == "DAL456A");
    s.motion = a->sim.sample();
    assert(s.motion.deck.lamps[0] == 1 && s.motion.deck.windows[0] == 1 && s.motion.columns.mask == 63);
    assert(s.motion.systems.lamps & 1);
    assert(s.motion.systems.cdu[1].title == before.title);
    s.set(10, 1);
    assert(cmds["1-sim/command/parkbrake_trigger"].pressed == 0);
    s.set(10, 0);
    assert(cmds["1-sim/command/parkbrake_trigger"].pressed == 1);
    menu(nullptr, reinterpret_cast<void *>(8));
    assert(mockReport.find("DAL456A") == string::npos && mockReport.find(".build/fixture") == string::npos);
    menu(nullptr, reinterpret_cast<void *>(14));
    assert(a->page == 5);
    a->draw();
    menu(nullptr, reinterpret_cast<void *>(16));
    assert(a->page == 6);
    a->draw();
    menu(nullptr, reinterpret_cast<void *>(18));
    assert(a->page == 7);
    a->draw();
    menu(nullptr, reinterpret_cast<void *>(19));
    assert(a->page == 8);
    for (int tab = 0; tab <= 9; ++tab) {
        tap(40 + tab);
        assert(a->page == tab);
        panel();
    }
    tap(41);
    tap(64);
    panel();
    tap(74);
    for (int i = 1; i < 7; ++i)
        tap(76);
    panel();
    tap(75);
    tap(63);
    tap(47);
    tap(61);
    panel();
    tap(60);
    tap(48);
    std::cout
        << "Panel navigation, drag, minimize, reopen, disjoint click regions and training pages passed\n";
    s.host = false;
    int startVertices = vertices;
    s.other.stick = {.5f, -.2f, 0};
    a->until = 0;
    a->drawBanner();
    assert(vertices > startVertices + 8);
    a->page = 5;
    menu(nullptr, reinterpret_cast<void *>(15));
    assert(a->s.shareCallsign);
    menu(nullptr, reinterpret_cast<void *>(15));
    assert(!a->s.shareCallsign);
    assert(mockReport.find("VISUAL R/W") != string::npos);
    assert(mockReport.find("TOGGLE [common] beaconLightSwitch") != string::npos);
    unsigned beacon = 0;
    for (unsigned i = 0; i < s.specs.size(); i++)
        if (s.specs[i].label == "beaconLightSwitch")
            beacon = i;
    s.set(beacon, 1);
    assert(cmds["1-sim/command/beaconLightSwitch_button"].pressed == 1);
    data["1-sim/ckpt/beaconLightSwitch/anim"].v = 1;
    s.set(beacon, 1);
    assert(cmds["1-sim/command/beaconLightSwitch_button"].pressed == 1);
    // Test actual plugin menu actions with separate simulator directories.
    auto home = mockRoot;
    auto scratch = home / newCode();
    auto hostDir = scratch / "captain" / "Output" / "FMS plans";
    auto guestDir = scratch / "officer" / "Output" / "FMS plans";
    fs::create_directories(hostDir);
    fs::create_directories(guestDir);
    mockRoot = scratch / "captain";
    std::ofstream(hostDir / "dispatch.fms") << "I\n1100 Version\nCYCLE 2501\nADEP KSEA\nADES KPDX\nNUMENR "
                                               "2\n1 KSEA ADEP 400 47 -122\n1 KPDX ADES 11 45 -122\n";
    s.host = true;
    s.clock.last = now();
    auto invoke = [](uintptr_t id) { menu(nullptr, reinterpret_cast<void *>(id)); };
    invoke(10);
    assert(a->preview.ready() && a->preview.from == "KSEA");
    invoke(11);
    auto routeFile = s.route.plan.id + ".fms";
    assert(fs::is_regular_file(hostDir / routeFile) && !fs::exists(guestDir / routeFile));
    auto flight = std::move(s.route);
    s.route = {};
    s.host = false;
    mockRoot = scratch / "officer";
    while (flight.sending) {
        auto packet = flight.next(true);
        Reader in{packet};
        s.receive(in, now());
    }
    assert(s.route.plan.ready() && !fs::exists(guestDir / routeFile));
    invoke(12);
    invoke(13);
    assert(s.route.ack && a->error.find(s.route.plan.id) != string::npos);
    assert(Route::read(hostDir / routeFile).digest == Route::read(guestDir / routeFile).digest);
    auto reply = s.route.next(false);
    Reader ack{reply};
    flight.receive(ack.u8(), ack, true, now());
    assert(flight.confirmed);
    fs::remove(hostDir / routeFile);
    fs::remove(hostDir / "dispatch.fms");
    fs::remove(guestDir / routeFile);
    for (auto d : {hostDir, guestDir}) {
        fs::remove(d);
        fs::remove(d.parent_path());
        fs::remove(d.parent_path().parent_path());
    }
    fs::remove(scratch);
    mockRoot = home;
    s.route = {};
    a->until = 0;
    s.clock.last = now();
    std::cout << "FMS menus: Captain preview, share, FO explicit save and verified acknowledgement passed\n";
    s.other = s.motion;
    s.other.lat = .0001;
    s.other.thrust = {.3f, .4f};
    a->sim.t = now();
    a->sim.follow();
    assert(data[a->sim.pos + "local_z"].v == -10 && data[a->sim.throttle].vec[1] == .4f);
    auto &sim = a->sim;
    s.host = true;
    s.pf.fo = true;
    s.other.columns.value = {16, -25, 16, 16, -25, 16};
    visual.callbackFunc(0, 0, 0, nullptr);
    assert(data["1-sim/ckpt/rightYokeRoll/anim"].v == -25);
    assert(data["1-sim/ckpt/leftYokePitch/anim"].v == 16);
    s.other.columns.value[4] = 54;
    sim.afterFlightModel(now() + .03);
    auto filtered = data["1-sim/ckpt/rightYokeRoll/anim"].v;
    assert(filtered > -25 && filtered < 54);
    sim.columns[4].writable = false;
    sim.afterFlightModel(now() + .06);
    assert(data["1-sim/ckpt/rightYokeRoll/anim"].v == filtered);
    sim.columns[4].writable = true;
    s.takeControl(now());
    s.other.columns.value[4] = -70;
    sim.afterFlightModel(now() + .07);
    assert(data["1-sim/ckpt/rightYokeRoll/anim"].v == filtered);
    s.host = false;
    s.pf = {};
    sim.afterFlightModel(now() + 1.5);
    assert(data["1-sim/ckpt/rightYokeRoll/anim"].v == filtered);
    sim.observeMcp();
    data["1-sim/ckpt/mcpAltRotary/anim"].v = 20;
    data["sim/cockpit2/autopilot/altitude_dial_ft"].v = 11000;
    sim.t += .03;
    s.motion = sim.sample();
    sim.observeMcp();
    assert(s.motion.deck.moves[1].target == 11000 && s.motion.deck.moves[1].stamp == 2);
    s.other.dials[1] = 11500;
    s.other.deck.moves[1] = {3, 11500, false};
    sim.observeMcp();
    sim.t += .04;
    sim.observeMcp();
    assert(cmds["1-sim/command/mcpAltRotary_rotary+"].pressed == 1);
    data["sim/cockpit2/autopilot/altitude_dial_ft"].v = 11500;
    sim.t += .07;
    s.motion = sim.sample();
    sim.observeMcp();
    assert(!sim.knobs[1].pending && !s.motion.deck.moves[1].stamp);
    s.press(2, 0);
    assert(sim.hooks[2].remoteHeld);
    sim.t += .11;
    sim.observe();
    assert(!sim.hooks[2].remoteHeld && s.events.empty());
    s.clock.last = now();
    sim.t = now();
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
    for (int i = 0; i < 5; i++) {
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
    XPLMCommandOnce(a->keys[4]);
    assert(!s.active && xp.pressed == xp.released && !a->sim.xpKeyed && registered == 5);
    assert(!a->sim.following && a->sim.hooks.empty());
    XPLMCommandEnd(a->keys[1]);
    s.common = a->sim.bind();
    s.active = true;
    s.host = true;
    s.clock.last = now();
    s.regs.resize(s.specs.size());
    s.pilot = {1, "DAL456"};
    s.otherPilot = {2, "DAL456A"};
    XPLMCommandBegin(a->keys[1]);
    assert(a->sim.xpKeyed);
    XPluginReceiveMessage(XPLM_PLUGIN_XPLANE, XPLM_MSG_PLANE_UNLOADED, nullptr);
    assert(!s.active && registered == 5);
    assert(xp.pressed == xp.released && !a->sim.xpKeyed);
    XPLMCommandEnd(a->keys[1]);
    for (auto &c : cmds)
        assert(c.second.pressed == c.second.released);
    XPluginDisable();
    XPluginStop();
    assert(windowCount == 0 && loops == 0 && registered == 0);
    twinCockpits({"B77W", "020613", 12});
    twinCockpits({"B772", "020613", 12});
    twinCockpits({"B772", "020607", 11});
    bindingChecks();
    otherCockpits();
    std::cout << "3D knob, button duration, bounded Yoke writes, switch feedback and MCP lamp check passed\n";
    std::cout << "Mock XPLM: startup, panel, callback suppression, motion, pilot mode and cleanup passed\n";
}

#endif
