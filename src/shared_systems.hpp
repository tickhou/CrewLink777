#pragma once
#include "link.hpp"
#include "system_readings.hpp"
#include "fmc_live.hpp"
#include "engine_faults.hpp"
#include <array>

namespace crew {
inline constexpr const char *failureKeys[] = {
#include "failure_list.inc"
};
// Physical circuit-breaker animation stems. The receiver must independently
// discover a matching, directional actuation path before a pull is available.
inline constexpr const char *breakerNames[] = {"ATServoL",
                                               "ATServoR",
                                               "AfdcWarn",
                                               "adfL",
                                               "adfR",
                                               "afdcBackDriveL",
                                               "afdcBackDriveR",
                                               "afdcC",
                                               "afdcL",
                                               "afdcR",
                                               "aimsl1",
                                               "aimsl2",
                                               "aimsl3",
                                               "aimsl4",
                                               "aimsr1",
                                               "aimsr2",
                                               "aimsr3",
                                               "aimsr4",
                                               "airGnd1",
                                               "airGnd2",
                                               "airGnd3",
                                               "apuFuelSoValve",
                                               "atc1",
                                               "atcAntSwitch",
                                               "atcR",
                                               "captClock",
                                               "captDsplIndb",
                                               "captDsplOutbd",
                                               "cduC",
                                               "cduL",
                                               "cduR",
                                               "comVhfL",
                                               "commHFL",
                                               "commHFR",
                                               "commVhfC",
                                               "commVhfL",
                                               "commVhfR",
                                               "cursorCtrlL",
                                               "cursorCtrlR",
                                               "dmeL",
                                               "dmeR",
                                               "dsplLwrC",
                                               "dsplUprC",
                                               "efisCtrlSwitchL",
                                               "efisCtrlSwitchR",
                                               "emerLights1L",
                                               "emerLights1R2L",
                                               "emerLights2R",
                                               "emerLights3L",
                                               "emerLights3R",
                                               "emerLights4L4R",
                                               "engLEdpSupplyValve",
                                               "engLFuelSparValve",
                                               "engLFuelValve",
                                               "engLIgn1",
                                               "engLIgn2",
                                               "engLStartCtrl",
                                               "engLStartSwitch",
                                               "engLStartValve",
                                               "engLStbyIgn1",
                                               "engLStbyIgn2",
                                               "engREdpSupplyValve",
                                               "engRFuelSparValve",
                                               "engRFuelValve",
                                               "engRIgn1",
                                               "engRIgn2",
                                               "engRStartCtrl",
                                               "engRStartSwitch",
                                               "engRStartValve",
                                               "engRStbyIgn1",
                                               "engRStbyIgn2",
                                               "extdRetd1",
                                               "foClock",
                                               "foDsplIndb",
                                               "foDsplOutbd",
                                               "fuelBatCharge",
                                               "fuelSoValveBus",
                                               "gearAltnExtCtrl",
                                               "gearAltnExtMotor",
                                               "gearExtr2",
                                               "gearParckingBrakeValve",
                                               "gearRetrAuto",
                                               "globalPosL",
                                               "globalPosR",
                                               "gndProx",
                                               "ilsAntSwitchC",
                                               "ilsAntSwitchL",
                                               "ilsAntSwitchR",
                                               "ilsC",
                                               "ilsL",
                                               "ilsR",
                                               "interCapt",
                                               "interFo",
                                               "interObs",
                                               "interServ",
                                               "interSobs",
                                               "interStbyFo",
                                               "maintAccessTerm",
                                               "mcpL",
                                               "mcpR",
                                               "opas1",
                                               "opas2",
                                               "opas3",
                                               "radAltC",
                                               "radAltL",
                                               "radAltR",
                                               "ratAutoCtrl",
                                               "selcal",
                                               "stbyInstrAirSpeed",
                                               "stbyInstrAlt",
                                               "stbyInstrAtt",
                                               "stbyInstrIsfd",
                                               "stickShakerL",
                                               "stickShakerR",
                                               "tcas",
                                               "terrDspl",
                                               "vorMkrL",
                                               "vorR",
                                               "warnSpkrL",
                                               "warnSpkrR",
                                               "wxrL",
                                               "wxrR"};
inline constexpr const char *groundPaths[] = {"sim/cockpit/electrical/gpu_on",
                                              "sim/flightmodel2/gear/is_chocked",
                                              "sim/aircraft/overflow/pushback_attached",
                                              "1-sim/ckpt/lamps/primExtPwrAVAIL",
                                              "1-sim/ckpt/lamps/secExtPwrAVAIL",
                                              "1-sim/anim/doorL1",
                                              "1-sim/anim/doorL2",
                                              "1-sim/anim/doorL3",
                                              "1-sim/anim/doorL4",
                                              "1-sim/anim/doorL5",
                                              "1-sim/anim/doorR1",
                                              "1-sim/anim/doorR2",
                                              "1-sim/anim/doorR3",
                                              "1-sim/anim/doorR4",
                                              "1-sim/anim/doorR5",
                                              "1-sim/anim/doorFwd",
                                              "1-sim/anim/doorAft",
                                              "1-sim/anim/doorBulk",
                                              "1-sim/anim/service/1gpu777wirehide",
                                              "1-sim/anim/service/2gpu777wirehide",
                                              "1-sim/anim/service/fuel777lhosehide",
                                              "1-sim/anim/service/fuel777rhosehide",
                                              "1-sim/anim/service/stairsslide",
                                              "1-sim/anim/service/stairsaftslide",
                                              "1-sim/anim/service/stairssecslide",
                                              "1-sim/anim/service/cateringtruckpillar",
                                              "1-sim/anim/service/deiceSpray1hide",
                                              "1-sim/anim/service/baggageconvline",
                                              "1-sim/anim/service/baggageconvlineaft",
                                              "1-sim/anim/service/gculhosehide",
                                              "1-sim/anim/service/gcurhosehide",
                                              "1-sim/anim/service/gsulhosehide",
                                              "1-sim/anim/service/gsurhosehide",
                                              "1-sim/anim/service/lsu777hosehide",
                                              "1-sim/anim/service/water777hosehide",
                                              "1-sim/anim/service/lavatoryservicelift",
                                              "1-sim/anim/service/caterigtrucklift",
                                              "1-sim/anim/service/cateringtruckforwarddoor",
                                              "1-sim/anim/service/cateringtruckreardoor",
                                              "1-sim/anim/service/fuel777lllift",
                                              "1-sim/anim/service/fuel777rllift",
                                              "1-sim/anim/service/mdlliftingFwd",
                                              "1-sim/anim/service/mdlliftingAft",
                                              "1-sim/anim/service/tug2lift",
                                              "1-sim/anim/service/tug2prkbrake",
                                              "1-sim/anim/service/tug2pushpull",
                                              "1-sim/anim/service/stairssliderflaps",
                                              "1-sim/anim/service/stairsaftsliderflaps",
                                              "1-sim/anim/service/stairssecsliderflaps",
                                              "1-sim/anim/service/caterigtruckrampfwd",
                                              "1-sim/anim/service/mdlfrontliftcargo",
                                              "1-sim/anim/service/mdlmainliftcargo",
                                              "1-sim/anim/service/mdltrack",
                                              "1-sim/anim/service/deicercabincraneangle",
                                              "1-sim/anim/service/deicercabinturn",
                                              "1-sim/anim/service/deicercraneangle",
                                              "1-sim/anim/service/stairswheelturn",
                                              "1-sim/anim/service/caterigtruckwheelturn",
                                              "1-sim/anim/service/baggageconvwheelturn",
                                              "1-sim/anim/service/deicerwheelturn",
                                              "1-sim/anim/service/lavatoryservicewheelturn",
                                              "1-sim/anim/service/mdlwheelturn",
                                              "1-sim/anim/service/cobuswheelturn"};
inline constexpr const char *groundLabels[] = {"GPU",
                                               "CHOCKS",
                                               "TUG",
                                               "PRIMARY EXT PWR",
                                               "SECONDARY EXT PWR",
                                               "DOOR L1",
                                               "DOOR L2",
                                               "DOOR L3",
                                               "DOOR L4",
                                               "DOOR L5",
                                               "DOOR R1",
                                               "DOOR R2",
                                               "DOOR R3",
                                               "DOOR R4",
                                               "DOOR R5",
                                               "FWD CARGO",
                                               "AFT CARGO",
                                               "BULK CARGO",
                                               "GPU 1 CABLE",
                                               "GPU 2 CABLE",
                                               "LEFT FUEL HOSE",
                                               "RIGHT FUEL HOSE",
                                               "FWD STAIRS",
                                               "AFT STAIRS",
                                               "MID STAIRS",
                                               "CATERING",
                                               "DEICING",
                                               "FWD BELT",
                                               "AFT BELT",
                                               "LEFT GCU HOSE",
                                               "RIGHT GCU HOSE",
                                               "LEFT GSU HOSE",
                                               "RIGHT GSU HOSE",
                                               "LAVATORY HOSE",
                                               "WATER HOSE",
                                               "LAVATORY LIFT",
                                               "CATERING LIFT",
                                               "CATERING FRONT DOOR",
                                               "CATERING REAR DOOR",
                                               "LEFT FUEL LIFT",
                                               "RIGHT FUEL LIFT",
                                               "FWD LOADER",
                                               "AFT LOADER",
                                               "FF TUG LIFT",
                                               "FF TUG BRAKE",
                                               "FF TUG DIRECTION",
                                               "FWD STAIR FLAPS", "AFT STAIR FLAPS", "MID STAIR FLAPS",
                                               "CATERING RAMP", "LOADER FRONT CARGO", "LOADER MAIN CARGO",
                                               "LOADER TRACK", "DEICER CAB ANGLE", "DEICER ROTATION",
                                               "DEICER BOOM", "STAIR STEERING", "CATERING STEERING",
                                               "BELT STEERING", "DEICER STEERING", "LAVATORY STEERING",
                                               "LOADER STEERING", "BUS STEERING"};
static_assert(std::size(groundLabels) == std::size(groundPaths));
inline constexpr const char *cautionNames[] = {
    "altnVentFAULT",  "apuFault",      "c1AirFAULT",       "c1ElecFAULT",   "c2AirFAULT",    "c2ElecFAULT",
    "ccdLeftINOP",    "ccdRightINOP",  "ckptDoorLockFail", "leftElecFAULT", "leftEngFAULT",  "printerFail",
    "rightElecFAULT", "rightEngFAULT", "winHeatLFINOP",    "winHeatLSINOP", "winHeatRFINOP", "winHeatRSINOP"};
inline constexpr const char *damageNames[] = {
    "AOABrokenL", "AOABrokenR", "IceDetectorBrokenL", "IceDetectorBrokenR",
    "TATBroken", "bladeBrokenL", "bladeBrokenR", "eeStairsBroken",
    "engineBrokenL", "engineBrokenR", "gearFBroken", "gearLBroken",
    "gearRBroken", "pitotBroken1R", "pitotBroken2R", "pitotBrokenL",
    "slatBrokenL", "slatBrokenR", "tailskidBroken", "tailstrikeAssamblyBroken",
    "wingStaticBrokenL", "wingStaticBrokenR"};
inline constexpr const char *overheadNames[] = {
    "primExtPwrON", "secExtPwrON", "leftBusTieISLN", "rightBusTieISLN",
    "leftDRIVE", "rightDRIVE", "cabinOFF", "seatsOFF",
    "fltControlHydLeftClosed", "fltControlHydCtrClosed", "fltControlHydRightClosed", "fltControlWingLeftClosed",
    "fltControlWingCtrClosed", "fltControlWingRightClosed", "fuelAuxPumpPRESS", "fuelXaftVALVE",
    "fuelXfwdVALVE", "fuelJettArmVALVE", "fuelJettLeftNozzleVALVE", "fuelJettRightNozzleVALVE",
    "airLeftBleedIslnCLOSED", "airCtrtBleedIslnCLOSED", "airRightBleedIslnCLOSED", "airLeftTrimOFF",
    "airRightTrimOFF", "airCondEquipCoolOVRD", "pressFwdMan", "pressAftMan",
    "ramAirPRESS", "ramAirUNLKD",
    "adiruOFF", "adiruONBAT", "autostartOFF", "cptCAUTION", "cptWARNING", "foCAUTION", "foWARNING",
    "leftBackupGenOFF", "rightBackupGenOFF", "gearBRKSRC", "primFlightCompDISCH", "thrustAsymCompOFF",
    "eecModeLeftALTN", "eecModeRightALTN", "cutoffLeftLGT", "cutoffRightLGT",
    "gndProxGND", "gndProxPROX", "gndProxRwyOVRD", "passOxyON", "hdgRefTRUE",
    "cargoFireAFT", "cargoFireDISCH", "cargoFireFWD", "cargoFireMAIN", "EVAC", "eltOVRD",
    "APUBTLDISCH", "ENGBTL1DISCH", "ENGBTL2DISCH", "apuFireDISCH", "engLeftFireDISCH", "engRightFireDISCH",
    "ccdLeftINBD", "ccdRightINBD", "ccdLeftLwrCtr", "ccdRightLwrCtr", "ckptDoorAutoUnlk",
    "doorLockGreen", "doorLockRed", "doorLockWhite", "mfdLeftINDB", "mfdRightINDB", "mfdLwrCtrINDB",
    "cduBuAct", "cduBuDSPY", "cduBuMSG", "cduBuOFST", "cduCptAct", "cduCptDSPY", "cduCptMSG",
    "cduCptOFST", "cduFoAct", "cduFoDSPY", "cduFoMSG", "cduFoOFST", "printerLowPaper", "printerPaperCut"};
// Two bits per signal. A missing, non-finite, or scheduled state is not OFF.
template <size_t N> struct Signals {
    static constexpr size_t count = N;
    std::array<uint32_t, (N + 31) / 32> known{}, active{};
    bool has(size_t i) const { return (known[i / 32] >> (i % 32)) & 1u; }
    bool on(size_t i) const { return (active[i / 32] >> (i % 32)) & 1u; }
    void mark(size_t i, bool on) {
        uint32_t bit = 1u << (i % 32);
        known[i / 32] |= bit;
        if (on)
            active[i / 32] |= bit;
        else
            active[i / 32] &= ~bit;
    }
    void write(Writer &w) const {
        for (size_t i = 0; i < known.size(); ++i) {
            w.u32(known[i]);
            w.u32(active[i]);
        }
    }
    void read(Reader &r) {
        for (size_t i = 0; i < known.size(); ++i) {
            known[i] = r.u32();
            active[i] = r.u32();
            check(!(active[i] & ~known[i]), "Invalid system state");
        }
        if constexpr (N % 32 != 0)
            check((known.back() >> (N % 32)) == 0, "Invalid system mask");
    }
    struct Diff {
        unsigned common = 0, different = 0;
        size_t first = N;
    };
    Diff compare(const Signals &peer) const {
        Diff d;
        for (size_t i = 0; i < N; ++i)
            if (has(i) && peer.has(i)) {
                ++d.common;
                if (on(i) != peer.on(i)) {
                    if (!d.different)
                        d.first = i;
                    ++d.different;
                }
            }
        return d;
    }
};
using Failures = Signals<std::size(failureKeys)>;
using Ramp = Signals<std::size(groundPaths)>;
using Breakers = Signals<std::size(breakerNames)>;
using Cautions = Signals<std::size(cautionNames)>;
// Physical FF meshes only. Keep indications (cables, fluids, deicing),
// aircraft doors and the tug out of the optional graphics overlay.
inline constexpr size_t serviceMeshes[] = {22, 23, 24, 25, 27, 28, 35, 36, 37, 38, 39, 40, 41, 42,
                                           46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62};
static_assert(serviceMeshes[std::size(serviceMeshes) - 1] < Ramp::count && std::size(serviceMeshes) < 32);
struct RampPositions {
    static constexpr size_t first = 5;
    static constexpr uint8_t missing = 255;
    std::array<uint8_t, Ramp::count - first> value{};
    uint32_t meshes = 0;
    RampPositions() { value.fill(missing); }
    uint8_t at(size_t i) const { return i < first ? missing : value.at(i - first); }
    void set(size_t i, double v) {
        if (i >= first && std::isfinite(v) && v >= 0 && v <= 1)
            value.at(i - first) = uint8_t(std::round(v * 100));
    }
    void write(Writer &w) const {
        w.u32(meshes);
        for (auto n : value)
            w.u8(n);
    }
    void read(Reader &r) {
        meshes = r.u32();
        check(!(meshes >> std::size(serviceMeshes)), "Invalid service mesh mask");
        for (auto &v : value) {
            v = uint8_t(r.u8());
            check(v <= 100 || v == missing, "Invalid ramp position");
        }
    }
    unsigned different(const RampPositions &p) const {
        unsigned d = 0;
        for (size_t i = 0; i < value.size(); ++i)
            d += value[i] <= 100 && p.value[i] <= 100 && std::abs(int(value[i]) - p.value[i]) > 5;
        return d;
    }
};
using Damage = Signals<std::size(damageNames)>;
using Overhead = Signals<std::size(overheadNames)>;

// A tug is a small enum. A peer can never supply a path or dataref string.
inline constexpr const char *tugModels[] = {"", "AST-1X.tug", "AST-3F.tug", "AP88.tug"};
struct TugState {
    enum : uint8_t { Present = 1, Running = 2, Attached = 4, Slave = 8, Planned = 16, Done = 32, Armed = 64 };
    uint8_t flags = 0, tug = 0;
    uint32_t library = 0;
    bool has(uint8_t flag) const { return flags & flag; }
    bool compatible(const TugState &p) const {
        return has(Present) && p.has(Present) && library && library == p.library;
    }
    void write(Writer &w) const {
        w.u8(flags);
        w.u8(tug);
        w.u32(library);
    }
    void read(Reader &r) {
        flags = uint8_t(r.u8());
        tug = uint8_t(r.u8());
        library = r.u32();
        check(flags < 128 && tug < std::size(tugModels) &&
              (has(Present) || (!flags && !library && !tug)) &&
              (!has(Armed) || (has(Slave) && library)), "Invalid BetterPushback state");
    }
};
// The openSAM API exposes the local aircraft's own state machine. Native
// scenery animation datarefs describe the last rendered object, not our stand.
struct BridgeState {
    enum : uint8_t { Disabled, Idle, Parked, Select, Ready, Docking, Docked, Leaving, Cannot, Missing };
    uint8_t stage = Missing, doors = 0;
    bool capable = false, consent = false, automatic = false;
    bool busy() const { return doors || stage == Docking || stage == Docked || stage == Leaving; }
    const char *label() const {
        constexpr const char *names[] = {"Disabled", "Idle", "Parked", "Select", "Ready", "Docking",
                                         "Docked", "Retracting", "No bridge", "No data"};
        return names[stage];
    }
    void write(Writer &w) const {
        w.u8(stage);
        w.u8(uint8_t(doors | (capable ? 32 : 0) | (consent ? 64 : 0) | (automatic ? 128 : 0)));
    }
    void read(Reader &r) {
        stage = uint8_t(r.u8());
        unsigned flags = r.u8();
        doors = uint8_t(flags & 31);
        capable = flags & 32;
        consent = flags & 64;
        automatic = flags & 128;
        check(stage <= Missing && (!automatic || consent) && (!consent || capable) &&
              (!capable || (stage != Disabled && stage != Missing)), "Invalid jetway status");
    }
};
struct ExtraSystems {
    // Additional capabilities are sent independently of the legacy byte.
    enum : uint8_t { Guarded = 1, Actions = 2, ReverseCB = 4, Doors = 8, DamageFollow = 16 };
    uint8_t options = 0;
    uint16_t openGuards = 0, webPort = 0;
    Signals<20> xpDoors;
    uint32_t doorCommands = 0;
    std::array<uint32_t, (Breakers::count + 31) / 32> mirroredCB{};
    SystemReadings readings;
    FmcLive fmc;
    EngineFrame engines;
    bool followsCB(size_t i) const { return mirroredCB.at(i / 32) & (1u << (i % 32)); }
    enum : uint8_t { Ground = 1, Faults = 2, Pulls = 8, Align = 16, Tow = 32, Efb = 64, Visual = 128 };
    uint8_t consent = 0;
    bool parked = false;
    Ramp ramp;
    RampPositions positions;
    Damage damage;
    unsigned availableMeshes(const ExtraSystems &cap) const {
        unsigned count = 0;
        for (size_t j = 0; j < std::size(serviceMeshes); ++j) {
            size_t i = serviceMeshes[j];
            count += (positions.meshes & (1u << j)) && positions.at(i) <= 100 && cap.positions.at(i) <= 100;
        }
        return count;
    }
    Overhead overhead;
    TugState bp;
    BridgeState bridge;
    bool tugBusy() const { return bp.has(TugState::Running | TugState::Attached); }
    bool blockedForTow() const {
        if (bridge.busy())
            return true;
        // External power, chocks, doors, hoses, lifts and the FF tug. Do not
        // treat the CAPT's own BP attachment as a second FF pushback.
        for (size_t i = 0; i < Ramp::count; ++i)
            if (i != 2 && i != 3 && i != 4 && i != 44 && i != 45 && i < 46 && ramp.has(i) && ramp.on(i))
                return true;
        return false;
    }
    Cautions cautions;
    Breakers breakers;
    std::array<uint32_t, (Breakers::count + 31) / 32> pullable{};
    bool allowsPull(size_t i) const { return (pullable[i / 32] >> (i % 32)) & 1u; }
    unsigned pairedPulls(const ExtraSystems &source) const {
        unsigned count = 0;
        for (size_t i = 0; i < Breakers::count; ++i)
            if (allowsPull(i) && breakers.has(i) && source.breakers.has(i))
                ++count;
        return count;
    }
    Failures failures;
    void write(Writer &w) const {
        w.u8(uint8_t(consent | (parked ? 4 : 0)));
        ramp.write(w);
        damage.write(w);
        overhead.write(w);
        bp.write(w);
        positions.write(w);
        bridge.write(w);
        cautions.write(w);
        breakers.write(w);
        for (auto caps : pullable)
            w.u32(caps);
        if (consent & Faults)
            failures.write(w);
        w.u8(options);
        w.u16(openGuards);
        w.u16(webPort);
        xpDoors.write(w);
        w.u32(doorCommands);
        for (auto bits : mirroredCB)
            w.u32(bits);
        readings.write(w);
        fmc.write(w);
        engines.write(w);
    }
    void read(Reader &r) {
        auto bits = r.u8();
        consent = uint8_t(bits & 251);
        parked = (bits & 4) != 0;
        ramp.read(r);
        damage.read(r);
        overhead.read(r);
        bp.read(r);
        positions.read(r);
        bridge.read(r);
        cautions.read(r);
        breakers.read(r);
        for (auto &caps : pullable)
            caps = r.u32();
        check((pullable.back() >> (Breakers::count % 32)) == 0, "Invalid CB mask");
        if (consent & Faults)
            failures.read(r);
        options = uint8_t(r.u8());
        openGuards = uint16_t(r.u16());
        webPort = uint16_t(r.u16());
        check(options < 32 && openGuards < (1u << 13) &&
                  (!webPort || (webPort >= 1024 && webPort <= 65532)), "Invalid expansion settings");
        xpDoors.read(r);
        doorCommands = r.u32();
        check(doorCommands < (1u << 20), "Invalid door mask");
        for (auto &bits : mirroredCB)
            bits = r.u32();
        check(!(mirroredCB.back() >> (Breakers::count % 32)), "Invalid CB response mask");
        readings.read(r);
        fmc.read(r);
        engines.read(r);
    }
    string diff(const ExtraSystems &p) const {
        if (auto issue = fmc.diff(p.fmc); !issue.empty()) return issue;
        auto c = cautions.compare(p.cautions);
        if (c.different)
            return cautionNames[c.first];
        auto d = damage.compare(p.damage);
        if (d.different)
            return string("FF / ") + damageNames[d.first];
        auto h = overhead.compare(p.overhead);
        if (h.different)
            return overheadNames[h.first];
        auto b = breakers.compare(p.breakers);
        if (b.different)
            return string("FF CB / ") + breakerNames[b.first];
        if (consent & p.consent & Faults) {
            auto f = failures.compare(p.failures);
            if (f.different)
                return string("FAIL / ") + failureKeys[f.first];
        }
        auto g = ramp.compare(p.ramp);
        if (g.different)
            return groundLabels[g.first];
        return {};
    }
};
} // namespace crew
