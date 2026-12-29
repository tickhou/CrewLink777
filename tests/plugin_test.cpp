// A fake XPLM for callback and read/write tests. No X-Plane process or FF code is used.
#ifdef NDEBUG
#error "The XPLM fixture requires assertions. Build this test with -UNDEBUG."
#endif
#define CREW_MOCK_CLIPBOARD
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
    bool pairInts = false;
    unsigned writes = 0;
    bool readOnly = false;
    unsigned arrayReads = 0;
};
struct FakeCommand {
    void *context = nullptr;
    XPLMCommandCallback_f call = nullptr;
    int pressed = 0, released = 0;
};
std::map<string, FakeRef> data;
std::map<string, FakeCommand> cmds;
struct FakeAccessor {
    FakeRef ref;
    XPLMGetDatavi_f read = nullptr;
    XPLMSetDatavi_f write = nullptr;
    void *reader = nullptr, *writer = nullptr;
};
static std::map<string, FakeAccessor> accessors;
static string failAccessor;
std::array<XPLMCreateWindow_t, 2> windows;
int windowCount = 0, loops = 0, draws = 0, registered = 0;
enum class StartupFailure { None, Strip, Menu, VisualLoop };
static StartupFailure failAt = StartupFailure::None;
static int pluginItems = 0, submenus = 0;
XPLMDataRef XPLMFindDataRef(const char *name) {
    auto accessor = accessors.find(name);
    if (accessor != accessors.end())
        return (XPLMDataRef)&accessor->second.ref;
    auto it = data.find(name);
    return it == data.end() ? nullptr : (XPLMDataRef)&it->second;
}
XPLMDataRef XPLMRegisterDataAccessor(const char *name, XPLMDataTypeID type, int writable,
                                    XPLMGetDatai_f, XPLMSetDatai_f, XPLMGetDataf_f, XPLMSetDataf_f,
                                    XPLMGetDatad_f, XPLMSetDatad_f, XPLMGetDatavi_f read,
                                    XPLMSetDatavi_f write, XPLMGetDatavf_f, XPLMSetDatavf_f,
                                    XPLMGetDatab_f, XPLMSetDatab_f, void *reader, void *writer) {
    assert(type == xplmType_IntArray && writable && read && write && reader && writer);
    if (failAccessor == name || XPLMFindDataRef(name))
        return nullptr;
    auto &a = accessors[name];
    a.ref.type = type;
    a.read = read;
    a.write = write;
    a.reader = reader;
    a.writer = writer;
    return (XPLMDataRef)&a.ref;
}
void XPLMUnregisterDataAccessor(XPLMDataRef r) {
    for (auto it = accessors.begin(); it != accessors.end(); ++it)
        if ((XPLMDataRef)&it->second.ref == r) {
            accessors.erase(it);
            return;
        }
    assert(false && "Unknown or duplicate accessor release");
}
FakeRef &get(XPLMDataRef ref) {
    assert(ref);
    return *reinterpret_cast<FakeRef *>(ref);
}
XPLMDataTypeID XPLMGetDataRefTypes(XPLMDataRef r) {
    return get(r).type;
}
int XPLMCanWriteDataRef(XPLMDataRef ref) {
    return !get(ref).readOnly;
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
    ++get(r).writes;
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
void XPLMSetDatab(XPLMDataRef r, void *buf, int offset, int count) {
    assert(offset == 0 && count == 64 && get(r).type == xplmType_Data);
    get(r).bytes.assign(static_cast<const char *>(buf), size_t(count));
}
int XPLMGetDatavf(XPLMDataRef r, float *to, int offset, int n) {
    assert(offset >= 0 && n + offset <= 9);
    ++get(r).arrayReads;
    std::copy_n(get(r).vec.begin() + offset, n, to);
    return n;
}
int XPLMGetDatavi(XPLMDataRef r, int *out, int offset, int count) {
    for (auto &item : accessors) {
        auto &a = item.second;
        if ((XPLMDataRef)&a.ref == r)
            return a.read(a.reader, out, offset, count);
    }
    if (get(r).pairInts && offset == 0 && count == 2) {
        out[0] = int(get(r).vec[0]);
        out[1] = int(get(r).vec[1]);
        return 2;
    }
    if (count == 14 * 24) {
        std::fill_n(out, count, int(get(r).v));
        return count;
    }
    *out = int(get(r).v);
    return 1;
}
void XPLMSetDatavi(XPLMDataRef r, int *values, int offset, int count) {
    for (auto &item : accessors) {
        auto &a = item.second;
        if ((XPLMDataRef)&a.ref == r) {
            a.write(a.writer, values, offset, count);
            return;
        }
    }
    assert(false && "Unexpected integer array write");
}
int XPLMCountFMSEntries() { return 0; }
int XPLMGetDestinationFMSEntry() { return -1; }
void XPLMGetFMSEntryInfo(int, XPLMNavType *type, char *id, XPLMNavRef *ref, int *alt, float *lat, float *lon) {
    if (type)
        *type = xplm_Nav_Unknown;
    if (id)
        *id = 0;
    if (ref)
        *ref = XPLM_NAV_NOT_FOUND;
    if (alt)
        *alt = 0;
    if (lat)
        *lat = 0;
    if (lon)
        *lon = 0;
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
    strcpy(path, mockRoot.u8string().c_str());
}
static auto aircraftFixture=std::filesystem::path(".build/fixture");
void XPLMGetNthAircraftModel(int, char *name, char *path) {
    strcpy(name, "test.acf");
    strcpy(path, (aircraftFixture/"test.acf").u8string().c_str());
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
    if (failAt == StartupFailure::VisualLoop)
        return nullptr;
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
    return reinterpret_cast<XPLMMenuID>(&pluginItems);
}
XPLMMenuID XPLMCreateMenu(const char *, XPLMMenuID, int, XPLMMenuHandler_f, void *) {
    if (failAt == StartupFailure::Menu)
        return nullptr;
    ++submenus;
    return reinterpret_cast<XPLMMenuID>(&submenus);
}
void XPLMDestroyMenu(XPLMMenuID) {
    --submenus;
}
int XPLMAppendMenuItem(XPLMMenuID menu, const char *, void *, int) {
    if (menu == XPLMFindPluginsMenu())
        ++pluginItems;
    return 0;
}
void XPLMRemoveMenuItem(XPLMMenuID menu, int) {
    assert(menu == XPLMFindPluginsMenu());
    --pluginItems;
}
XPLMCreateWindow_t &win(XPLMWindowID w) {
    return *reinterpret_cast<XPLMCreateWindow_t *>(w);
}
XPLMWindowID XPLMCreateWindowEx(XPLMCreateWindow_t *v) {
    if (failAt == StartupFailure::Strip && windowCount == 1)
        return nullptr;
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
#ifndef CREW_FIXTURE_ONLY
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
    const string com1 = captain.specs[0].path;
    data[com1] = {xplmType_Int, 121700, ""};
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
    const string rightText = "1-sim/cduR/display/symbols";
    data["1-sim/cduR/ok"].v = 1;
    data["1-sim/cduR/display/numOfLines"].v = 14;
    data["1-sim/cduR/display/numOfSymbolsInLine"].v = 24;
    data["1-sim/cduR/display/symbolsSize"] = {xplmType_IntArray, 1, ""};
    data[rightText] = {xplmType_Data, 0, pageText("MENU", "")};
    data["1-sim/cduR/display/symbolsColor"] = {xplmType_IntArray, 3, ""};
    data["1-sim/cduR/display/symbolsEffects"] = {xplmType_IntArray, 2, ""};
    const string aoa = "1-sim/anim/AOABrokenL", failedAoa = "sim/operation/failures/rel_AOA";
    data[aoa].v = 0;
    data[failedAoa].type = xplmType_Int;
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
    std::array<string,engineSlots> engineRefs;
    for (unsigned i=0;i<engineSlots;++i) {
        engineRefs[i]=string("sim/operation/failures/rel_")+engineFaults[i/2].xp+char('0'+i%2);
        data[engineRefs[i]].type=xplmType_Int;
    }
    const string runRef="sim/flightmodel/engine/ENGN_running",
                 burnRef="sim/flightmodel2/engines/engine_is_burning_fuel",
                 separationL="1-sim/anim/engineSeparationL",
                 cutoffR="1-sim/ckpt/cutoffRightLever/stat", fireR="1-sim/ckpt/engRightFireSwitchPull/anim";
    for (const auto &name : {runRef,burnRef}) {
        data[name].type=xplmType_IntArray;
        data[name].pairInts=true;
        data[name].vec[0]=data[name].vec[1]=1;
    }
    const string flame="sim/flightmodel2/engines/is_on_fire", fireAlarm="sim/cockpit2/annunciators/engine_fires";
    data[flame].type=xplmType_FloatArray;
    data[fireAlarm].type=xplmType_IntArray;
    data[fireAlarm].pairInts=true;
    data[separationL].v=data[cutoffR].v=data[fireR].v=0;
    data["1-sim/anim/engineSeparationR"].v=data["1-sim/anim/engineBrokenR"].v=0;
    data["1-sim/ckpt/cutoffLeftLever/stat"].v=data["1-sim/ckpt/engLeftFireSwitchPull/anim"].v=0;
    const string paused = "sim/time/paused";
    data[timed].type = xplmType_Int;
    data[paused].type = xplmType_Int;
    for (auto &f : {failure, scheduled, oldFailure})
        data[f].type = xplmType_Int;
    const string gpu = groundPaths[0], chock = groundPaths[1], door = groundPaths[5];
    const string chockOn = "sim/flight_controls/install_chocks",
                 chockOff = "sim/flight_controls/remove_chocks";
    const string towCmd = "BetterPushback/start", dock = "openSAM/dock_jwy", undock = "openSAM/undock_jwy";
    for (auto p : {"bp/started", "bp/connected", "bp/slave_mode", "bp/op_complete", "bp/plan_complete",
                   "opensam/api/jw/state", "opensam/jetway/status"})
        data[p].type = xplmType_Int;
    data["bp/tug_name"].type = xplmType_Data;
    data["opensam/jetway/door/status"].type = xplmType_IntArray;
    data["sim/flightmodel/engine/ENGN_N1_"].type = xplmType_FloatArray;
    cmds[towCmd] = cmds[dock] = cmds[undock] = {};
    const string stair = groundPaths[22], gpuCord = groundPaths[18], spray = groundPaths[26],
                 lamp = "1-sim/ckpt/lamps/leftBusTieISLN", broken = "1-sim/anim/engineBrokenL",
                 pack = "1-sim/ckpt/leftPackButton/stat", packCmd = "1-sim/command/leftPackButton_button",
                 temp = "1-sim/ckpt/ckptTempSwitch/stat", efb = "1-sim/command/efbRightPgUpButton_button";
    const string doorFlag = "sim/cockpit2/switches/door_open", openDoor = "sim/flight_controls/door_open_1",
                 shutDoor = "sim/flight_controls/door_close_1", cover = "1-sim/ckpt/backupWindowHeatLCover/stat",
                 guarded = "1-sim/ckpt/backupWindowHeatLSwitch/stat", keyAction = "1-sim/command/efbLeftL1Button_button",
                 sun = "1-sim/ckpt/windowFLshield/stat", gate = groundPaths[62],
                 readVolts = "sim/cockpit2/electrical/GPU_generator_volts";
    data[doorFlag].type = xplmType_IntArray;
    data[cover].v = data[guarded].v = data[sun].v = data[gate].v = 0;
    data[readVolts].v = 115;
    cmds[openDoor] = cmds[shutDoor] = cmds[keyAction] = {};
    data[stair].v = data[gpuCord].v = data[broken].v = data[lamp].v = data[pack].v = 0;
    const string busStat = "1-sim/ckpt/rightBusTieButton/stat", busAnim = "1-sim/ckpt/rightBusTieButton/anim",
                 busKey = "1-sim/command/rightBusTieButton_button",
                 crossStat = "1-sim/ckpt/fuelCenterCrossAftSwitch/stat",
                 crossKey = "1-sim/command/fuelCenterCrossAftSwitch_button",
                 hydAnim = "1-sim/ckpt/hydElecC1Button/anim", hydKey = "1-sim/command/hydElecC1Button_button";
    data[busStat].readOnly = true;
    data[crossStat].v = 0;
    data[hydAnim].v = 1;
    data[spray].v = 1;
    data[temp].v = 175;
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
    data["1-sim/cduL/display/symbolsSize"] = {xplmType_IntArray, 1, ""};
    auto otherData = data;
    otherData[busStat].readOnly = false;
    otherData[oldFailure].v = 6;
    otherData[guarded].v = 1; // Never changed on pairing.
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
    // XPLM command callbacks and frame callbacks must share the fixture clock.
    left.inputTime = right.inputTime = [&] { return t; };
    auto pin = newCode();
    captain.diagnostics.enabled = officer.diagnostics.enabled = true;
    captain.start(true, "127.0.0.1", pin, plane, left.bind(plane), t, 0);
    swapSeat();
    officer.start(false, "127.0.0.1", pin, plane, right.bind(plane), t, captain.wire.listeningPort());
    captain.nav = officer.nav = { "2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp") };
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
    // A matching COM readback must allow the other seat to retune within
    // the usual 280 ms animation guard, even right after pairing.
    assert(captain.allowed(0) && officer.allowed(0));
    data[com1].v = 125100;
    step(2);
    assert(otherData[com1].v == 125100);
    otherData[com1].v = 133500;
    step(4);
    assert(data[com1].v == 133500 && otherData[com1].v == 133500);
    const auto rev = captain.regs[0].revision;
    step(10);
    assert(rev == officer.regs[0].revision && rev == captain.regs[0].revision);
    std::cout << "Rapid COM retune after confirmed readback with no echo passed\n";
    FFTimers savedTimes;
    savedTimes.layout = fingerprint("fixture");
    savedTimes.times.assign(1225, 123456789);
    captain.timers.offer(savedTimes, t);
    step(12);
    assert(officer.timers.ready(t) && officer.timers.times == savedTimes.times);

    std::cout << "FF timer packet exchange over paired loopback passed\n";
    if (plane.xp == 12) {
        auto &cap = left.training, &fo = right.training;
        cap.toggleDamage(captain,t);
        data[aoa].v = 1;
        step(22);
        assert(otherData[failedAoa].v == 0);
        swapSeat();
        fo.toggleDamage(officer,t);
        swapSeat();
        step(22);
        assert(fo.follow.paired && cap.follow.paired && otherData[failedAoa].v == 0);
        data[aoa].v = 0;
        step(6);
        data[aoa].v = 1;
        step(8);
        assert(otherData[failedAoa].v == 0);
        step(18);
        assert(otherData[failedAoa].v == 6 && data[failedAoa].v == 0 && fo.follow.writes == 1);
        assert(otherData[aoa].v == 0);
        cap.toggleDamage(captain,t);
        data[aoa].v = 0;
        step(6);
        assert(!(fo.options & ExtraSystems::DamageFollow) && otherData[failedAoa].v == 6);
        otherData[failedAoa].v = 0; // simulated manual repair
        std::cout << plane.model << " paired FF sensor damage, baseline, confirmation, FO XP effect and manual repair passed\n";
    }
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
    // Release only those momentary keys. A blanket zero would also
    // unlatch the FO's hydraulic button, a separate real crew input.
    for (auto &action : officer.buttons)
        if (action.path == lnav || action.path == weather || action.path == page || action.path == cdu)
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
    {
        const string execPath = "1-sim/command/cduLexecButton_button",
                     execAnim = "1-sim/ckpt/cduLexecButton/anim";
        auto &a = data[symbols].bytes, &b = otherData[symbols].bytes;
        auto pushExec = [&] {
            otherData[execAnim].v = 1;
            step(4);
            otherData[execAnim].v = 0;
            step(10);
            assert(officer.live(t) && captain.live(t));
        };
        auto countExec = [&](int n) { assert(cmds[execPath].pressed == n && cmds[execPath].released == n); };
        auto same = pageText("MOD RTE 1 LEGS", "LACRE");
        same.replace(6 * 24 + 14, 10, "250/ 2500A");
        a = b = same;
        step(3);
        b = pageText("ACT RTE 1 LEGS", "LACRE"); // Changes during local push, previous sample must be used.
        pushExec();
        countExec(1);
        pushExec();
        countExec(1); // MOD and ACT
        b = same;
        b[6 * 24 + 23] = 'B';
        step(3);
        pushExec();
        countExec(1); // 2500A vs 2500B
        otherData["1-sim/cduL/display/symbolsSize"].v = data["1-sim/cduL/display/symbolsSize"].v = 2;
        step(3);
        pushExec();
        countExec(2); // predictions only
        a = b = "";
        step(3);
        pushExec();
        countExec(2);
        a = b = same;
        pushExec();
        countExec(2); // no valid prior frame
        pushExec();
        countExec(3);
        a = b = pageText("", "");
        step(3);
        pushExec();
        countExec(3);
        std::cout << "EXEC paired MOD to ACT, stale, missing, blank and limits passed" << std::endl;
    }
    {
        // Two pilots touch different CDUs in the same frame. The fixture
        // supplies FF's display response only after checking the actual commands.
        const string lLegs = "1-sim/command/cduLlegsButton_button";
        const string rInit = "1-sim/command/cduRinitButton_button";
        const string lAnim = "1-sim/ckpt/cduLlegsButton/anim";
        const string rAnim = "1-sim/ckpt/cduRinitButton/anim";
        const string rExec = "1-sim/command/cduRexecButton_button";
        const string rExecAnim = "1-sim/ckpt/cduRexecButton/anim";
        const auto center = data[centerText].bytes;
        const int previous = cmds[cdu].pressed;
        data[lAnim].v = otherData[rAnim].v = 1;
        step(4);
        data[lAnim].v = otherData[rAnim].v = 0;
        step(8);
        assert(otherCommands[lLegs].pressed == 1 && otherCommands[lLegs].released == 1);
        assert(cmds[rInit].pressed == 1 && cmds[rInit].released == 1);
        assert(!cmds[lLegs].pressed && !otherCommands[rInit].pressed && cmds[cdu].pressed == previous);
        for (auto &path : {"1-sim/command/cduLinitButton_button", "1-sim/command/cduBinitButton_button",
                           "1-sim/command/cduBlegsButton_button"})
            assert(!cmds[path].pressed && !otherCommands[path].pressed);
        const auto legs = pageText("ACT RTE 1 LEGS", "LACRE");
        auto perf = pageText("PERF INIT", "");
        perf.replace(24 + 17, 7, "CRZ ALT");
        perf.replace(2 * 24 + 19, 5, "FL350");
        data[symbols].bytes = otherData[symbols].bytes = legs;
        data[rightText].bytes = otherData[rightText].bytes = perf;
        step(8);
        auto checkSeats = [&](string issue) {
            for (auto *seat : {&captain, &officer}) {
                auto &here = seat->motion.systems;
                auto &peer = seat->other.systems;
                assert(here.cdu[0].title && here.cdu[1].title && here.cdu[0].title != here.cdu[1].title);
                assert(here.cdu[0].fixes && here.cdu[1].fields);
                assert(here.cdu[0].compare(peer.cdu[0]).empty());
                assert(here.cdu[1].compare(peer.cdu[1]) == issue);
                assert(here.cdu[2].compare(peer.cdu[2]).empty());
                assert(here.compare(peer) == (issue.empty() ? string{} : "CDU R " + issue));
            }
            assert(data[symbols].bytes == legs && otherData[symbols].bytes == legs);
            assert(data[centerText].bytes == center && otherData[centerText].bytes == center);
        };
        checkSeats("");
        otherData[rightText].bytes.replace(2 * 24 + 19, 5, "FL370");
        step(8);
        checkSeats("PERF INIT");
        if (plane.xp == 12) {
            auto &send = captain.mirror, &recv = officer.mirror;
            recv.select(1);
            step(18);
            assert(!recv.view(t));
            send.select(0);
            step(18);
            assert(!recv.view(t));
            send.select(1);
            step(22);
            auto screen = recv.view(t);
            assert(screen && string(screen->symbols.data(), 336) == perf);
            assert(screen->colors[51] == 3 && screen->effects[51] == 2);
            assert(recv.differences(t) == (1<<2));
            checkSeats("PERF INIT");
            assert(otherData[rightText].bytes.substr(2*24+19,5) == "FL370");
            auto progress = pageText("PROGRESS 1/3","ETA 1523Z FUEL 22.1");
            data[rightText].bytes = progress;
            data[rightText].bytes.replace(13*24,6,"SECRET");
            step(19);
            screen = recv.view(t);
            assert(screen && string(screen->symbols.data(),336)==progress && recv.differences(t)==-1);
            data[rightText].bytes = pageText("ACARS","PRIVATE");
            step(4);
            assert(!recv.view(t));
            data[rightText].bytes = perf;
            step(20);
            assert(recv.view(t));
            data["1-sim/cduR/ok"].v = 0;
            step(5);
            assert(!recv.view(t));
            data["1-sim/cduR/ok"].v = 1;
            step(20);
            assert(recv.view(t));
            assert(captain.canStartKeys(t) && officer.canStartKeys(t));
            assert(Simulator::terminalLabel(2,6)=="CDU B RK1");
            for (unsigned unit=0;unit<3;++unit) {
                std::set<string> unique;
                for (unsigned key=0;key<64;++key) {
                    auto label = Simulator::terminalLabel(unit,key);
                    assert(unique.insert(label).second && cduExecUnit(label)<0);
                    assert(std::count_if(captain.buttons.begin(),captain.buttons.end(),
                                         [&](auto &a){return a.label==label;})==1);
                }
            }
            assert(Simulator::terminalLabel(3,0).empty() && Simulator::terminalLabel(0,64).empty());
            const string prog="1-sim/command/cduRprogButton_button", one="1-sim/command/cduR1Button_button";
            const string lineKey="1-sim/command/cduRLK3_button";
            captain.startKeys(t);
            step(10);
            assert(!officer.queueKey(13,t) && !captain.pairedKeys);
            officer.startKeys(t);
            step(21);
            assert(captain.pairedKeys && officer.pairedKeys && right.following && !left.following);
            bool refused = false;
            try { officer.control(t); } catch (const std::exception &) { refused=true; }
            assert(refused && !officer.requestFO && !captain.pf.fo);
            assert(officer.queueKey(13,t) && !officer.queueKey(13,t));
            step(12);
            assert(cmds[prog].pressed==1 && cmds[prog].released==1 && !otherCommands[prog].pressed);
            assert(officer.shared.accepted()==1 && captain.shared.accepted()==1);
            // FF accepts the request on the CAPT computer. Only its resulting screen travels back.
            data[rightText].bytes=progress;
            step(22);
            assert(recv.view(t) && string(recv.view(t)->symbols.data(),336)==progress);
            assert(otherData[rightText].bytes.substr(2*24+19,5)=="FL370");
            assert(officer.queueKey(49,t));
            data[rightText].bytes[312]='A'; // unseen scratchpad changed in transit
            step(21);
            assert(cmds[one].pressed==0 && officer.shared.rejected()==1 && !officer.shared.scratchEmpty(t));
            data[rightText].bytes[312]=' ';
            step(18);
            assert(officer.shared.scratchEmpty(t) && officer.queueKey(49,t));
            step(20);
            assert(cmds[one].pressed==1 && !otherCommands[one].pressed);
            assert(captain.remoteEntry);
            // Even a fresh grant must not submit a hidden entry typed by CAPT.
            data[rightText].bytes[312]='9';
            step(18);
            assert(officer.queueKey(2,t));
            step(18);
            assert(!cmds[lineKey].pressed && officer.shared.rejected()==2);
            data[rightText].bytes[312]='1';
            step(18);
            assert(officer.queueKey(49,t));
            step(18);
            assert(cmds[one].pressed==2 && !otherCommands[one].pressed);
            data[rightText].bytes[312]=' ';
            auto flight = progress;
            flight.replace(6*24,12,"<REQUEST    ");
            data[rightText].bytes=flight;
            step(18);
            assert(officer.queueKey(2,t));
            step(18);
            assert(!cmds[lineKey].pressed && officer.shared.rejected()==3);
            data[rightText].bytes=perf;
            step(18);
            assert(officer.queueKey(6,t)); // visible CRZ ALT
            step(17);
            assert(cmds["1-sim/command/cduRRK1_button"].pressed==1);
            assert(!otherCommands["1-sim/command/cduRRK1_button"].pressed);
            const int beforeKeys = cmds[rInit].pressed;
            otherData[rAnim].v = 1;
            step(5);
            otherData[rAnim].v = 0;
            step(10);
            assert(cmds[rInit].pressed==beforeKeys);
            // Captain veto wins even if a fresh FO key was queued.
            assert(officer.queueKey(13,t));
            captain.endKeys(t);
            step(20);
            assert(cmds[prog].pressed==1 && !captain.pairedKeys && !officer.pairedKeys &&
                   captain.shared.selected()<0 && officer.shared.selected()<0);
            checkSeats("PERF INIT");
            std::cout << plane.model << " CAPT-only FMC edits, FO display return, per-unit isolation, prompts and veto passed" << std::endl;
            send.select(-1);
            step(4);
            assert(!recv.view(t));
            recv.select(-1);
            step(4);
            checkSeats("PERF INIT");
            std::cout << plane.model << " CAPT results, matching units, FO row differences, privacy and power-off passed\n";
        }
        auto pushRight = [&] {
            otherData[rExecAnim].v = 1;
            step(4);
            otherData[rExecAnim].v = 0;
            step(10);
        };
        pushRight();
        assert(!cmds[rExec].pressed && left.warning.find("CDU R") != string::npos);
        assert(captain.diagnostics.blocked[1] == 1 && !officer.diagnostics.blocked[1]);
        assert(string(captain.diagnostics.skipped) == "R_EXEC" && officer.diagnostics.tx > 0);
        BugSample logEntry;
        logEntry.capture(captain, left, t);
        assert(logEntry.line().find("cdu_r=perf_init") != string::npos);
        assert(logEntry.line().find("exec_r=1") != string::npos);
        assert(logEntry.line().find("FL350") == string::npos);
        otherData[rightText].bytes = perf;
        step(8);
        checkSeats("");
        pushRight();
        assert(cmds[rExec].pressed == 1 && cmds[rExec].released == 1 && !otherCommands[rExec].pressed);
        checkSeats("");
        std::cout << "Independent left LEGS and right PERF INIT, center untouched, right-only EXEC guard passed"
                  << std::endl;
    }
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
    // FO reverses before the first range step appears on the Captain's panel.
    otherData[selector].v = 2;
    step(6);
    assert(cmds[raise].pressed == 6 && data[selector].v == 1);
    otherData[selector].v = 1;
    step(6);
    assert(left.detents[rangeIndex].busy() && cmds[raise].pressed == 6 && cmds[lower].pressed == 3);
    rangeResponds = true;
    data[selector].v = 2; // delayed first detent
    step(12);
    assert(!left.detents[rangeIndex].busy() && cmds[raise].pressed == 6 && cmds[lower].pressed == 4);
    assert(data[selector].v == 1 && otherData[selector].v == 1 &&
           left.switchMotion[rangeIndex].seen == 3);
    std::cout << "FO EFIS range rapid return with delayed Captain feedback passed\n";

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
    data[Simulator::stationPath].vec = {10500, 19500};
    data[Simulator::cgPath].v = .46;
    step(98);
    assert(!right.rejected && right.loadCandidate.empty());
    assert(otherData[Simulator::stationPath].vec == data[Simulator::stationPath].vec);
    assert(std::abs(otherData[Simulator::cgPath].v - .46) < .001);
    // CG-only correction never requires writable station slots.
    right.ref(Simulator::stationPath).writable = false;
    data[Simulator::cgPath].v = .52;
    step(66);
    assert(std::abs(otherData[Simulator::cgPath].v - .52) < .001);
    right.ref(Simulator::stationPath).writable = true;
    right.limits.stations[0] += 100;
    data[Simulator::stationPath].vec = {12000, 18000};
    step(40);
    assert(otherData[Simulator::stationPath].vec[0] == 10500 && right.loadCandidate == "CHECK FF LOAD LAYOUT");
    right.limits.stations[0] -= 100;
    step(65);
    assert(otherData[Simulator::stationPath].vec == data[Simulator::stationPath].vec);
    // A 3 kg rollback used to be accepted even though it retriggered a write.
    auto kg = data[Simulator::tankPath].vec[0];
    data[Simulator::tankPath].vec[0] = kg + 3;
    for (int i = 0; i < 100; i++) {
        otherData[Simulator::tankPath].vec[0] = kg;
        step(1);
    }
    assert(right.rejected == 2 && right.loadProblem == "FF LOAD WRITE REJECTED");
    data[Simulator::tankPath].vec[0] = kg;
    step(40);
    assert(!right.rejected && right.loadCandidate.empty());
    std::cout << "Load tests: CG, payload, tanks, gross, station layout, flight lock and bounded readback passed\n";
    data[door].v = 1;
    step(4);
    assert(officer.motion.extra.diff(officer.other.extra) == "DOOR L1" && otherData[door].v == 0);
    data[door].v = 0;
    step(6);
    data[stair].v = .72;
    data[gpuCord].v = .75;
    data[lamp].v = data[broken].v = 1;
    data[temp].v = 188;
    otherData[pack].v = 1;
    step(12);
    assert(!officer.other.extra.ramp.on(18) && !officer.other.extra.ramp.on(26));
    assert(officer.other.extra.positions.at(22) == 72 && otherData[stair].v == 0);
    assert(officer.other.extra.damage.on(8) && officer.other.extra.overhead.on(2));
    assert(otherData[broken].v == 0 && otherData[lamp].v == 0);
    assert(data[pack].v == 1 && !cmds[packCmd].pressed && otherData[temp].v == 188);
    data[lamp].v = data[broken].v = 0;
    data[gpuCord].v = 1;
    data[spray].v = 0;
    XPLMCommandOnce(XPLMFindCommand(efb.c_str()));
    step(6);
    assert(officer.other.extra.ramp.on(18) && officer.other.extra.ramp.on(26) && !otherCommands[efb].pressed);
    auto opt = [&](uint8_t feature) {
        left.training.toggle(captain, feature, t);
        swapSeat();
        right.training.toggle(officer, feature, t);
        swapSeat();
        step(5);
    };
    auto both = [&](uint8_t bit) {
        left.training.option(captain, bit, t);
        swapSeat();
        right.training.option(officer, bit, t);
        swapSeat();
        step(5);
    };
    assert(!data[guarded].v && otherData[guarded].v == 1);
    both(ExtraSystems::Guarded);
    assert(!data[guarded].v && otherData[guarded].v == 1);
    data[guarded].v = 1;
    step(3);
    data[guarded].v = 0;
    step(5);
    assert(otherData[guarded].v == 1); // cover still closed
    data[cover].v = 1;
    step(15);
    assert(otherData[cover].v == 1);
    data[guarded].v = 1;
    step(14);
    data[guarded].v = 0;
    step(14);
    assert(otherData[guarded].v == 0);
    otherData[guarded].v = 1;
    step(14);
    assert(data[guarded].v == 1);
    data[cover].v = 0;
    step(14);
    assert(otherData[cover].v == 0);
    both(ExtraSystems::Guarded);
    otherData[sun].v = -.38;
    step(15);
    assert(std::abs(data[sun].v + .38) < .002);
    otherData[readVolts].v = 81;
    step(18);
    assert(!left.readingMonitor.differs(10));
    step(59);
    assert(left.readingMonitor.differs(10) && right.readingMonitor.differs(10) &&
           otherData[readVolts].v == 81 && data[readVolts].v == 115);
    otherData[readVolts].v = 115;
    step(12);
    assert(!left.readingMonitor.differs(10));
    if (plane.xp == 12) {
        data[doorFlag].v = 1;
        step(5);
        both(ExtraSystems::Doors);
        assert(!otherCommands[openDoor].pressed); // no initial actuation
        data[doorFlag].v = 0;
        step(5);
        assert(!otherCommands[shutDoor].pressed);
        data[doorFlag].v = 1;
        step(6);
        assert(otherCommands[openDoor].pressed == 1 && otherData[door].v == 0);
        otherData[doorFlag].v = 1;
        step(6);
        data[doorFlag].v = 0;
        step(55);
        assert(otherCommands[shutDoor].pressed == 1 && !cmds[openDoor].pressed);
        assert(right.training.doors.message.find("No switch") != string::npos);
        otherData[doorFlag].v = 0;
        step(5);
        both(ExtraSystems::Doors);
    } else {
        bool rejected = false;
        try { left.training.option(captain, ExtraSystems::Doors, t); }
        catch (const std::exception &) { rejected = true; }
        assert(rejected);
    }
    opt(ExtraSystems::Efb);
    XPLMCommandOnce(XPLMFindCommand(keyAction.c_str()));
    step(6);
    assert(!otherCommands[keyAction].pressed);
    left.training.option(captain, ExtraSystems::Actions, t);
    step(6);
    XPLMCommandOnce(XPLMFindCommand(keyAction.c_str()));
    step(6);
    assert(!otherCommands[keyAction].pressed);
    swapSeat();
    right.training.option(officer, ExtraSystems::Actions, t);
    swapSeat();
    step(6);
    XPLMCommandOnce(XPLMFindCommand(keyAction.c_str()));
    step(8);
    assert(otherCommands[keyAction].pressed == 1 && otherCommands[keyAction].released == 1);
    officer.actionUntil = t;
    step(6);
    XPLMCommandOnce(XPLMFindCommand(keyAction.c_str()));
    step(8);
    assert(otherCommands[keyAction].pressed == 1 && !(right.training.options & ExtraSystems::Actions));
    std::cout << "Extended EFB session, guards, shield, readbacks and door permissions passed\n";
    opt(ExtraSystems::Visual);
    XPLMCommandOnce(XPLMFindCommand(efb.c_str()));
    step(15);
    assert(otherCommands[efb].pressed == 1 && otherCommands[efb].released == 1);
    assert(std::abs(otherData[stair].v - .72) < .01 && right.training.displayed == 1);
    assert(officer.motion.extra.positions.at(22) == 0 && otherData[gpuCord].v == 0);
    data[gate].v = .58;
    step(14);
    assert(std::abs(otherData[gate].v - .58) < .01 && officer.motion.extra.positions.at(62) == 0);
    data[gate].v = 0;
    data[paused].v = 1;
    step(4);
    assert(otherData[stair].v == 0 && !right.training.displayed);
    data[paused].v = 0;
    step(10);
    otherData[stair].v = .2;
    opt(ExtraSystems::Visual);
    assert(std::abs(otherData[stair].v - .2) < .001);
    opt(ExtraSystems::Efb);
    data[stair].v = otherData[stair].v = data[gpuCord].v = 0;
    data[spray].v = 1;
    step(8);
    std::cout << "FF latches, temperature, damage, EFB consent and isolated ground animations passed\n";
    // FO has a writable bus tie, CAPT has read-only feedback plus a
    // native command. FF would provide the physical response at CAPT.
    otherData[busStat].v = otherData[busAnim].v = 1;
    data[crossStat].v = 1;
    step(5);
    assert(cmds[busKey].pressed == 1 && data[busStat].v == 0 && otherData[crossStat].v == 1);
    data[busStat].v = data[busAnim].v = 1;
    step(14);
    data[busStat].v = data[busAnim].v = 0;
    otherData[crossStat].v = 0;
    step(14);
    assert(otherData[busStat].v == 0 && data[crossStat].v == 0);
    assert(cmds[busKey].pressed == 1 && !otherCommands[busKey].pressed &&
           !cmds[crossKey].pressed && !otherCommands[crossKey].pressed);
    // With no state interface, a mouse can depress a latched button
    // beyond 1. A second build reports only the next stable endpoint.
    assert(!otherCommands[hydKey].pressed);
    data[hydAnim].v = 1.5;
    step(3);
    data[hydAnim].v = 0;
    step(7);
    assert(otherCommands[hydKey].pressed == 1 && otherCommands[hydKey].released == 1);
    data[hydAnim].v = 1;
    step(10);
    assert(otherCommands[hydKey].pressed == 2 && otherCommands[hydKey].released == 2 &&
           !cmds[hydKey].pressed);
    std::cout << "FF bus tie readback, dual fuel crossfeed and hydraulic push animation passed\n";
    auto denied = [](auto fn) {
        bool caught = false;
        try { fn(); } catch (const std::exception &) { caught = true; }
        assert(caught);
    };
    auto bridges = [&](int state) {
        for (auto d : {&data, &otherData}) {
            (*d)["opensam/api/jw/state"].v = state;
            (*d)["opensam/jetway/status"].v = state == 4 ? 1 : state == 6 ? 2 : -1;
            (*d)["opensam/jetway/door/status"].v = state == 6;
        }
        step(6);
    };
    bridges(4);
    if (plane.xp == 12) {
        for (bool automatic : {false, true}) {
            left.jetways.toggle(captain, t, automatic);
            swapSeat();
            right.jetways.toggle(officer, t, automatic);
            swapSeat();
            step(5);
        }
        data["sim/flightmodel/engine/ENGN_N1_"].vec[1] = 25;
        step(65);
        assert(!cmds[dock].pressed && !otherCommands[dock].pressed);
        data["sim/flightmodel/engine/ENGN_N1_"].vec[1] = 0;
        step(68);
        assert(cmds[dock].pressed == 1 && !otherCommands[dock].pressed);
        data["opensam/api/jw/state"].v = 5;
        data["opensam/jetway/status"].v = -1;
        step(9);
        assert(otherCommands[dock].pressed == 1);
        bridges(6);
        step(125);
        assert(captain.other.extra.bridge.doors == 1 && captain.other.extra.blockedForTow());
        left.jetways.issue(captain, t, false);
        data["opensam/api/jw/state"].v = 7;
        data["opensam/jetway/status"].v = -1;
        step(9);
        assert(cmds[undock].pressed == 1 && otherCommands[undock].pressed == 1);
        bridges(4);
        assert(!officer.other.extra.blockedForTow());
        left.jetways.toggle(captain, t, false);
        step(8);
        assert(!officer.other.extra.bridge.consent);
        std::cout << "XP12 openSAM auto-dock, CAPT-first, engine gate, door status and undock passed\n";
    } else
        assert(!captain.motion.extra.bridge.capable);
    // Synthetic, identical local tug inventories. No BP binary is loaded.
    left.bp.library = 12;
    right.bp.library = 13;
    step(6);
    denied([&]{ left.training.toggle(captain, ExtraSystems::Tow, t); });
    right.bp.library = 12;
    data[door].v = 1;
    step(7);
    denied([&]{ left.training.toggle(captain, ExtraSystems::Tow, t); });
    data[door].v = 0;
    step(7);
    opt(ExtraSystems::Tow);
    assert(captain.other.extra.bp.has(TugState::Armed) && otherData["bp/slave_mode"].v == 1);
    denied([&]{ officer.control(t); });
    data["bp/started"].v = 1;
    data["bp/tug_name"].bytes = "../AST-1X.tug";
    step(10);
    assert(!otherCommands[towCmd].pressed && !otherData["bp/started"].v);
    data["bp/tug_name"].bytes = "AST-1X.tug";
    step(6);
    assert(otherCommands[towCmd].pressed == 1 && otherData["bp/tug_name"].bytes.c_str() == string("AST-1X.tug"));
    otherData["bp/started"].v = 1;
    data["bp/connected"].v = otherData["bp/connected"].v = 1;
    data["bp/plan_complete"].v = 1;
    data[brake].v = 0;
    step(9);
    assert(otherData["bp/plan_complete"].v == 1 && otherCommands[towCmd].pressed == 1 && right.following);
    assert(otherData["bp/slave_mode"].v == 1 && data["bp/slave_mode"].v == 0);
    data[brake].v = 1;
    data["bp/op_complete"].v = 1;
    step(6);
    assert(otherData["bp/op_complete"].v == 1);
    data["bp/started"].v = data["bp/connected"].v = 0;
    step(5);
    assert(otherData["bp/slave_mode"].v == 1 && right.bp.closing);
    otherData["bp/started"].v = otherData["bp/connected"].v = 0;
    step(9);
    assert(!right.bp.owns && !otherData["bp/slave_mode"].v && !(left.training.consent & ExtraSystems::Tow));
    assert(!cmds[towCmd].pressed && otherCommands[towCmd].pressed == 1);
    data["bp/op_complete"].v = 0;
    opt(ExtraSystems::Tow);
    data["bp/started"].v = 1;
    step(4);
    assert(otherCommands[towCmd].pressed == 2);
    otherData["bp/started"].v = 1;
    step(5);
    right.release();
    assert(right.bp.closing && otherData["bp/slave_mode"].v == 1 &&
           otherData["bp/op_complete"].v == 1 && data["bp/op_complete"].v == 0);
    data["bp/started"].v = otherData["bp/started"].v = 0;
    right.bp.retire();
    step(7);
    assert(!right.bp.owns && otherData["bp/slave_mode"].v == 0);
    assert(!cmds[towCmd].pressed && otherCommands[towCmd].pressed == 2);
    otherData["bp/slave_mode"].v = 1;
    step(6);
    denied([&]{ left.training.toggle(captain, ExtraSystems::Tow, t); });
    right.release();
    assert(otherData["bp/slave_mode"].v == 1); // not owned by CrewLink
    otherData["bp/slave_mode"].v = 0;
    step(5);
    std::cout << "BP compatible tugs, one start, handoff lock, plan, brake, stop and idle restore passed\n";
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
    swapSeat();
    auto candidate = right.training.cb.resetCandidate(officer, t);
    assert(candidate < Breakers::count);
    denied([&]{ right.training.cb.confirmReset(officer, candidate + 1, t); });
    right.training.cb.confirmReset(officer, candidate, t);
    denied([&]{ right.training.cb.confirmReset(officer, candidate, t); });
    swapSeat();
    assert(otherCommands[cbOff].pressed == 1);
    otherData[cb].v = 0;
    step(33);
    assert(right.training.cb.result.find("reset") != string::npos);
    otherData[cb].v = 1;
    step(5);
    assert(!cmds[cbOn].pressed);
    both(ExtraSystems::ReverseCB);
    assert(!cmds[cbOn].pressed);
    otherData[cb].v = 0;
    step(7);
    otherData[cb].v = 1;
    step(5);
    assert(cmds[cbOn].pressed == 1 && otherCommands[cbOn].pressed == 1);
    data[cb].v = 1;
    step(35);
    assert(otherCommands[cbOn].pressed == 1 && left.training.cb.mirrored.on(candidate));
    otherData[cb].v = 0;
    step(6);
    assert(!cmds[cbOff].pressed && left.training.cb.resetCandidate(captain, t) == candidate);
    left.training.cb.confirmReset(captain, candidate, t);
    data[cb].v = 0;
    step(36);
    assert(cmds[cbOff].pressed == 1 && otherCommands[cbOff].pressed == 1);
    both(ExtraSystems::ReverseCB);
    std::cout << "Opt-in FO to CAPT breaker pull, local reset confirmation and no echo passed\n";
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
    if (plane.xp == 12) {
        auto &host = left.training.engines, &guest = right.training.engines;
        auto enableBoth = [&] {
            assert(EngineLink::canArm(captain,t) && EngineLink::canArm(officer,t));
            host.toggle(captain,t);
            step(6);
            assert(!host.paired && !guest.armed);
            guest.toggle(officer,t);
            step(12);
            assert(host.paired && guest.paired);
        };
        // The generic XP channel is also active. A pre-existing failure is left alone.
        data[engineRefs[5]].v = 6;
        enableBoth();
        assert(otherData[engineRefs[5]].v == 0);
        data[engineRefs[5]].v = 0;
        step(12);
        for (unsigned i=0;i<engineSlots;++i) {
            auto &f = data[engineRefs[i]], &g = otherData[engineRefs[i]];
            unsigned before = g.writes;
            f.v = 6;
            step(6);
            assert(g.v == 0 && g.writes == before);
            step(22);
            assert(g.v == 6 && g.writes == before+1 && guest.owned == EngineFrame::bit(i));
            assert(captain.other.extra.engines.applied == EngineFrame::bit(i));
            f.v = 0;
            step(11);
            assert(g.v == 0 && g.writes == before+2 && !guest.owned);
        }
        assert(guest.writes == engineSlots && !host.writes);
        auto &local = otherData[engineRefs[2]];
        const unsigned before = local.writes;
        data[engineRefs[2]].v = 6;
        step(5);
        local.v = 6; // FO's own native event wins, even while the update is pending.
        step(22);
        data[engineRefs[2]].v = 0;
        step(12);
        assert(local.v == 6 && local.writes == before && !guest.owned);
        local.v = 3;
        data[engineRefs[2]].v = 6;
        step(22);
        assert(local.v == 3 && local.writes == before);
        data[engineRefs[2]].v = local.v = 0;
        step(11);
        data[ground].v = otherData[ground].v = 0;
        step(104);
        assert(captain.motion.extra.engines.lossKnown == 3);
        data[fireAlarm].vec[0] = 1; // isolated annunciator test
        step(50);
        assert(!guest.owned && guest.writes==engineSlots);
        data[fireAlarm].vec[0] = 0;
        step(8);
        data[flame].vec[0]=.7f; step(4);
        data[fireAlarm].vec[0]=1;
        step(25);
        assert(!guest.owned);
        step(20);
        assert(guest.owned==EngineFrame::bit(4) && guest.writes==engineSlots+1);
        data[flame].vec[0]=data[fireAlarm].vec[0]=0;
        step(10);
        assert(!guest.owned && otherData[engineRefs[4]].v==0);
        const unsigned count = guest.writes;
        data[broken].v = 1;
        step(48);
        data[broken].v = 0;
        assert(guest.writes == count);
        data[separationL].v = .4;
        step(6);
        data[separationL].v = 1;
        step(18);
        assert(!guest.owned);
        step(30);
        assert(guest.owned == EngineFrame::bit(6) && otherData[engineRefs[6]].v==6);
        data[separationL].v = 0;
        step(9);
        assert(!guest.owned && otherData[engineRefs[6]].v==0);
        auto power = [&](int v) { data[runRef].vec[1] = data[burnRef].vec[1] = float(v); };
        power(0);
        step(17);
        assert(!guest.owned);
        step(32);
        assert(guest.owned == EngineFrame::bit(1) && otherData[engineRefs[1]].v==6);
        assert(guest.writes == count + 2 && otherData[engineRefs[0]].v==0);
        power(1);
        step(100);
        assert(!guest.owned && otherData[engineRefs[1]].v==0);
        // A short glitch, a missing readback, a lever cut or a fire handle
        // must not replicate an uncommanded shutdown.
        power(0); step(8); power(1); step(100);
        data[runRef].vec[1] = -1; step(3);
        power(0); step(46); power(1); step(100);
        for(auto &ref : {cutoffR,fireR}) {
            data[ref].v = 1;
            power(0); step(46);
            data[ref].v = 0;
            power(1); step(100);
        }
        assert(guest.writes == count + 2);
        // Simultaneous independent FF shutdowns need no extra XP failure.
        otherData[runRef].vec[1] = otherData[burnRef].vec[1] = 0;
        power(0); step(46);
        assert(!guest.owned && guest.writes == count + 2);
        power(1); otherData[runRef].vec[1] = otherData[burnRef].vec[1] = 1;
        step(100);
        // Prefer a specific fault that arrived during loss detection.
        power(0); step(11);
        data[engineRefs[3]].v = 6;
        step(40);
        assert(guest.owned == EngineFrame::bit(3) && guest.writes == count+3);
        host.toggle(captain,t);
        step(10);
        assert(!guest.armed && !guest.owned && otherData[engineRefs[3]].v==0);
        power(1); data[engineRefs[3]].v=0;
        data[ground].v = otherData[ground].v = 1;
        step(18);
        // Engine-only mode works with the general failure channel disabled.
        left.training.toggle(captain, ExtraSystems::Faults,t);
        right.training.toggle(officer, ExtraSystems::Faults,t);
        step(12);
        enableBoth();
        for(unsigned i=0;i<6;++i) data[engineRefs[i]].v=6;
        step(22);
        assert(!guest.owned && guest.writes==0);
        for(unsigned i=0;i<6;++i) data[engineRefs[i]].v=0;
        step(10);
        data[engineRefs[4]].v=6;
        data[engineRefs[3]].v=6;
        step(25);
        assert(guest.owned==(EngineFrame::bit(4)|EngineFrame::bit(3)) && guest.writes==2);
        // Local reset takes priority and will not be undone by a repeated frame.
        otherData[engineRefs[3]].v=0;
        step(25);
        assert(guest.writes==2 && guest.owned==EngineFrame::bit(4));
        guest.toggle(officer,t);
        step(12);
        assert(otherData[engineRefs[4]].v==0 && !host.armed && !guest.armed);
        data[engineRefs[4]].v=data[engineRefs[3]].v=0;
        left.training.toggle(captain, ExtraSystems::Faults,t);
        right.training.toggle(officer, ExtraSystems::Faults,t);
        step(18);
        std::cout << plane.model << " engine link / 12 XP events, FF separation, loss, native precedence and cleanup passed\n";
    }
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
void otherCockpit(const Identity &plane) {
    data.clear();
    cmds.clear();
    Session captain, officer;
    Simulator left(captain), right(officer);
    const auto actions = aircraftActions(plane);
    constexpr const char *vendorCommands[] = {"AirbusFBW/PushHDGSel", "laminar/B738/autopilot/hdg_sel_press",
                                              "1-sim/command/mcpLnavButton_button"};
    if (plane.generic()) {
        assert(plane.xp == 12 && !plane.ff() && actions.size() >= 2);
        assert(actions[0].path == "sim/autopilot/heading_down" && actions[1].path == "sim/autopilot/heading_up");
        for (const auto &action : actions)
            assert(action.path.rfind("sim/", 0) == 0 && action.button.empty() && !action.efbNav);
        for (const auto &field : aircraftFields(plane))
            assert(field.path.rfind("sim/", 0) == 0 &&
                   (field.alternate.empty() || field.alternate.rfind("sim/", 0) == 0));
        for (auto path : vendorCommands)
            cmds[path] = {};
    }
    for (const auto &action : actions)
        cmds[action.path] = {};
    for (auto axis :
         {"local_x", "local_y", "local_z", "local_vx", "local_vy", "local_vz", "P", "Q", "R"})
        data[left.pos + axis].type = xplmType_Double;
    data[left.pos + "q"] = {xplmType_FloatArray, 0, "", {1, 0, 0, 0}};
    data[left.throttle] = {xplmType_FloatArray, 0, "", {.42f, .63f, .34f, .88f, .97f}};
    data["sim/flightmodel/engine/ENGN_N1_"] = {xplmType_FloatArray, 0, "", {11, 22, 33, 44, 55}};
    const string com = "sim/cockpit2/radios/actuators/com1_frequency_hz_833";
    const string beacon = "sim/cockpit2/switches/beacon_on";
    if (plane.generic()) {
        data[com] = {xplmType_Int, 121700, ""};
        data[beacon] = {xplmType_Int, 0, ""};
        data["AirbusFBW/FD1Engage"].v = 1;
        data["sim/cockpit2/EFIS/map_range"].v = 4;
    }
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
    others[left.throttle].vec = {.18f, .21f, .22f, .23f, .24f};
    if (plane.generic()) {
        others[com].v = 126600;
        others["AirbusFBW/FD1Engage"].v = 0;
        others["sim/cockpit2/EFIS/map_range"].v = 2;
    }
    const auto originalLeft = data[left.throttle].vec;
    const auto originalRight = others[left.throttle].vec;
    auto checkThrottle = [&](const auto &source, const auto &target, const auto &prior) {
        for (size_t i = 0; i < target.size(); ++i)
            assert(target[i] == (i < size_t(plane.engineCount()) ? source[i] : prior[i]));
    };
    others[mixture].vec[1] = .33f;
    others[Simulator::tankPath].vec[0] = 330;
    auto otherCommands = cmds;
    auto swap = [&] {
        data.swap(others);
        cmds.swap(otherCommands);
    };
    double t = now();
    left.inputTime = right.inputTime = [&] { return t; };
    string code = newCode();
    auto caps = left.bind(plane);
    captain.start(true, "127.0.0.1", code, plane, caps, t, 0);
    swap();
    auto rightCaps = right.bind(plane);
    officer.start(false, "127.0.0.1", code, plane, rightCaps, t,
                  captain.wire.listeningPort());
    if (plane.checkXPNav())
        captain.nav = officer.nav = {"", "", "2501", {}, fingerprint("xp"), fingerprint("cifp")};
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
    checkThrottle(originalLeft, others[left.throttle].vec, originalRight);
    assert(officer.other.systems.n1[0] == 11 &&
           officer.other.systems.n1[1] == (plane.engineCount() == 1 ? -1 : 22));
    if (plane.generic()) {
        assert(others[com].v == 121700 && others["AirbusFBW/FD1Engage"].v == 0);
        assert(others["sim/cockpit2/EFIS/map_range"].v == 2);
        for (auto path : vendorCommands)
            assert(!cmds[path].call && !otherCommands[path].call);
        others[com].v = 128800;
        data[beacon].v = 1;
    }
    assert(others[mixture].vec[1] == (plane.model == "BE58" ? .9f : .33f));
    assert(others[Simulator::tankPath].vec[0] == 330);
    const auto primary = actions.at(0).path, secondary = actions.at(plane.generic() ? 1 : 16).path;
    swap();
    XPLMCommandOnce(XPLMFindCommand(primary.c_str()));
    XPLMCommandOnce(XPLMFindCommand(secondary.c_str()));
    data[flap].v = .5;
    swap();
    step(15);
    assert(cmds[primary].pressed == 1 && cmds[primary].released == 1);
    assert(cmds[secondary].pressed == 1 && cmds[secondary].released == 1);
    assert(otherCommands[primary].pressed == 1 && data[flap].v == .5);
    if (plane.generic())
        assert(data[com].v == 128800 && others[beacon].v == 1);
    officer.control(t);
    step(4);
    captain.control(t);
    step(6);
    assert(officer.flying() && !captain.flying());
    others[roll].v = .48;
    others[left.throttle].vec = {.91f, .82f, .73f, .64f, .55f};
    const auto foThrust = others[left.throttle].vec;
    step(6);
    assert(std::abs(data[roll].v - .48) < .001);
    checkThrottle(foThrust, data[left.throttle].vec, originalLeft);
    captain.takeControl(t);
    data[left.throttle].vec = originalLeft;
    step(6);
    assert(!officer.flying() && captain.flying());
    checkThrottle(originalLeft, others[left.throttle].vec, foThrust);
    captain.stop();
    left.clear();
    swap();
    officer.stop();
    right.clear();
    swap();
    assert(registered == 0);
}

enum class PairMismatch { Aircraft, Mapping, Cycle, Core, Procedures };
void rejectGenericPair(const Identity &remote, const string &expected, PairMismatch mismatch = PairMismatch::Aircraft) {
    Identity local{"B738", "G2-0123456789ABCDEF", 12};
    Session captain, officer;
    const auto pin = newCode();
    auto t = now();
    int writes = 0;
    auto prepare = [&](Session &seat, const Identity &plane, bool host) {
        seat.selectProfile(plane);
        seat.set = [&](unsigned, float) { ++writes; };
        seat.press = [&](unsigned, unsigned) { ++writes; };
        seat.start(host, "127.0.0.1", pin, plane, Bytes(seat.specs.size() + seat.buttons.size(), 1), t,
                   host ? 0 : captain.wire.listeningPort());
        seat.nav = {"", "", "2501", {}, fingerprint("xp"), fingerprint("cifp")};
    };
    prepare(captain, local, true);
    prepare(officer, remote, false);
    if (mismatch == PairMismatch::Mapping)
        std::swap(officer.buttons.front(), officer.buttons.back());
    if (mismatch == PairMismatch::Cycle)
        officer.nav.xpCycle = "2502";
    if (mismatch == PairMismatch::Core)
        officer.nav.core = fingerprint("different core");
    if (mismatch == PairMismatch::Procedures)
        officer.nav.procedures = fingerprint("different CIFP");
    string refusal;
    try {
        for (int i = 0; i < 24; ++i) {
            t += .034;
            captain.tick(t, [] {});
            officer.tick(t, [] {});
            assert(!captain.active && !officer.active);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    } catch (const std::runtime_error &e) {
        refusal = e.what();
    }
    assert(refusal.find(expected) != string::npos && !writes && !captain.active && !officer.active);
    captain.stop();
    officer.stop();
}

// Exercise the same loaded-aircraft path as the plugin. The ACF is synthetic
// and deliberately outside the named Laminar and ToLiss installation paths.
Identity genericFixture(const string &model, int engines) {
    namespace fs = std::filesystem;
    const auto previous = aircraftFixture;
    aircraftFixture = fs::temp_directory_path() / ("crewlink-acf-" + newCode());
    assert(fs::create_directory(aircraftFixture));
    const auto path = aircraftFixture / "test.acf";
    {
        std::ofstream out(path, std::ios::binary);
        out << "I\n1200 Version\nACF\n\nPROPERTIES_BEGIN\nP acf/_ICAO " << model
            << "\nP acf/_num_engn " << engines
            << "\nP acf/_user_can_fly 1\nP acf/_is_glider 0\nP acf/_is_helicopter 0\n"
               "P acf/_is_seaplane 0\nP acf/_is_vtol 0\n";
        for (int i = 0; i < engines; ++i)
            out << "P _engn/" << i << "/_type " << (engines == 1 ? "RCP_INJ" : "JET_2SPOOL") << "\n";
        out << "PROPERTIES_END\n";
        assert(out);
    }
    data.clear();
    cmds.clear();
    data["sim/aircraft/view/acf_author"] = {xplmType_Data, 0, "Synthetic vendor"};
    data["sim/aircraft/view/acf_ICAO"] = {xplmType_Data, 0, model};
    auto reject = [] {
        try {
            aircraft();
        } catch (const std::runtime_error &) {
            return;
        }
        assert(false && "Unexpected generic fallback");
    };
    reject(); // No engine count yet.
    data["sim/aircraft/engine/acf_num_engines"] = {xplmType_Int, engines == 1 ? 2.0 : 1.0, ""};
    reject(); // Engine count still belongs to a previous aircraft.
    data["sim/aircraft/engine/acf_num_engines"].v = engines;
    auto plane = aircraft();
    assert(plane.model == model && plane.generic() && plane.engineCount() == engines);
    assert(plane.version == "G" + std::to_string(engines) + "-" + definitionId(path));
    fs::remove(path);
    fs::remove(aircraftFixture);
    aircraftFixture = previous;
    return plane;
}

void otherCockpits() {
    for (int version : {11, 12})
        for (string variant : {"B738", "A333", "A321", "C172S", "C172G", "BE58", "SR22", "RV10"}) {
            if (version == 11 && (variant == "A333" || variant == "SR22" || variant == "RV10"))
                continue;
            otherCockpit({variant.substr(0, 4), variant + "-0123456789ABCDEF", version});
        }
    std::cout << "13 extra aircraft/XP pairs: commands, axes, flap, indexed mix, handoff, single throttle "
                 "and FF isolation passed\n";
    // Include ICAOs with existing profiles to catch accidental routing through the vendor adapter.
    constexpr std::pair<const char *, int> genericPairs[] = {
        {"SR22", 1}, {"MD88", 2}, {"MD11", 3}, {"B742", 4}, {"B738", 2}, {"A321", 2}};
    for (auto [model, engines] : genericPairs)
        otherCockpit(genericFixture(model, engines));
    std::cout << "6 generic XP12 pairs: 1-4 throttles, N1 bounds, handoff, radios, lights, flap, AP and vendor "
                 "isolation passed\n";
    rejectGenericPair({"B738", "G2-0123456789ABCDE0", 12}, "aircraft build");
    rejectGenericPair({"B738", "B738-0123456789ABCDEF", 12}, "profile");
    rejectGenericPair({"B738", "G1-0123456789ABCDEF", 12}, "aircraft build");
    const Identity same{"B738", "G2-0123456789ABCDEF", 12};
    rejectGenericPair(same, "control maps", PairMismatch::Mapping);
    rejectGenericPair(same, "XP AIRAC", PairMismatch::Cycle);
    rejectGenericPair(same, "navigation files", PairMismatch::Core);
    rejectGenericPair(same, "CIFP", PairMismatch::Procedures);
    std::cout << "Generic XP12 mismatched build, named profile, engine count, command map, XP AIRAC, "
                 "navigation files and CIFP rejected\n";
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
    auto &replay = data["sim/time/is_in_replay"];
    auto &speed = data["sim/time/sim_speed"];
    auto &external = data["sim/operation/override/override_planepath"];
    external.type = xplmType_IntArray;
    auto &generic = data["sim/cockpit2/autopilot/altitude_dial_ft"];
    auto &native = data["1-sim/output/mcp/alt"];
    auto &open = data["1-sim/output/mcp/isSpdOpen"];
    data["1-sim/output/mcp/ok"].v = open.v = 1;
    data["1-sim/output/mcp/isMach"].v = 1;
    data["sim/cockpit2/autopilot/airspeed_is_mach"].v = 0;
    data["sim/cockpit2/autopilot/trk_fpa"].v = 1;
    data["1-sim/output/mcp/isTrk"].v = 0;
    const auto speedUp = rotaryCommand(2, true);
    auto &speedCommand = cmds[session.buttons[speedUp].path];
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
    assert(session.motion.deck.mach() && session.motion.deck.windows[3] == 0 &&
           session.motion.deck.windows[4] == 1);
    session.other.deck = session.motion.deck;
    session.other.deck.modes[9] = 0;
    session.press(speedUp, 1);
    session.command(speedUp, 1, sim.t);
    assert(speedCommand.pressed == 0 && session.events.empty());
    session.other.deck.modes[9] = 1;
    session.press(speedUp, 1);
    assert(speedCommand.pressed == 1 && !speedCommand.released);
    open.v = 0;
    session.motion = sim.sample();
    sim.observeMcp();
    session.press(speedUp, 0);
    session.press(speedUp, 2);
    assert(speedCommand.pressed == 1 && speedCommand.released == 1);
    open.v = 1;
    session.motion = sim.sample();
    session.mcpTransition(13, 1, sim.t);
    session.press(speedUp, 0);
    assert(speedCommand.pressed == 1);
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
    // Waiting still enforces replay, time compression and another plugin's override.
    for (auto *unsafe : {&replay, &speed, &external}) {
        unsafe->v = unsafe == &speed ? 2 : 1;
        bool rejected = false;
        try { sim.tick(now()); } catch (const std::exception &) { rejected = true; }
        assert(rejected);
        unsafe->v = 0;
    }
    // Leave the old handle alive to catch reuse across a change of aircraft.
    auto oldThrottle = data.extract(sim.throttle);
    data[sim.throttle] = {xplmType_FloatArray, 0, "", {.72f}};
    sim.bind({"B738", "B738-0123456789ABCDEF", 12});
    const auto rebound = sim.sample();
    assert(!rebound.columns.mask && rebound.dials[1] == 9000 && rebound.thrust[0] == .72f);
    sim.clear();
    assert(registered == 0);
    std::cout << "Native dial priority, bounded fallback, absolute detents, local animation feedback and no "
                 "repeated clicks passed\n";
}

void touchRefChecks() {
    constexpr const char *leftName = "crewlink777/efb/left", *rightName = "crewlink777/efb/right";
    Session s;
    TouchRefs refs;
    assert(!refs.available() && accessors.empty());
    for (auto name : {leftName, rightName}) {
        failAccessor = name;
        assert(!refs.start(s) && !refs.available() && accessors.empty());
    }
    failAccessor.clear();
    assert(refs.start(s) && refs.available() && accessors.size() == 2);
    auto left = XPLMFindDataRef(leftName), right = XPLMFindDataRef(rightName);
    assert(left && right && left != right && XPLMGetDataRefTypes(left) == xplmType_IntArray);
    assert(refs.start(s) && XPLMFindDataRef(leftName) == left && accessors.size() == 2);
    TouchRefs duplicate;
    assert(!duplicate.start(s) && accessors.size() == 2);
    auto read = [](XPLMDataRef ref) {
        EfbTouch::Row row;
        row.fill(-1);
        assert(XPLMGetDatavi(ref, row.data(), 0, 12) == 12);
        return row;
    };
    const EfbTouch::Row empty{};
    assert(XPLMGetDatavi(left, nullptr, 42, 0) == 12);
    int part[4] = {-1, -1, -1, -1};
    assert(!XPLMGetDatavi(left, part, -1, 4) && !XPLMGetDatavi(left, part, 12, 1));
    assert(!XPLMGetDatavi(left, part, 0, -1) && part[0] == -1);
    assert(read(left) == empty && read(right) == empty);
    s.active = true;
    s.me = s.peer = {"B77W", "020618", 12};
    s.motion.extra.parked = s.other.extra.parked = true;
    s.clock.last = now();
    assert(s.touchWindow(now()) && read(left) == empty);
    s.touch.arm(8192, now());
    auto row = read(left);
    assert(row[0] == 77712 && row[1] == 8192 && row[2] == int(s.touch.epoch) && !row[3]);
    assert(XPLMGetDatavi(left, part, 1, 2) == 2 && part[0] == 8192 && part[1] == row[2]);
    assert(XPLMGetDatavi(left, part, 10, INT32_MAX) == 2 && part[2] == -1);
    row[4] = 1001;
    row[5] = 1;
    XPLMSetDatavi(left, nullptr, 0, 12);
    XPLMSetDatavi(left, row.data(), 0, 11);
    XPLMSetDatavi(left, row.data(), 0, 13);
    XPLMSetDatavi(left, row.data(), 1, 12);
    assert(!read(left)[4]);
    XPLMSetDatavi(left, row.data(), 0, 12);
    assert(read(left)[4] == 1001 && !read(right)[4]);
    row[4] = 1002;
    XPLMSetDatavi(right, row.data(), 0, 12);
    assert(read(right)[4] == 1002 && !read(right)[3]);
    auto tap = read(left);
    tap[5] = 2;
    tap[6] = tap[8] = 3000;
    tap[7] = tap[9] = 4000;
    tap[10] = 80;
    XPLMSetDatavi(left, tap.data(), 0, 12);
    assert(!s.touch.side[0].sent); // no bilateral epoch yet
    EfbFrame peer;
    peer.epoch = 91;
    peer.peer = s.touch.epoch;
    peer.connected = 3;
    peer.gestures[1] = {1, 1200, 400, 9200, 8000, 280};
    s.touch.receive(peer, now());
    tap[3] = read(left)[3];
    XPLMSetDatavi(left, tap.data(), 0, 12);
    auto swipe = read(right);
    assert(swipe[5] == 1 && swipe[6] == 1200 && swipe[9] == 8000 && swipe[10] == 280);
    swipe[11] = swipe[5];
    swipe[5] = 3;
    XPLMSetDatavi(right, swipe.data(), 0, 12);
    auto outgoing = s.touch.outgoing(now());
    assert(outgoing.gestures[0].x == 3000 && !outgoing.gestures[1].serial && outgoing.seen[1] == 1);
    assert(!read(right)[5]);
    row[5] = 4;
    auto blocked = [&] {
        assert(read(left) == empty && read(right) == empty);
        XPLMSetDatavi(right, row.data(), 0, 12);
        assert(s.touch.side[1].client == 1002);
    };
    s.other.extra.parked = false;
    blocked();
    s.other.extra.parked = true;
    s.pilot.mode = 1;
    blocked();
    s.pilot.mode = 0;
    s.other.extra.consent = ExtraSystems::Tow;
    blocked();
    s.other.extra.consent = 0;
    s.clock.last = now() - 2;
    blocked();
    s.clock.last = now();
    s.touch.until = now() - 1;
    blocked();
    s.stop();
    assert(read(left) == empty);
    refs.stop();
    refs.stop();
    assert(!refs.available() && accessors.empty() && !XPLMFindDataRef(leftName));
    {
        TouchRefs restart;
        assert(restart.start(s) && accessors.size() == 2);
    }
    assert(accessors.empty());
    std::cout << "EFB left/right accessors, ownership, expiry, partial reads and registration cleanup passed\n";
}

int main() {
    touchRefChecks();
    std::filesystem::create_directories(".build/fixture");
    std::ofstream(".build/fixture/version-777.txt") << "020613";
    char name[256], sig[256], desc[256];
    for (auto failure : {StartupFailure::Strip, StartupFailure::Menu, StartupFailure::VisualLoop}) {
        failAt = failure;
        if (XPluginStart(name, sig, desc) || a || windowCount || loops || registered ||
            pluginItems || submenus || visual.callbackFunc || !accessors.empty()) {
            std::cerr << "Startup left a partial plugin after failed SDK resource "
                      << int(failure) << "\n";
            return 1;
        }
    }
    failAt = StartupFailure::None;
    std::cout << "Failed strip, menu and yoke loop creation cleaned up before restart\n";
    assert(XPluginStart(name, sig, desc) && XPluginEnable() && windowCount == 2 && loops == 1);
    assert(a->touchRefs.available() && accessors.size() == 2 &&
           XPLMFindDataRef("crewlink777/efb/left") && XPLMFindDataRef("crewlink777/efb/right"));
    // An attempt before the plane is available must not retain clipboard secrets.
    mockClipboard = invitation("127.0.0.1", newCode());
    menu(nullptr, reinterpret_cast<void *>(1));
    assert(a->code.empty() && !a->s.wire.open() && !a->error.empty());
    mockClipboard.clear();
    a->captain = true;
    a->ip.clear();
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
        assert(win(a->win).top-win(a->win).bottom==a->panelHeight());
        for (size_t i = 0; i < v.size(); ++i) {
            auto b = v[i];
            assert(b.x >= 0 && b.y >= 0 && b.x + b.w <= W && b.y + b.h <= a->panelHeight());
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
        std::cerr<<"Missing button "<<id<<" on "<<a->page<<" detail "<<a->detail<<"\n";
        assert(false);
    };
    {
        auto original = mockRoot;
        mockRoot = fs::temp_directory_path() / ("cl-bug-panel-" + newCode());
        assert(!a->bugs.active() && !a->s.diagnostics.enabled);
        tap(92);
        assert(a->bugPage);
        tap(93);
        assert(!a->bugs.active() && !fs::exists(mockRoot));
        fs::create_directories(mockRoot / "Output");
        tap(93);
        assert(a->bugs.active() && a->s.diagnostics.enabled);
        tap(95);
        assert(!a->bugPage && a->bugs.active());
        XPLMCommandOnce(a->keys[5]);
        assert(a->bugs.marks == 1 && !a->s.radio.held);
        menu(nullptr, reinterpret_cast<void *>(21));
        assert(a->bugPage);
        tap(93);
        a->bugs.wait();
        assert(!a->bugs.active() && !a->bugs.failed() && !a->s.diagnostics.enabled);
        auto first = mockRoot / "Output" / "CrewLink777" / a->bugs.filename;
        auto log = FFCheck::readSaved(first);
        assert(log.find("event=MARK marker=1") != string::npos);
        assert(log.find("END reason=user_stop") != string::npos);
        tap(93);
        menu(nullptr, reinterpret_cast<void *>(22));
        assert(a->bugs.marks == 1);
        auto second = first.parent_path() / a->bugs.filename;
        a->disconnect("Link timeout. Local control");
        a->bugs.wait();
        assert(!a->bugs.active() && first != second);
        assert(FFCheck::readSaved(first) == log);
        assert(FFCheck::readSaved(second).find("END reason=timeout") != string::npos);
        fs::remove_all(mockRoot);
        mockRoot = original;
        a->until = 0;
        std::cout << "Local bug log, no auto-start, menu, shortcut, save and disconnect passed\n";
    }
#if defined(CREW_TAILSCALE_MAC)
    // Explicit local integration target only. No actual simulator, external
    // peer, shared device, real clipboard or change to the daemon is needed.
    {
        const auto until = now()+3;
        while (a->tailJob.pending() && now()<until) {
            a->update();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(a->tail.ready());
        auto pos = std::find(a->menuIPs.begin(), a->menuIPs.end(), a->tail.ip);
        assert(pos != a->menuIPs.end());
        auto pairLink = [&](Link &other) {
            auto limit = now() + 4;
            while (!(a->s.wire.paired() && other.paired()) && now() < limit) {
                a->s.wire.poll(now(), [](Reader &) { assert(false); });
                other.poll(now(), [](Reader &) { assert(false); });
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            assert(a->s.wire.paired() && other.paired());
            other.stop();
            tap(15);
            assert(!a->s.wire.open());
            auto wait = now()+1;
            while (!a->navJob.finished() && now() < wait)
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            mockClipboard.clear();
        };
        menu(nullptr, reinterpret_cast<void *>(100 + size_t(pos - a->menuIPs.begin())));
        assert(a->s.wire.listening() && a->s.wire.listeningPort() == Port);
        auto invite = parseInvite(mockClipboard);
        assert(invite.first == a->tail.ip && invite.first != "127.0.0.1");
        Link fo;
        fo.start(false, invite.first, invite.second, now(), Port, a->tail.socks);
        pairLink(fo);
        Link host;
        auto key = newCode();
        host.start(true, "127.0.0.1", key, now());
        mockClipboard = invitation(a->tail.ip, key);
        menu(nullptr, reinterpret_cast<void *>(1));
        assert(!a->captain && a->s.wire.open());
        pairLink(host);
        a->captain = true;
        a->ip.clear();
        a->show();
        std::cout << "Mac userspace host via menu and FO via clipboard, real local Tailscale passed\n";
    }
#endif
    a->addresses = {"192.168.1.8", "100.64.1.5"};
    a->choice = 1;
    a->refreshAddresses({"100.64.1.5", "192.168.1.8"});
    assert(a->hasAddress() && a->choice == 0 && a->addresses[a->choice] == "100.64.1.5");
    a->refreshAddresses({});
    a->refreshAddresses({"192.168.1.8"});
    panel();
    assert(!a->hasAddress());
    for (const auto &b : a->boxes)
        assert(b.id != 3 && b.id != 14);
    tap(12);
    assert(a->hasAddress() && a->addresses[a->choice] == "192.168.1.8");
    std::cout << "Failed join cleared invitation and VPN loss required a new address selection\n";
    tap(82);
    assert(win(a->win).left == (1440 - W) / 2);
    int oldX = win(a->win).left, oldY = win(a->win).top;
    mouse(a->win, oldX + 120, oldY - 15, xplm_MouseDown, nullptr);
    mouse(a->win, oldX + 135, oldY - 20, xplm_MouseDrag, nullptr);
    mouse(a->win, oldX + 135, oldY - 20, xplm_MouseUp, nullptr);
    assert(win(a->win).left == oldX + 15 && win(a->win).top == oldY - 5);
    tap(81);
    assert(!win(a->win).visible && win(a->banner).visible);
    data["sim/aircraft/view/acf_ICAO"].bytes = "B772";
    win(a->banner).handleMouseClickFunc(a->banner, 0, 0, xplm_MouseDown, nullptr);
    assert(win(a->win).visible && !win(a->banner).visible && !a->mini);
    assert(a->info == aircraft().panelLabel());
    data["sim/aircraft/view/acf_ICAO"].bytes = "B77W";
    XPluginReceiveMessage(XPLM_PLUGIN_XPLANE, XPLM_MSG_PLANE_LOADED, nullptr);
    assert(a->info == aircraft().panelLabel() && !win(a->banner).visible);
    // A waiting host uses an ephemeral, loopback-only socket. Exercise the actual
    // Cancel button twice so stale invite or menu state cannot mask a failed retry.
    a->addresses = {"127.0.0.1"};
    a->choice = 0;
    for (int attempt = 0; attempt < 2; ++attempt) {
        a->code = newCode();
        a->s.wire.start(true, a->addresses[0], a->code, now(), 0);
        if (attempt==1) a->choice=string::npos; // An unavailable host address must still allow Cancel.
        tap(15);
        assert(!a->s.wire.open() && a->code.empty() && a->error == "Pairing cancelled");
        assert(a->info == aircraft().panelLabel() && a->until > now());
    }
    // A disconnect notice should never replace the local aircraft on the next attempt.
    menu(nullptr, reinterpret_cast<void *>(7));
    assert(a->info == aircraft().panelLabel() && a->error == "Disconnected / local control");
    assert(a->until > now() && !win(a->banner).visible);
    tap(80);
    assert(!win(a->win).visible);
    a->show();
    tap(11);
    tap(5);
    tap(1);
    for (char ch : string("100.64.1.5"))
        key(a->win, ch, xplm_DownFlag, 0, nullptr, 0);
    assert(a->ip == "100.64.1.5");
    auto enter = [&] { key(a->win, 0, xplm_DownFlag, XPLM_VK_RETURN, nullptr, 0); };
    enter();
    assert(a->focus == 2 && !a->s.wire.open() && registered == int(a->keys.size()));
    key(a->win, 'b', xplm_DownFlag, 0, nullptr, 0);
    enter();
    assert(a->focus == 2 && a->code == "B" && !a->s.wire.open());
    tap(5);
    assert(!a->manual && a->code.empty() && a->focus == 0);
    tap(5);
    assert(a->manual && a->focus == 1 && a->ip == "100.64.1.5" && a->code.empty());
    key(a->win, 0, xplm_DownFlag, XPLM_VK_DELETE, nullptr, 0);
    a->code = newCode();
    enter();
    assert(a->focus == 1 && !a->s.wire.open() && registered == int(a->keys.size()));
    tap(5);
    assert(a->code.empty());
    std::cout << "Lobby refresh, disconnect notice, manual entry focus and abandoned code cleanup passed\n";
    // Complete a real loopback handshake through the window update path on each seat.
    for (bool host : {true, false}) {
        Session peer;
        peer.set = [](unsigned, float) {};
        peer.press = [](unsigned, unsigned) {};
        const auto plane = aircraft();
        const auto caps = a->sim.bind(plane);
        a->captain = host;
        a->addresses = {"127.0.0.1"};
        a->choice = 0;
        a->code = newCode();
        auto &cap = host ? a->s : peer;
        auto &fo = host ? peer : a->s;
        cap.start(true, "127.0.0.1", a->code, plane, caps, now(), 0);
        auto &power = data[a->sim.throttle];
        if (host) {
            const auto reads = power.arrayReads;
            for (int i = 0; i < 300; ++i)
                a->sim.tick(now());
            assert(cap.wire.listening() && power.arrayReads == reads);
        }
        fo.start(false, "127.0.0.1", a->code, plane, caps, now(), cap.wire.listeningPort());
        fo.nav = {"2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp")};
        peer.motion = a->sim.sample();
        if (host) {
            // An authenticated peer can send its hello before our navigation scan finishes.
            const auto reads = power.arrayReads;
            const auto end = now() + 4;
            while (cap.earlyHello.empty() && now() < end) {
                a->sim.tick(now());
                peer.tick(now(), [] {});
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            assert(!cap.earlyHello.empty() && !cap.helloSeen && power.arrayReads == reads);
            power.vec[0] = .31f;
            cap.nav = fo.nav;
            a->sim.tick(now());
            assert(cap.helloSeen && cap.motion.thrust[0] == .31f && power.arrayReads == reads + 1);
        } else {
            cap.nav = fo.nav;
        }
        a->show();
        assert(win(a->win).visible && a->panelHeight() == LobbyH);
        auto deadline = now() + 4;
        while ((!a->s.active || !peer.active) && now() < deadline) {
            a->update();
            peer.tick(now(), [] {});
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        assert(a->s.active && peer.active && a->code.empty());
        if (host) {
            assert(peer.other.thrust[0] == .31f);
            power.vec[0] = 0;
        }
        assert(!win(a->win).visible && win(a->banner).visible && a->panelHeight() == HomeH);
        win(a->banner).handleMouseClickFunc(a->banner, 0, 0, xplm_MouseDown, nullptr);
        panel();
        assert(win(a->win).visible && !a->page && !a->toolsOpen && !win(a->banner).visible);
        tap(23);
        assert(!win(a->win).visible && a->s.active);
        a->disconnect();
        peer.stop();
    }
    a->show();
    std::cout << "Idle host and navigation scan skipped full reads. First frame used current throttle.\n";
    std::cout << "Both seats auto-hide on pairing and reopen at Home without interrupting the link\n";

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
    assert(registered == int(a->keys.size() + a->s.buttons.size()));
    auto &s = a->s;
    s.common = caps;
    s.regs.resize(s.specs.size());
    s.active = s.helloSeen = true;
    s.clock.last = now();
    s.me = aircraft();
    s.nav = { "2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp") };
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
    auto hasButton=[&](int id) {
        return std::any_of(a->boxes.begin(),a->boxes.end(),[&](auto b){return b.id==id;});
    };
    auto tool=[&](int id) {
        if(!a->toolsOpen) tap(166);
        assert(!a->page && a->toolsOpen && a->panelHeight()==H);
        tap(id);
    };
    {
        auto oldHost=s.host;
        auto oldPilot=s.pilot;
        auto oldOther=s.other;
        auto oldMotion=s.motion;
        auto oldPF=s.pf;
        auto oldHistory=s.history;
        s.history.clear();
        s.motion=s.other={};
        s.pilot={};
        s.host=true;
        a->until=0;
        double t=now();
        s.clock.last=t;
        menu(nullptr,nullptr);
        panel();
        assert(a->page==0 && !a->toolsOpen && !a->showFeed && !a->showStrip(t));
        assert(a->panelHeight()==HomeH && !hasButton(41) && !hasButton(47) && !hasButton(167));
        assert(!hasButton(169) && !hasButton(20) && hasButton(166) && hasButton(23));
        tap(166);
        panel();
        assert(a->toolsOpen && hasButton(41) && hasButton(167) && !hasButton(15));
        tap(166);
        assert(!a->toolsOpen && a->panelHeight()==HomeH);
        menu(nullptr,reinterpret_cast<void*>(24));
        assert(a->toolsOpen);
        tap(167);
        assert(a->page==7 && a->detail==7 && a->enginePage && !a->sim.training.engines.armed);
        tap(23);
        assert(!win(a->win).visible && s.active);
        win(a->banner).handleMouseClickFunc(a->banner,0,0,xplm_MouseDown,nullptr);
        assert(a->page==0 && !a->enginePage && !a->detail && !a->toolsOpen);
        s.motion.mass=220000; s.other.mass=220900;
        panel();
        assert(hasButton(169) && a->showStrip(t));
        auto oldMass=s.other.mass;
        tap(169);
        assert(a->page==4 && oldMass==s.other.mass);
        tap(40);
        panel();
        s.other.mass=s.motion.mass;
        a->click(169); // stale Review hit must not trigger an unrelated action
        assert(a->page==0);
        s.motion.paused=true;
        assert(a->showStrip(t) && !a->canTransfer(t));
        s.pf.fo=true;
        assert(a->canTransfer(t));
        tap(20);
        assert(!s.pf.fo);
        s.motion.paused=false;
        s.pf.request(t);
        s.other.extra.consent=ExtraSystems::Tow;
        assert(!a->canTransfer(t));
        s.other.extra.consent=0;
        assert(a->canTransfer(t));
        tap(20);
        assert(s.handingOver() && a->showStrip(t));
        tap(20);
        assert(!s.pf.fo);
        s.pf=oldPF;
        s.history.clear();
        s.host=false;
        s.clock.last=t=now();
        s.other.stick[0]=.3;
        assert(a->showStrip(t));
        s.clock.last=t+3;
        assert(!a->showStrip(t+3));
        s.clock.last=t;
        s.motion.extra.parked=s.other.extra.parked=true;
        s.timers.plan={4,10};
        s.timers.times={600000000}; s.timers.total=1; s.timers.started=t;
        assert(a->showStrip(t));
        tap(169);
        assert(a->enginePage && !a->timerSave.valid() && !a->sim.training.engines.armed);
        s.timers={};
        tap(40);
        s.note("CHECK CDU / EXEC blocked",t);
        s.note("FO / Lights",t);
        assert(a->showStrip(t));
        tap(169);
        assert(a->page==2 && a->detail==2);
        tap(40);
        s.history.clear();
        s.motion.extra.engines={};
        s.other.extra.engines.armed=true;
        s.note("FO / Beacon",t);
        assert(a->showStrip(t) && a->attention(t,true).text=="FO / Beacon");
        assert(a->attention(t).destination==App::Review::Engine);
        tap(169);
        assert(a->enginePage && !a->sim.training.engines.armed);
        menu(nullptr,reinterpret_cast<void*>(20));
        assert(!a->detail && !a->enginePage && a->sharedState);
        tap(60);
        tap(40);
        tool(168);
        tap(67);
        assert(a->showFeed);
        tap(67);
        assert(!a->showFeed);
        tap(40);
        s.host=oldHost; s.pilot=oldPilot;
        s.other=oldOther; s.motion=oldMotion; s.history=oldHistory; s.pf=oldPF;
        s.clock.last=now();
        std::cout<<"Compact home, tools, passive Review, takeover, prompt priority and idle strip passed\n";
    }
    for (int tab = 1; tab <= 9; ++tab) {
        tool(40 + tab);
        assert(a->page == tab);
        panel();
    }
    if (s.me.xp==12) {
        auto oldPeer = s.peer;
        s.peer = s.me;
        s.clock.last = now();
        tool(42);
        tap(App::ResultsOpen);
        assert(a->mirrorOpen && a->detail == 2 && s.mirror.selected() == -1);
        for (int i=0;i<3;++i) {
            tap(App::ResultsLeft+i);
            assert(s.mirror.selected()==i);
            panel();
        }
        tap(150);
        assert(!a->mirrorOpen && s.mirror.selected()==2);
        tap(App::ResultsOpen);
        auto oldPilot=s.pilot; auto oldRemote=s.otherPilot;
        const auto mine=s.motion, other=s.other;
        auto oldHost=s.host;
        s.host=false;
        s.pilot=s.otherPilot={};
        s.motion = s.other = {};
        s.motion.extra.parked = s.other.extra.parked = true;
        s.clock.last=now();
        FmcMirror displaySource;
        displaySource.select(2);
        const double start=now()-.1;
        auto exchangeDisplay = [](FmcMirror &target,const Bytes &packet,bool host,double time) {
            Reader r{packet};
            assert(r.u8()==16);
            target.receive(r,host,time);
        };
        exchangeDisplay(displaySource,s.mirror.next(false,start),true,start);
        string text(336,' ');
        text.replace(0,8,"PROGRESS");
        displaySource.capture(2,start,text.data());
        displaySource.capture(2,start+.05,text.data());
        exchangeDisplay(s.mirror,displaySource.next(true,start+.05),false,start+.05);
        tap(App::SharedKeysStart);
        assert(s.shared.selected()==2 && !a->canTransfer(now()));
        SharedFmc controller;
        controller.select(2);
        auto advertise = [&](SharedFmc &src,SharedFmc &target,bool host,double time) {
            auto packet = src.next(host,time,s.mirror.view(time),123,true);
            Reader r{packet};
            assert(r.u8()==17);
            target.receive(r,!host,time,s.mirror.view(time),123);
        };
        double keyTime=now();
        advertise(controller,s.shared,true,keyTime);
        advertise(s.shared,controller,false,keyTime);
        advertise(controller,s.shared,true,keyTime);
        s.guardKeys(keyTime);
        assert(s.pairedKeys);
        for (int layout : {386,387,388,386}) {
            tap(layout);
            assert(a->sharedFmcLayout==layout-386);
            panel();
            assert(hasButton(App::SharedKeyBase));
        }
        auto stamp=a->displayedGrant;
        a->displayedGrant=stamp+1;
        a->click(App::SharedKeyBase+13);
        assert(!s.shared.pending());
        tap(App::SharedKeyBase+13);
        assert(s.shared.pending());
        panel();
        assert(!hasButton(App::SharedKeyBase+13));
        tap(App::SharedKeysEnd);
        assert(!s.shared.pending() && s.shared.selected()<0);
        s.pilot=oldPilot; s.otherPilot=oldRemote;
        s.motion=mine; s.other=other; s.host=oldHost;
        s.shared.reset();
        tap(App::ResultsStop);
        assert(s.mirror.selected()==-1);
        tap(150);
        s.peer = oldPeer;
    }
    for (int page : {2, 3, 7, 10}) {
        tool(page == 10 ? 96 : 40 + page);
        if (page == 10) {
            tap(112);
            assert(a->groundTab == 5);
        }
        assert(a->page == page && !a->detail);
        tap(151);
        assert(a->detail == page);
        panel();
        tap(150);
        assert(!a->detail && a->page == page);
        panel();
    }
    std::cout << "Route, voice, FF indications and EFB touch detail buttons, bounds and return passed\n";
    tool(96);
    assert(a->page == 10);
    for (int id : {97, 98, 99, 100}) {
        tap(id);
        panel();
        if (id >= 99) {
            tap(109);
            panel();
            tap(108);
        }
    }
    menu(nullptr, reinterpret_cast<void *>(23));
    assert(a->page == 10);
    tool(41);
    tap(64);
    panel();
    tap(74);
    for (int i = 1; i < 7; ++i)
        tap(76);
    panel();
    tap(75);
    tap(63);
    tool(47);
    if (s.me.xp == 12) {
        tap(157);
        assert(a->enginePage && a->detail == 7);
        panel();
        // The Observer cannot arm or save. Both exercise dialogs are
        // exercised with independent, disposable local FF folders.
        for(const auto &b : a->boxes) assert(b.id != 158 && b.id != 162 && b.id != 163);
        auto oldModel = aircraftFixture;
        auto scratch = fs::temp_directory_path()/("crewlink-engine-panel-"+newCode());
        assert(fs::create_directory(scratch));
        bool oldHost = s.host;
        auto oldPilot=s.pilot;
        auto oldPeer=s.peer;
        auto mine=s.motion, theirs=s.other;
        s.pilot={};
        s.peer=s.me;
        s.motion={}; s.other={};
        s.motion.extra.parked=s.other.extra.parked=true;
        TimerShare inbound, regular;
        auto finishCopy = [&] {
            assert(a->timerSave.valid());
            assert(a->timerSave.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
            s.clock.last = now();
            a->pollTimerSave();
            assert(!a->timerSave.valid());
        };
        for(bool cap : {true,false}) {
            aircraftFixture=scratch/(cap?"captain":"fo");
            auto dir=aircraftFixture/"data"/"states"/"xp12"/"777-300ER"/"CLCHECK";
            fs::create_directories(dir);
            std::ofstream(aircraftFixture/"version-777.txt")<<s.me.version;
            string b;
            for(unsigned i=0;i<engineSlots;++i)
                b+="[failList/"+std::to_string(i+1)+"]\nclass>num=3.000000\ninfo>str="+engineLabel(i,true)+
                   "\nstate>num=0.000000\ntime>num="+std::to_string(6000+i+(cap?0:500))+".123456\n";
            std::ofstream(dir/"failures.state.ini",std::ios::binary)<<b;
            for (auto name:{"afds.state.ini","mcp.state.ini","engines.state.ini"})
                std::ofstream(dir/name)<<"[local]";
            s.host=cap;
            s.clock.last=now();
            assert(EngineLink::canArm(s,now()));
            if(cap) {
                regular.offer(FFTimers::read(aircraftFixture, s.me), now());
                tap(159); tap(160); tap(161); tap(162);
                assert(s.timers.ready(now()) && s.timers.plan.event==6 && s.timers.plan.minutes==15);
                auto chunk=s.timers.next(now());
                Reader r{chunk};
                assert(r.u8()==8);
                inbound.accept(r,now());
            } else {
                s.timers=inbound;
                // Stale on-screen approval cannot authorize a different event.
                a->displayedEngine={1,5};
                bool refused=false;
                try { a->click(163); } catch(const std::runtime_error &) {refused=true;}
                assert(refused && !a->timerSave.valid());
            }
            tap(163);
            finishCopy();
            assert(a->engineResult.find("CLENGINE saved")==0);
            auto out=dir.parent_path()/"CLENGINE"/"failures.state.ini";
            auto list=FFTimers::parse(FFCheck::readSaved(out));
            assert(list.times==inbound.times && list.times.at(5)==900000000);
            assert(FFCheck::readSaved(dir/"failures.state.ini")==b);
            tap(164);
            assert(!s.timers.ready(now()));
        }
        tap(165);
        assert(!a->enginePage && a->detail == 7);
        tap(150);
        tap(61);
        auto original = FFTimers::read(aircraftFixture, s.me);
        auto target = FFTimers::folder(aircraftFixture, s.me).parent_path() / "CLTIMERS";
        auto saved = [&] { return FFTimers::parse(FFCheck::readSaved(target / "failures.state.ini")).times; };
        s.timers = regular;
        tap(62);
        assert(a->timerSave.valid() && s.timers.ready(now()));
        panel();
        for (const auto &b : a->boxes) assert(b.id != 62 && b.id != 73);
        bool refused = false;
        try { a->click(62); } catch (const std::runtime_error &) { refused = true; }
        assert(refused);
        finishCopy();
        assert(!s.timers.ready(now()) && a->error.find("CLTIMERS saved") == 0);
        assert(saved() == regular.times && original.times != regular.times);
        assert(FFTimers::read(aircraftFixture, s.me).times == original.times);

        // A failed copy leaves the offer available for retry and never overwrites an existing slot.
        s.timers = regular;
        s.timers.times = original.times;
        tap(62);
        finishCopy();
        assert(a->error.find("CLTIMERS exists") == 0 && s.timers.ready(now()) && saved() == regular.times);
        fs::rename(target, target.parent_path() / "previous");
        tap(62);
        s.timers = inbound; // New exercise arrived while the local copy was in progress.
        a->say("New exercise");
        finishCopy();
        assert(a->error == "New exercise" && s.timers.plan == inbound.plan && s.timers.times == inbound.times);
        assert(saved() == original.times);
        s.timers = {};

        // Disconnect must not block on disk or let an old task update a later session.
        auto other = std::make_unique<App>();
        std::promise<void> pending;
        other->timerSave = pending.get_future();
        other->savingOffer = regular.started;
        other->disconnect("Disconnected");
        other->update();
        assert(other->timerSave.valid());
        other->s.timers = regular;
        other->s.active = true;
        pending.set_value();
        other->update();
        assert(!other->timerSave.valid() && other->error == "Disconnected" && other->s.timers.ready(now()));
        std::cout << "CLTIMERS async save, duplicate guard, retry, stale offer and disconnect passed\n";
        aircraftFixture=oldModel;
        fs::remove_all(scratch);
        s.host=oldHost;
        s.pilot=oldPilot;
        s.peer=oldPeer;
        s.motion=mine; s.other=theirs;
        std::cout<<"Engine panel: CAPT offer, stale review refusal and both asynchronous saves passed\n";
    }
    tap(61);
    panel();
    tap(83);
    assert(a->sharedState && !a->timing);
    panel();
    for (const auto &b : a->boxes)
        assert(b.id != 87 && b.id != 88 && b.id != 89 && b.id != 90);
    tap(60);
    assert(!a->sharedState && !a->timing);
    menu(nullptr, reinterpret_cast<void *>(20));
    assert(a->page == 7 && a->sharedState);
    const bool hostBefore = s.host;
    s.host = true;
    tap(84);
    assert(a->checkpoint.scope == FFCheckpoint::Fmc);
    tap(85);
    assert(a->checkpoint.scope == FFCheckpoint::Systems);
    if (s.me.xp == 12) {
        tap(170);
        assert(a->checkpoint.scope == FFCheckpoint::Faults);
    }
    tap(86);
    assert(a->checkpoint.scope == FFCheckpoint::Both);
    if (s.me.xp == 12) {
        const auto saveModel = aircraftFixture;
        const auto oldPeer = s.peer;
        const auto oldPilot = s.pilot;
        const auto mine = s.motion, theirs = s.other;
        aircraftFixture = fs::temp_directory_path() / ("crewlink-fmc-ui-" + newCode());
        auto dir = aircraftFixture/"data"/"states"/"xp12"/"777-300ER"/"CLCHECK";
        assert(fs::create_directories(dir));
        std::ofstream(aircraftFixture/"version-777.txt") << s.me.version;
        std::ofstream(dir/"!engine_type.txt") << "ENGINE";
        std::ofstream(dir/"!aux_tank.txt") << "0";
        std::ofstream(dir/"BoeingFmc.state.ini") << "version=0\n[15_Fmc_Left]\n[16_Fmc_Right]\n";
        std::ofstream(dir/"BoeingFmc_cpp.txt") << "22 serialization::archive 19 0 1 stsff::navigation::cdu::RtePage "
            << string(1100, ' ') << "2\n0 1 0\n1 2 0\n";
        s.peer = s.me;
        s.pilot = {};
        s.motion = {}; s.other = {};
        s.motion.extra.parked = s.other.extra.parked = true;
        s.motion.ground = s.other.ground = true;
        s.clock.last = now();
        assert(s.exchangeWindow(now()));
        tap(171);
        for (int i = 0; i < 1000 && !a->checkpoint.complete(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        s.clock.last = now();
        a->pollCheckpoint();
        assert(s.savedFmc.local.ready() && s.savedFmc.pending && s.exchange.stage == FFExchange::Idle);
        panel();
        ++a->displaySerial; // stale Cancel from previous redraw
        bool denied = false;
        try { a->stateAction(91); } catch (const std::exception &) { denied = true; }
        assert(denied);
        s.savedFmc = {};
        s.pilot = oldPilot;
        s.peer = oldPeer;
        s.motion = mine; s.other = theirs;
        fs::remove_all(aircraftFixture);
        aircraftFixture = saveModel;
    }
    s.host = hostBefore;
    tap(60);
    std::cout << "FF situation selection, input regions, menu and xPilot lock passed\n";
    tool(48);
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
    s.nav.ffCycle = "2502";
    invoke(10);
    assert(!a->preview.ready() && !s.route.plan.ready());
    s.nav.ffCycle = "2501";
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
    s.nav.ffCycle = "2502";
    invoke(12);
    assert(!fs::exists(guestDir / routeFile) && !s.route.ack);
    s.nav.ffCycle = "2501";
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
    assert(!s.active && xp.pressed == xp.released && !a->sim.xpKeyed && registered == int(a->keys.size()));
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
    assert(!s.active && registered == int(a->keys.size()));
    assert(xp.pressed == xp.released && !a->sim.xpKeyed);
    XPLMCommandEnd(a->keys[1]);
    for (auto &c : cmds)
        assert(c.second.pressed == c.second.released);
    XPluginDisable();
    XPluginStop();
    assert(!windowCount && !loops && !registered && !pluginItems && !submenus && accessors.empty());
    // The standalone twin sessions run after XPluginStop has released Winsock.
    assert(startNetwork());
    twinCockpits({"B77W", "020618", 12});
    twinCockpits({"B772", "020618", 12});
    twinCockpits({"B77W", "020613", 12});
    twinCockpits({"B772", "020613", 12});
    twinCockpits({"B772", "020607", 11});
    bindingChecks();
    otherCockpits();
    stopNetwork();
    std::cout << "3D knob, button duration, bounded Yoke writes, switch feedback and MCP lamp check passed\n";
    std::cout << "Mock XPLM: startup, panel, callback suppression, motion, pilot mode and cleanup passed\n";
    return 0;
}

#endif // CREW_FIXTURE_ONLY
#endif // CREW_PREVIEW
