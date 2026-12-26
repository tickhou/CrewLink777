#pragma once
#include "link.hpp"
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
                                              "1-sim/anim/service/baggageconvlineaft"};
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
                                               "AFT BELT"};
static_assert(std::size(groundLabels) == std::size(groundPaths));
inline constexpr const char *cautionNames[] = {
    "altnVentFAULT",  "apuFault",      "c1AirFAULT",       "c1ElecFAULT",   "c2AirFAULT",    "c2ElecFAULT",
    "ccdLeftINOP",    "ccdRightINOP",  "ckptDoorLockFail", "leftElecFAULT", "leftEngFAULT",  "printerFail",
    "rightElecFAULT", "rightEngFAULT", "winHeatLFINOP",    "winHeatLSINOP", "winHeatRFINOP", "winHeatRSINOP"};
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
struct ExtraSystems {
    enum : uint8_t { Ground = 1, Faults = 2, Pulls = 8, Align = 16 };
    uint8_t consent = 0;
    bool parked = false;
    Ramp ramp;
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
        cautions.write(w);
        breakers.write(w);
        for (auto caps : pullable)
            w.u32(caps);
        if (consent & Faults)
            failures.write(w);
    }
    void read(Reader &r) {
        auto bits = r.u8();
        check(bits < 32, "Invalid training flags");
        consent = uint8_t(bits & 27);
        parked = (bits & 4) != 0;
        ramp.read(r);
        cautions.read(r);
        breakers.read(r);
        for (auto &caps : pullable)
            caps = r.u32();
        check((pullable.back() >> (Breakers::count % 32)) == 0, "Invalid CB mask");
        if (consent & Faults)
            failures.read(r);
    }
    string diff(const ExtraSystems &p) const {
        auto c = cautions.compare(p.cautions);
        if (c.different)
            return cautionNames[c.first];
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
