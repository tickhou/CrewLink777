#pragma once
#include "ff_timers.hpp"
#include "ff_controls.hpp"
#include "shared_systems.hpp"
#include <set>

namespace crew {
// Offline FF situation data only. Section names, labels, paths, strings and
// settings stay local. The wire order is defined by the matching local layouts.
struct FFStateFields {
    using Files = std::map<string, Bytes>;
    struct Stats {
        size_t failures = 0, active = 0, aliases = 0, values = 0, modules = 0;
        size_t changedValues = 0, changedTimers = 0;
    };
    enum class Mode { Systems, Faults };
    static std::vector<string> names(Mode mode = Mode::Systems) {
        // These are the only modules containing native failure records or
        // their duplicate references. No cockpit or load values in this mode.
        if (mode == Mode::Faults)
            return {"failures.state.ini", "mcp.state.ini", "electrical.state.ini", "hydraulics.state.ini"};
        std::vector<string> out;
        for (auto module : {"failures", "mcp", "electrical", "hydraulics", "interaction", "flightcontrols",
                            "fire", "fuelsystem", "apu", "engines", "airsystem", "gearsystem", "ice", "efis",
                            "service", "efb", "tmcs", "cduModule", "miscDevices", "sensors", "warning",
                            "radioAltimeter", "stbyInst", "radios", "transponder", "gedw"})
            out.push_back(string(module) + ".state.ini");
        return out;
    }

  private:
    static constexpr int64_t scale = 1000000, limit = int64_t(FFTimers::high);
    static constexpr size_t maxValues = 6144, maxAliases = 512;
    static constexpr unsigned version = 3;
    // Preserve the native six decimals exactly, including expired/zero timers.
    static int64_t decimal(const string &text) {
        size_t start = !text.empty() && text[0] == '-' ? 1 : 0;
        check(text.size() >= start + 8 && text.size() <= start + 20 && text[text.size() - 7] == '.',
              "Invalid FF decimal");
        int64_t n = 0;
        for (size_t i = start; i < text.size(); ++i) {
            if (i == text.size() - 7)
                continue;
            int digit = text[i] - '0';
            check(digit >= 0 && digit <= 9 && n <= (limit - digit) / 10, "Invalid FF number");
            n = n * 10 + digit;
        }
        return start ? -n : n;
    }
    static string format(int64_t v) {
        check(v >= -limit && v <= limit, "Invalid FF number");
        auto n = v < 0 ? -v : v;
        return (v < 0 ? "-" : "") + std::to_string(n / scale) + "." + std::to_string(scale + n % scale).substr(1);
    }
    struct Range {
        int low, high;
        bool flag = false, discrete = false;
        void validate(int64_t v) const {
            check(v >= low * scale && v <= high * scale && (!(flag || discrete) || v % scale == 0),
                  "FF system value outside supported range");
        }
    };
    using Rules = std::map<string, std::map<string, Range>>;
    static Rules rules() {
        Rules out;
        auto add = [&](const string &mod, const string &section, const string &keys, int lo = 0, int hi = 1,
                       bool flag = false, bool discrete = false) {
            std::istringstream tokens(keys);
            string key;
            while (tokens >> key)
                out[mod][section + "\n" + key + (flag ? ">bool" : ">num")] = {lo, hi, flag, discrete};
        };
        auto flags = [&](const string &mod, const string &sec, const string &keys) {
            add(mod, sec, keys, 0, 1, true);
        };
        auto steps = [&](const string &mod, const string &sec, const string &keys, int lo = 0, int hi = 1) {
            add(mod, sec, keys, lo, hi, false, true);
        };
        flags("mcp", "", "ap at");
        flags("mcp", "mcp", "isFpa isMach isSpdOpen isTrk isVsOpen");
        add("mcp", "mcp", "alt", 0, 60000);
        add("mcp", "mcp", "spd", 0, 500);
        add("mcp", "mcp", "hdgTrk", 0, 360);
        add("mcp", "mcp", "vsFpa", -12000, 12000);
        add("mcp", "mcp", "status", 0, 16);
        add("mcp", "alt", "inc", 100, 1000);
        flags("mcp", "alt", "min");
        for (auto &s : ffSelectors)
            add("interaction", "ckpt", s.name, s.first, s.last, false, true);
        for (auto key : ffLatches)
            add("interaction", "ckpt", key, 0, 1, false, true);
        for (auto breaker : breakerNames)
            steps("interaction", "ckpt", breaker);
        for (auto key : ffTemperatures)
            add("interaction", "ckpt", key, 0, 360);
        // Maintained cockpit positions only. Do not replay test, push, PTT,
        // camera, seat, pedal adjustment or personal audio controls.
        steps("interaction", "ckpt",
              "adiruSwitch altnFlapsArmCover altnVentButtonCover backupWindowHeatLCover "
              "backupWindowHeatLSwitch backupWindowHeatRCover backupWindowHeatRSwitch "
              "cutoffLeftLever cutoffRightLever eecModeLSwitch eecModeLSwitchCover eecModeRSwitch "
              "eecModeRSwitchCover emerLightCover gearLockAltnCover gearLockAltnSwitch gndProxFlapCover "
              "gndProxGearCover gndProxTerrCover hdgRefButton hdgRefButtonCover leftGenDriveCover "
              "rightGenDriveCover primaryFlightCompCover primaryFlightCompSwitch ramAirSwitchCover "
              "stabLeftCutoutCover stabLeftCutoutSwitch stabRightCutoutCover stabRightCutoutSwitch "
              "standbyPowerCover suppOxyCover");
        steps("interaction", "ckpt",
              "altnFlapsSwitch apuSwitch eecStartLeftSwitch eecStartRightSwitch emerLightSwitch "
              "gearHandle leftPressManualSwitch rightPressManualSwitch standbyPowerSwitch", 0, 3);
        add("interaction", "ckpt", "flapLever", -1, 40);
        add("interaction", "ckpt", "thrustLevers reverseLevers trimLever", -180, 180);
        add("interaction", "ckpt", "parkbrake");
        add("interaction", "reverser", "left right", -1, 1);
        add("interaction", "ckpt/spoilerLever", "1 2", -180, 180);
        for (string area : {"Tail", "Wing"})
            for (string channel : {"L", "C", "R"}) {
                auto stem = "fltControl" + area + "HydValvePower" + channel;
                steps("interaction", "ckpt", stem + "Cover " + stem + "Switch");
            }
        // Only stable equipment presence. No service progress, pending
        // requests, operator overrides, saved tug physics or EFB page data.
        for (auto key : {"stairsFwd", "gpu1Avail", "cater", "hyd", "tire", "fuelR", "gpu2Avail", "bus",
                         "gsuRight", "bluFwd", "chocks", "cLoader", "lsu", "water", "stairsAft",
                         "stairsSec", "gsuLeft", "deice", "bluAft", "transport", "engine", "fuelL",
                         "gate", "gcu2", "gcu1"})
            add("service", string("ground/") + key, "status", 0, 1, false, true);
        add("service", "service/fuel/current", "1 2 3 4", 0, 400000);
        add("efb", "", "efb1Brt efb2Brt");
        flags("efb", "efb1State", "on");
        flags("efb", "efb2State", "on");
        for (auto mode : {"isCrt", "isBaroStd", "isMtrs", "isFpv", "isMinsRst", "baroModeHpa", "isTerr",
                          "isPos", "isData", "isArpt", "isWpt", "isSta", "isWxr", "isTfc"})
            flags("efis", string("efisCtrlPanel/") + mode, "1 2");
        add("efis", "efisCtrlPanel/baroIn", "1 2", 15, 40);
        add("efis", "efisCtrlPanel/baroHpa", "1 2", 500, 1400);
        add("efis", "efisCtrlPanel/minsBaro", "1 2", -2000, 60000);
        add("efis", "efisCtrlPanel/minsRadio", "1 2", -20, 3000);
        // Autothrottle, thrust reference, CDU/FMC connectivity and standby instruments.
        // The native AFDS and FMC archives are handled separately by FFCheckpoint.
        flags("tmcs", "", "isOk");
        steps("tmcs", "", "armedClbThrRefMode thrRefMode", 0, 32);
        steps("tmcs", "", "powerUpSide side", 0, 3);
        add("tmcs", "", "assumedTemp", -100, 100);
        flags("tmcs", "AT", "isDisconnectWarn prevIsMachTgt");
        steps("tmcs", "AT", "mode prevMode", 0, 32);
        steps("tmcs", "AT", "side", 0, 3);
        add("tmcs", "AT", "prevGs prevIas", -200, 2000);
        add("tmcs", "AT", "target", -2, 2);
        flags("tmcs", "AT/atArmSwitch", "1 2");
        add("tmcs", "thrRef", "1 2", -5, 200);
        add("tmcs", "AT/spdModeOutRateLim", "prevVal", -5, 5);
        for (string side : {"Left", "Right"}) {
            auto asmSide = "AT/ASM-" + side;
            flags("tmcs", asmSide, side + "atArmSwitch " + side + "isActive " + side + "isOk");
            add("tmcs", asmSide, side + "leverPos " + side + "target", -2, 2);
        }
        for (string filter : {"AT/iasLp", "AT/tgtSpdLp", "AT/spdModeOutLp"}) {
            flags("tmcs", filter, "initialized");
            add("tmcs", filter, "lastValue", -200, 2000);
        }
        for (string cdu : {"cdu1", "cdu2", "cdu3"}) {
            steps("cduModule", cdu, "fmcConnectionStatus", 0, 16);
            steps("cduModule", cdu, "softwareSide", 0, 3);
            flags("cduModule", cdu, "isPoweredBefore");
            add("cduModule", cdu, "fmcConnTimer poweredSec unPoweredSec", -60, 2000000);
        }
        flags("miscDevices", "amuStationCard", "biteTestPassed started");
        for (string card : {"obs", "sObs", "cpt", "fo", "timer"})
            flags("miscDevices", "amuStationCard/" + card, "cardFail");
        add("stbyInst", "", "const.baroSettingIn", 15, 40);
        flags("stbyInst", "", "isBaroSettingStd isHpa isInAppMode isInBcrsMode");
        steps("stbyInst", "", "isfdAttState isfdState", 0, 32);
        add("stbyInst", "", "isfdInitialAlignToFailTimer isfdTimer timerEtSecAuto", -500, 400000);
        for (string filter : {"iasFilter", "altFilter"}) {
            flags("stbyInst", filter, "initialized");
            add("stbyInst", filter, "lastValue", -10000, 100000);
        }
        for (auto counter : {"pointerSec", "minutesChr", "secondsChr", "secondsEt"})
            add("stbyInst", counter, "1 2", -1, 400000);
        for (auto state : {"chrReset", "chrStop", "chrStart", "isInTimeMode"})
            flags("stbyInst", state, "1 2");
        for (string side : {"Left", "Right", "Center"}) {
            flags("radioAltimeter", "", "isPowered" + side + " prevIsPowered" + side);
            add("radioAltimeter", "", "testTimer" + side, -600, 600);
            flags("radioAltimeter", "lowPass" + side, "initialized");
            add("radioAltimeter", "lowPass" + side, "lastValue", -10000, 100000);
        }
        // Keep transmit flags, audio routing, online squawk and XP mode local.
        flags("radios", "", "isOk isPowered");
        for (string n : {"1", "2", "3"}) {
            steps("radios", "vhfTransceiver" + n, "1 2", 0, 150000);
            steps("radios", "ilsReceiver" + n, "2", 0, 120000);
            flags("radios", "ilsReceiver" + n + "bus", "isDmeOk isGsOk isLocOk isOk");
            flags("radios", "radioPanel" + n, "1");
            steps("radios", "radioPanel" + n, "2", 0, 8);
            if (n == "3")
                continue;
            steps("radios", "hfTransceiver" + n, "1 2", 0, 30000);
            steps("radios", "vorReceiver" + n, "1", 0, 120000);
            steps("radios", "vorReceiver" + n + "bus", "activeFreq", 0, 120000);
            flags("radios", "vorReceiver" + n + "bus", "isDmeOk isOk");
            steps("radios", "adfReceiver" + n, "1 2", 0, 2000000);
            steps("radios", "adfReceiver" + n + "bus", "activeFreq", 0, 2000000);
            flags("radios", "adfReceiver" + n + "bus", "isOk");
            add("transponder", "xpndr/" + n, "alt", -10000, 100000);
            steps("transponder", "xpndr/" + n, "sourse", 0, 3);
            flags("transponder", "xpndr/" + n, "on adsb");
        }
        // Sensor failures and warning equipment. Calibration, warning
        // inhibition tables, speech, clocks and electrical IDs stay local.
        for (string stem : {"staticRight", "staticCenter", "staticLeft", "staticEngL", "staticEngR",
                            "staticTailL", "staticTailR", "staticCabin", "pitotLeft", "pitotRight",
                            "pitotCenter", "aoaLeft", "aoaRight", "tat"}) {
            auto sec = "sensors/" + stem;
            bool pair = stem.rfind("static", 0) == 0 && stem != "staticCabin";
            for (int i = 1; i <= (pair ? 2 : 1); ++i) {
                auto probe = pair ? sec + "/" + std::to_string(i) : sec;
                flags("sensors", probe, "hFail mechFail pwr");
                add("sensors", probe, "data", -500, 1000);
                add("sensors", probe, "ice", 0, 100);
            }
            for (auto suffix : {"/adm", "/sadm", "/connector"}) {
                flags("sensors", sec + suffix, "failed");
                add("sensors", sec + suffix, "value", -500, 1000);
            }
        }
        flags("warning", "weu", "areTwo isOne");
        flags("warning", "weu/isSwfOk", "1 2");
        for (string n : {"1", "2"}) {
            flags("warning", "weu/isOk/" + n, "1 2");
            flags("warning", "weu/isFailed/" + n, "1 2");
            flags("warning", "speakers/" + n, "isFailed isOk");
            flags("warning", "stickShakers/" + n, "isFailed isOk isShortCircuit");
            for (string channel : {"1", "2"}) {
                auto sec = "weu/swfPerChanData/" + n + "/" + channel;
                flags("warning", sec, "autoSlatsFlag stickShakerFlag");
                flags("warning", sec + "/alertFlags", "isLowSpeed isOverspeed");
                flags("warning", sec + "/pliFlag", "isOn");
            }
        }
        add("flightcontrols", "conts", "lail lelv lflpn rail relv rflpn rtrim rud stab", -2, 2);
        for (int i = 1; i <= 14; ++i) {
            auto n = std::to_string(i);
            add("flightcontrols", "conts", "spoi" + n, -2, 2);
            for (string s : {"slats", "flaps"})
                if (s == "slats" || i <= 4) {
                    flags("flightcontrols", s + "/fail", n);
                    add("flightcontrols", s + "/sPos", n, -1, 50);
                }
        }
        for (auto s : {"slats", "flaps"}) {
            flags("flightcontrols", s, "asym");
            add("flightcontrols", s, "com pos mode nof", -1, 50);
        }
        flags("flightcontrols", "tac", "on state");
        steps("flightcontrols", "tac", "comm");
        add("flightcontrols", "pfcTbl", "U", -400, 1500);
        add("flightcontrols", "flaps", "spdLimit", -100, 1000);
        // Dynamic xList/dList topology, request tokens, source references,
        // design capacities and rated currents are local to the FF instance.
        for (string name : {"main", "apu", "spar", "emerLt/L1", "emerLt/L3", "emerLt/L4R4",
                            "emerLt/R1L2", "emerLt/R2", "emerLt/R3"}) {
            auto sec = "battery/" + name;
            add("electrical", sec, "charge", 0, 200);
            add("electrical", sec, "current load", -5000, 5000);
            flags("electrical", sec, "powered");
        }
        flags("electrical", "battery/main", "backupFlag");
        flags("electrical", "psaBackup", "left center");
        add("electrical", "consume/battery",
            "mainC apuC sparC emerLtBatL1C emerLtBatL3C emerLtBatL4R4C emerLtBatR1L2C "
            "emerLtBatR2C emerLtBatR3C", 0, 200);
        add("electrical", "consume/elt", "charge", 0, 10000);
        for (auto sec : {"consume/filter", "consume/level"})
            add("electrical", sec, "buL buR con idgL idgR", -1, 100);
        for (string name : {"exP", "exS", "buL", "buR", "idgL", "idgR", "pmgL1", "pmgL2",
                            "pmgR1", "pmgR2", "apu", "rat"}) {
            auto g = "generator/" + name;
            add("electrical", g, "load shedLoad", -100, 10000);
            add("electrical", g, "A", 0, 2000);
            add("electrical", g, "nominal filter level", -1, 100);
            add("electrical", g, "n", -100, 400);
            add("electrical", g, "temp", -200, 2000);
            steps("electrical", g, "avail breaker button fault notInhibited", 0, 4);
            flags("electrical", g, "powered");
        }
        add("hydraulics", "qty", "1 2 3", 0, 2);
        add("hydraulics", "rat", "comm pos");
        flags("hydraulics", "rat", "autoArmed");
        flags("hydraulics", "chis", "active noseOpen slatsIsolated");
        add("hydraulics", "chis",
            "activationTime enginesRunningTime lowPressureTime lowSpeedResetTime normalQtyTime "
            "noseRecoveryTime pumpResetTime", -60, 2000000);
        for (int i = 1; i <= 8; ++i)
            add("hydraulics", "fltctlPwr/" + std::to_string(i), "com state", 0, 4);
        for (int i = 1; i <= 4; ++i) {
            auto n = std::to_string(i);
            for (auto s : {"prim/" + n, "dem/" + n}) {
                flags("hydraulics", s, "aduFail fail ovht");
                flags("hydraulics", s, "isRunToLowPress");
                add("hydraulics", s, "loTemp", -200, 1000);
                add("hydraulics", s, "discTimer", -60, 400000);
                add("hydraulics", s + "/lamp", "state target", 0, 2);
                steps("hydraulics", s + "/lamp", "status", 0, 8);
                add("hydraulics", s, "press", -100, 10000);
                add("hydraulics", s, "temp", -200, 1000);
                add("hydraulics", s, "sel state vlv presel", -1, 8);
            }
            if (i <= 3) {
                auto b = "mainBottle/" + n;
                flags("fire", b, "fault");
                add("fire", b, "press", 0, 10000);
                add("fire", b, "squib state", 0, 8);
                for (string pump : {"/1", "/2"}) {
                    auto p = "pump/" + n + pump;
                    add("fuelsystem", p, "comm pos state", -1, 8);
                    add("fuelsystem", p, "press temp", -200, 1000);
                    add("fuelsystem", p, "cFactor", 0, 10);
                }
            }
        }
        add("fuelsystem", "qty", "1 2 3 4", 0, 400000);
        add("fuelsystem", "temp", "1 2 3", -200, 300);
        add("fuelsystem", "density", "1 2 3", 0, 20);
        add("fuelsystem", "engLeak", "1 2", 0, 100000);
        add("fuelsystem", "freeze", "act", -200, 100);
        add("gearsystem", "", "accumPress", 0, 10000);
        add("gearsystem", "", "parkbrake");
        flags("gearsystem", "", "gearAltn");
        add("gearsystem", "gear", "F L R ts");
        add("gearsystem", "gear/steerAngle", "1 2 3", -100, 100);
        add("gearsystem", "gearData", "gearTimerF gearTimerL gearTimerR gearTimerTS", -10, 1000);
        add("gearsystem", "gear.steerAngleDamper", "currentPos currentVel", -1000, 1000);
        add("gearsystem", "gear", "wowF", -2, 2);
        flags("gearsystem", "gear", "altnCom");
        flags("gearsystem", "gear/leverlock", "state");
        flags("gearsystem", "gear/gndFlag", "1 2");
        for (auto sec : {"gear/wowL", "gear/wowR", "gear/gndMax", "gear/axleStatus", "gear/steerLock"})
            add("gearsystem", sec, "1 2", -2, 4);
        add("gearsystem", "pressTrue/3", "1 2", 0, 1000);
        add("gearsystem", "ware/3", "1 2", 0, 10);
        for (string axle : {"1", "2"})
            for (string pair : {"1", "2", "3"}) {
                auto key = axle + "/" + pair;
                add("gearsystem", "pressTrue/" + key, "1 2", 0, 1000);
                add("gearsystem", "ware/" + key, "1 2", 0, 10);
                flags("gearsystem", "gear/gndDotFlag/" + key, "1 2");
            }
        add("airsystem", "", "cabinAlt", -10000, 80000);
        // A parked FF 2.6.7 save uses 99999 for the unset target.
        add("airsystem", "", "cabinAltTarget", -10000, 99999);
        add("airsystem", "", "cabinRate cabinRateTarget", -100000, 100000);
        add("airsystem", "", "cabinPress", 0, 300);
        add("airsystem", "bleed/press", "1 2 3", -100, 1000);
        add("airsystem", "bleed/temp", "1 2 3", -200, 2000);
        add("airsystem", "temp/act", "a aft b bulk c d e f fd fwd mAft mFwd supr", -200, 300);
        add("airsystem", "", "pVs", -100000, 100000);
        flags("airsystem", "", "trimLossFlag");
        flags("airsystem", "pilot/oxy", "blow masks passOxy suprnmryMasks suprnmryOxy");
        add("airsystem", "pilot/oxy", "crewPress paxPress suprnmryPress", 0, 10000);
        flags("airsystem", "equiCool", "fan");
        steps("airsystem", "equiCool", "state", 0, 8);
        for (auto sec : {"nRelief", "pRelief", "outflow/1", "outflow/2"})
            add("airsystem", sec, "comm pos vpos mode", -2, 8);
        for (auto sec : {"temp/set", "temp/delta", "temp/acD", "temp/trimAir"})
            add("airsystem", sec, "a aft b bulk c d e f fd fwd mAft mFwd supr master", -200, 500);
        add("airsystem", "cabinTempSetting", "a b c d e f supr", -100, 100);
        add("airsystem", "bleed/rate", "1 2 3", -100, 10000);
        add("airsystem", "ascpc", "aAlt cAlt la", -10000, 100000);
        flags("airsystem", "ascpc", "alertFlag profile vnav");
        steps("airsystem", "ascpc", "fmcFlightPhase mode side", -1, 32);
        for (auto sec : {"valve/1", "valve/2", "valve/3", "pack/1", "pack/2", "trim/1", "trim/2"}) {
            flags("airsystem", sec, "fire");
            add("airsystem", sec, "comm mode state target fault", -1, 8);
            add("airsystem", sec, "temp", -200, 2000);
        }
        flags("airsystem", "hydRequest", "1 2 3");
        flags("airsystem", "starter", "1 2");
        for (auto sec : {"isln", "islnFail", "bleedFailFlag", "islnReady", "recirc"})
            add("airsystem", sec, "1 2 3", -1, 8);
        for (auto sec : {"hotValveTemp", "ductPress", "demand", "packPress", "ductLeak", "inSupply",
                         "prePress", "feeder", "starterDrop", "postsupply", "predemand", "supply"})
            add("airsystem", sec, "1 2 3", -200, 2000);
        add("apu", "apu", "door doorComm ignition state switch", -2, 16);
        add("apu", "apu", "egt oilTemp oilPress oilQty", -200, 3000);
        add("apu", "apu", "ff", 0, 200000);
        add("apu", "apu", "n1", -100, 300);
        flags("apu", "apu", "inFlAutoStart readyForStart shutDownFlag startReq");
        flags("apu", "apu", "limit oilQtyIndicator");
        add("apu", "", "oilQty", 0, 200);
        add("apu", "apu", "oilSumpTemp oilSumpTopTemp", -200, 2000);
        add("apu", "apu", "coolingTimer fireIsoTimer restTimer switchTimer timeInOpp timeOutOpp", -100, 2000000);
        steps("apu", "apu", "startType nStarts30", -16, 128);
        for (auto sec : {"apu/isoVlv", "apu/dcPump", "apu/acPump", "apu/soVlv", "apu/fuelVlv"})
            add("apu", sec, "comm pos", -1, 2);
        flags("apu", "apu/dcPump", "failed");
        add("engines", "oilFilter", "1 2", 0, 10);
        add("engines", "oilQty", "1 2", 0, 200);
        add("engines", "oilQtyTrue", "1 2", 0, 200);
        flags("engines", "iO", "haveRun running");
        flags("engines", "iO/autostart", "on");
        add("engines", "iO/apu", "door iso isoComm mode n1 state", -10, 300);
        add("engines", "iO/apu", "egt oilTemp oilPress oilQty", -200, 3000);
        add("engines", "iO/apu", "ff", 0, 200000);
        for (auto sec : {"iO/apu/soVlv", "iO/apu/acPump", "iO/apu/dcPump"})
            add("engines", sec, "comm pos", -1, 2);
        flags("engines", "iO/apu/dcPump", "failed");
        add("ice", "manifoldTemp", "1 2", -200, 2000);
        add("ice", "fancaseTemp", "1 2", -200, 2000);
        add("ice", "fancaseLeak", "1 2", 0, 100);
        add("ice", "iO/windowHeater", "1 2 3 4", 0, 4);
        for (auto sec : {"iO/engineDamage", "iO/detectorMode", "iO/eai", "iO/eaiComm", "iO/detector", "iO/wai"})
            add("ice", sec, "1 2", 0, 100);
        add("ice", "iO/ice", "engL engR m nose stabL stabR tail winB winFL winFR winLL winRR wingL wingR "
                             "wiperL wiperR", 0, 100);
        add("ice", "iO/snow", "m", 0, 100);
        for (auto sec : {"iO/snow/wingL", "iO/snow/wingR", "iO/snow/fus", "iO/snow/stab"})
            add("ice", sec, "1 2 3 4 5 6 7 8 9", 0, 100);
        for (string n : {"1", "2"}) {
            auto e = "engine/" + n;
            flags("engines", e, "burning fail lit onFlag postIssue stable starting wasOn");
            add("engines", e, "n1 n2 n3", -100, 300);
            add("engines", e, "egt coreTemp egtn", -200, 3000);
            add("engines", e, "ff", 0, 200000);
            add("engines", e, "epr lever fuelVlv fuelVlvComm", -5, 10);
            add("engines", e + "/oil", "filter press qty qtyTrue tempP", -200, 3000);
            flags("engines", e, "vibMonitorFault");
            add("engines", e, "alternator bladeFault nonNormal reversLever reverseLever shutdownAlert use", -2, 100);
            add("engines", e, "dEGT dEPR dN1 dN2 n2Old egtPeak egtPeakMonitor target", -3000, 3000);
            add("engines", e + "/reverser", "pos", -1, 2);
            flags("engines", e + "/reverser", "fault");
            flags("engines", e + "/fadec", "idleHandoffPending");
            add("engines", e + "/fadec", "n1 n1old n2 target use", -100, 300);
            string io = n == "1" ? "iO/left" : "iO/right";
            flags("engines", io, "burning eecOn fail lit onFlag overheat reverserAvail shutdown stable "
                                 "starterOn vibMonitorFault wasOn");
            add("engines", io, "egt egtn oilPress oilTemp", -200, 3000);
            add("engines", io, "ff ffInd", 0, 200000);
            add("engines", io, "n1 n1Rate n2 n2Rate n3 target epr oilFilter oilQty oilQtyTrue", -100, 300);
            add("engines", io, "bladeFault eecMode igniter1 igniter2 interlock iso motor rev rimDemage rrev vlv",
                -2, 16);
            add("engines", io + "/vib", "1 2 3", -1, 100);
            for (auto root : {e, io}) {
                flags("engines", root + "/starter", "abort");
                add("engines", root + "/starter", "motor motorComm nnl stage vlv vlvComm", -2, 16);
                flags("engines", root + "/igniter", "immediate");
                for (string idx : {"1", "2"})
                    add("engines", root + "/igniter/" + idx, "comm state", -1, 4);
                auto eec = root + (root == e ? "/EEC" : "/eec");
                flags("engines", eec, "egtLimActive hold on soft");
                add("engines", eec, "pLast idleLine idleLineN1 maxLine maxLineN1", -5, 300);
            }
            add("ice", "detector/" + n, "acc af cycle mode status", -1, 10000);
            add("fuelsystem", "spar/" + n, "comm pos");
            flags("fuelsystem", "spar/" + n, "failed");
            for (auto s : {"wai/" + n, "eai/" + n}) {
                add("ice", s, "comm state", -1, 8);
                add("ice", s, "press", -100, 1000);
                flags("ice", s, "fault");
            }
        }
        // FF stores planned and actual fuel/weight separately. They legitimately
        // differ after burn or before boarding. Never change equipment capacities,
        // cabin geometry, seat preferences or the loading state machine itself.
        for (auto sec : {"fuel", "data/load/fuel"})
            add("gedw", sec, "aux center left right total", 0, 400000);
        add("gedw", "data/load/fuel", "upliftDty", 0, 20);
        add("gedw", "data/load/fuel", "upliftTemp", -150, 150);
        add("gedw", "loaded", "upliftDty", 0, 20);
        add("gedw", "loaded", "upliftQty", 0, 400000);
        steps("gedw", "loaded", "cargo cater freight fuel pax");
        add("gedw", "loaded", "percentCargo percentCater percentFreight percentFuel percentPax");
        for (auto sec : {"cargo", "data/load/cargo"}) {
            add("gedw", sec, "bulk fa ff total", 0, 300000);
            add("gedw", sec, "ld3 plt", 0, 128);
        }
        for (auto sec : {"freight", "data/load/freight"})
            add("gedw", sec, "total", 0, 300000);
        for (auto sec : {"pax", "data/load/pax"})
            steps("gedw", sec, "first buss econ crew total", 0, 700);
        add("gedw", "data/load/pax", "weight", 0, 300000);
        add("gedw", "data/load", "zfw arw", 0, 1000000);
        add("gedw", "data/load", "mac", -100, 100);
        add("gedw", "data", "ZFW total", 0, 1000000);
        add("gedw", "data", "cargo cater crew freight fuel paxWeight", 0, 400000);
        add("gedw", "data", "cg cgCar cgFrt cgPax", -1000, 1000);
        steps("gedw", "data", "pax", 0, 700);
        add("gedw", "data", "percentCargo", 0, 100);
        for (auto sec : {"water/amount", "toilet/amount"})
            add("gedw", sec, "1 2 3", 0, 2000);
        for (int row = 1; row <= 80; ++row) {
            auto r = std::to_string(row);
            for (int col = 1; col <= 12; ++col) {
                auto seat = "paxLoc/" + r + "/seats/" + std::to_string(col);
                steps("gedw", seat, "3");
                add("gedw", seat, "4", 0, 1000);
            }
            if (row <= 40)
                for (string col : {"1", "2", "3", "4"})
                    add("gedw", "carLoc/" + r + "/uld/" + col, "3 4", 0, 16);
        }
        add("gedw", "slides", "1 2 3 4 5 6 7 8 9 10", 0, 2);
        for (string door : {"fwd", "aft", "bulk", "cargo", "acc", "ee", "ckpt", "L1", "L2", "L3",
                            "L4", "L5", "R1", "R2", "R3", "R4", "R5"}) {
            auto sec = "door/" + door;
            steps("gedw", sec, "mode modet", -1, 4);
            add("gedw", sec, "status");
            add("gedw", sec, "press", 0, 2);
            if (door.size() == 2 && (door.front() == 'L' || door.front() == 'R'))
                add("interaction", "ckpt", "doorHandle" + door + " doorArmHandle" + door, -1, 2);
        }
        for (auto sec : {"door/cargo", "cargoStatus"})
            steps("gedw", sec, "arm latch unlock", -1, 2);
        for (string cover : {"probesLeft", "probesRight", "apuPanel", "apuDoors", "fwdEquipDoor",
                             "hatchEscapeSlideL", "hatchEscapeSlideR", "hatchGearsProc", "hatchTankL",
                             "hatchTankR", "hatchAPU", "hatchGPU", "cargoHandlingFwd", "cargoControlFwd",
                             "cargoHandlingAft", "cargoControlAft", "fuelPanel", "hydraulic", "waterFwd",
                             "waterAft", "pneumatic", "refuelR", "refuelL", "airHyd", "hydServ",
                             "condAirR", "condAirL", "lavatory", "groundGear"})
            steps("gedw", "hatch/" + cover, "status");
        return out;
    }

    struct Slot {
        size_t module, offset, length;
        int64_t value;
        Range range;
    };
    // These five FF tables change length with the passenger and cargo load.
    // Only validated row numbers and fixed-point values travel. Sections,
    // comments, unknown lines and line endings all come from the local save.
    struct TableSpec {
        const char *section, *cabin;
        unsigned capacity;
    };
    inline static constexpr TableSpec tables[] = {
        {"pax/wgtFirst", "first", 64}, {"pax/wgtBuss", "buss", 192}, {"pax/wgtEcon", "econ", 600},
        {"data/ld3Map", "", 128}, {"data/pltMap", "", 128}};
    struct Table {
        size_t module, newline;
        string eol;
        std::map<unsigned, Slot> rows;
    };
    using NumericTables = std::map<unsigned, std::map<unsigned, int64_t>>;
    static void checkRow(unsigned id, unsigned index, int64_t value, size_t count) {
        const auto &spec = tables[id];
        check(index && index <= spec.capacity && value >= 0 &&
                  (*spec.cabin ? index == count + 1 && value <= 1000 * scale : value <= 16 * scale),
              "Invalid FF passenger or cargo row");
    }
    static NumericTables readTables(Reader &r) {
        NumericTables result;
        if (r.pos == r.b.size())
            return result;
        auto n = r.u8();
        check(n > 0 && n <= std::size(tables), "Invalid FF load table count");
        while (n--) {
            auto id = r.u8(), count = r.u16();
            check(id < std::size(tables) && count <= tables[id].capacity &&
                      (result.empty() || id > result.rbegin()->first), "Invalid FF load table");
            auto &rows = result[id];
            while (count--) {
                auto index = r.u16();
                auto value = r.take<int64_t>();
                checkRow(id, index, value, rows.size());
                check(rows.empty() || index > rows.rbegin()->first, "Unsorted FF load rows");
                rows.emplace(index, value);
            }
        }
        return result;
    }
    // Only these native sections duplicate entries in failures.state.ini.
    static bool aliasSection(const string &module, const string &title) {
        if (module == "mcp")
            return title == "[mcp/fail]";
        if (module == "hydraulics") {
            for (string kind : {"[dem/", "[prim/"})
                for (auto suffix : {"/loPress]", "/totalFail]", "/primHeatExch]"})
                    if (title.size() == kind.size() + 1 + std::strlen(suffix) &&
                        title.rfind(kind, 0) == 0 && title[kind.size()] >= '1' && title[kind.size()] <= '4' &&
                        title.compare(kind.size() + 1, string::npos, suffix) == 0)
                        return true;
        }
        if (module != "electrical")
            return false;
        for (string generator : {"buL", "buR", "idgL", "idgR"})
            if (title == "[generator/" + generator + "/leak]")
                return true;
        return title.rfind("[cb/", 0) == 0 && title.size() > 11 &&
               title.compare(title.size() - 7, 7, "/fault]") == 0;
    }
    struct Failure {
        Slot state, time;
        string label, cls, disabled;
        size_t index;
    };
    struct Plan {
        size_t modules = 1;
        Bytes layout;
        std::vector<Failure> faults;
        std::vector<std::pair<size_t, Failure>> aliases;
        std::vector<Slot> fields;
        std::map<unsigned, Table> load;
        Bytes header() const {
            Writer w;
            w.u8(version);
            for (auto n : {faults.size(), aliases.size(), fields.size(), modules})
                w.u16(uint16_t(n));
            w.b += layout;
            return w.b;
        }
    };
    static Failure fault(const string &entry, size_t offset, size_t module, size_t index) {
        auto read = [&](const string &key) {
            auto text = FFTimers::field(entry, key);
            auto pos = offset + entry.find("\n" + key) + 1 + key.size();
            return Slot{module, pos, text.size(), decimal(text), {}};
        };
        auto s = read("state>num="), t = read("time>num=");
        check(s.value >= 0 && s.value <= 255 * scale && s.value % scale == 0, "Invalid FF failure state");
        auto cls = FFTimers::field(entry, "class>num=");
        auto disabled = FFTimers::field(entry, "disabled>bool=", true);
        auto category = decimal(cls);
        check(category >= scale && category <= 3 * scale && category % scale == 0 &&
                  (disabled.empty() || disabled == "0" || disabled == "1"), "Invalid FF failure type");
        return {s, t, FFTimers::field(entry, "info>str="), cls, disabled, index};
    }
    static Plan parse(const Files &files, Mode mode) {
        static const auto allowed = rules();
        const auto modules = names(mode);
        const bool faultsOnly = mode == Mode::Faults;
        auto first = files.find(modules[0]);
        check(first != files.end(), "Missing FF failures");
        const auto &raw = first->second;
        const auto master = FFCheck::parseSnapshot(raw);
        for (auto i = raw.find('\r'); i != string::npos; i = raw.find('\r', i + 1))
            check(i + 1 < raw.size() && raw[i + 1] == '\n', "Invalid FF failure line ending");
        Plan plan;
        Writer schema;
        if (faultsOnly)
            schema.str("faults-only-v1");
        std::map<string, size_t> count;
        // Bind the local circuit, group and annunciator identities as well
        // as labels. Never transmit or overwrite FF text or callback fields.
        std::map<size_t, std::map<string, string>> metadata;
        FFTimers::scan(raw, [&](const string &title, const string &entry, size_t off) {
            if (title.rfind("[failList/", 0) != 0)
                return;
            auto sub = title.find('/', 10);
            if (sub != string::npos) {
                if (!faultsOnly)
                    return;
                auto n = FFCheck::natural(title.substr(10, sub - 10), FFCheck::maximum);
                auto type = title.substr(sub);
                check(n && n <= master.names.size() &&
                          (type == "/callbacks]" || type == "/group]" || type == "/status]"),
                      "Unknown FF fault details");
                Writer meta;
                if (type == "/group]") {
                    meta.str(FFTimers::field(entry, "1>str="));
                    meta.str(FFTimers::field(entry, "2>str=", true));
                } else if (type == "/status]") {
                    meta.str(FFTimers::field(entry, "text>str="));
                    meta.str(FFTimers::field(entry, "type>num="));
                }
                check(metadata[n - 1].emplace(type, meta.b).second, "Duplicate FF fault details");
                return;
            }
            auto i = plan.faults.size();
            auto f = fault(entry, off, 0, i);
            check(i < master.names.size() && f.label == master.names[i], "Different FF failure list");
            if (faultsOnly) {
                check(f.disabled != "1" || !f.state.value, "Disabled FF failure has a nonzero code");
                metadata[i].emplace("cb", FFTimers::field(entry, "cb>str=", true));
            }
            ++count[f.label];
            plan.faults.push_back(std::move(f));
        });
        check(plan.faults.size() == master.names.size(), "Incomplete FF failure list");
        // FF numbers CB and station-card faults in varying order between saves.
        // Preserve the original index for duplicate labels instead of guessing.
        std::sort(plan.faults.begin(), plan.faults.end(), [](const Failure &a, const Failure &b) {
            return a.label == b.label ? a.index < b.index : a.label < b.label;
        });
        std::map<string, size_t> ids;
        for (size_t i = 0; i < plan.faults.size(); ++i) {
            const auto &f = plan.faults[i];
            ids.emplace(f.label, i);
            schema.str(f.label);
            schema.str(f.cls);
            schema.str(f.disabled);
            schema.u16(uint16_t(count.at(f.label) == 1 ? 0 : f.index + 1));
            if (faultsOnly) {
                auto &details = metadata.at(f.index);
                schema.u8(uint8_t(details.size()));
                for (const auto &item : details) {
                    schema.str(item.first);
                    schema.str(item.second);
                }
            }
        }
        for (size_t mod = 1; mod < modules.size(); ++mod) {
            auto file = files.find(modules[mod]);
            if (file == files.end()) {
                check(!faultsOnly, "Missing FF fault subsystem");
                continue;
            }
            const auto &data = file->second;
            check(!data.empty() && data.size() <= 2 * 1024 * 1024 && data.find('\0') == string::npos,
                  "Invalid FF system file");
            const auto name = modules[mod].substr(0, modules[mod].find('.'));
            if (faultsOnly)
                for (auto i = data.find('\r'); i != string::npos; i = data.find('\r', i + 1))
                    check(i + 1 < data.size() && data[i + 1] == '\n', "Invalid FF fault line ending");
            schema.str(name);
            ++plan.modules;
            std::map<string, Failure> aliases;
            std::map<string, Range> breakers;
            if (name == "mcp" || name == "hydraulics" || name == "electrical")
                FFTimers::scan(data, [&](const string &section, const string &entry, size_t off) {
                    if (entry.find("\ninfo>str=") == string::npos) {
                        check(!faultsOnly || !aliasSection(name, section), "Incomplete FF fault mirror");
                        return;
                    }
                    check(section.size() < 200 && aliasSection(name, section) &&
                              plan.aliases.size() + aliases.size() < maxAliases &&
                              aliases.emplace(section, fault(entry, off, mod, 0)).second, "Duplicate FF alias");
                });
            // A factory "default" can contain a full-looking master
            // list while omitting every mirror. Require a real situation.
            check(!faultsOnly || !aliases.empty(), "Save complete FF fault subsystems in CLCHECK");
            schema.u16(uint16_t(aliases.size()));
            for (auto &a : aliases) {
                auto &f = a.second;
                check(count.count(f.label) && count.at(f.label) == 1, "Missing or ambiguous FF alias");
                auto id = ids.at(f.label);
                auto &source = plan.faults[id];
                check(source.cls == f.cls && source.state.value == f.state.value &&
                          source.time.value == f.time.value, "FF subsystem failure mismatch");
                if (faultsOnly)
                    check(source.disabled == f.disabled, "Inconsistent FF failure options");
                schema.str(a.first);
                schema.u16(uint16_t(id));
                plan.aliases.emplace_back(id, f);
                if (name == "electrical" && a.first.rfind("[cb/", 0) == 0) {
                    auto cb = a.first.substr(4, a.first.size() - 11);
                    check(cb.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")
                                  == string::npos && f.label == "CB short circuit " + cb,
                          "Bad FF breaker");
                    breakers["cb/" + cb + "\nstate>num"] = {0, 3, false, true};
                    breakers["cb/" + cb + "\nload>num"] = {-100, 2000};
                }
            }
            if (faultsOnly)
                continue;
            const auto &permitted = allowed.at(name);
            std::map<string, Slot> sorted;
            string section, engineType;
            std::set<string> visited, still, excluded;
            std::map<string, string> serviceFlags;
            bool fuelIdle = false;
            std::map<string, int64_t> layout;
            unsigned tableId = std::size(tables);
            for (size_t start = 0, next; start < data.size(); start = next) {
                auto end = data.find('\n', start);
                next = end == string::npos ? data.size() : end + 1;
                auto line = data.substr(start, next - start - (end != string::npos));
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (line.empty() || line[0] == ';')
                    continue;
                check(line.size() <= 4096 && line.find('\r') == string::npos, "Invalid FF line");
                if (line[0] == '[') {
                    check(line.size() > 2 && line.size() < 200 && line.back() == ']' &&
                              visited.size() < 4096 && visited.insert(line).second, "Bad or duplicate FF section");
                    section = line.substr(1, line.size() - 2);
                    if (name == "gedw") {
                        for (tableId = 0; tableId < std::size(tables); ++tableId)
                            if (section == tables[tableId].section) {
                                check(end != string::npos, "Truncated FF load table");
                                auto eol = end > 0 && data[end - 1] == '\r' ? "\r\n" : "\n";
                                plan.load.emplace(tableId, Table{mod, end, eol, {}});
                                break;
                            }
                    }
                    continue;
                }
                if (name == "engines" && section.empty() && line.rfind("engineType>str=", 0) == 0) {
                    check(engineType.empty(), "Duplicate FF engine type");
                    engineType = line;
                }
                auto eq = line.find('=');
                if (eq == string::npos)
                    continue;
                auto key = section + "\n" + line.substr(0, eq);
                if (name == "gedw") {
                    if (tableId < std::size(tables) && line[0] >= '0' && line[0] <= '9') {
                        auto point = line.find(">num=");
                        check(point != string::npos && point + 4 == eq, "Invalid FF load row");
                        auto id = FFCheck::natural(line.substr(0, point), tables[tableId].capacity);
                        auto n = decimal(line.substr(eq + 1));
                        Slot s{mod, start, next - start, n, {}};
                        check(std::to_string(id) == line.substr(0, point) &&
                                  plan.load.at(tableId).rows.emplace(id, s).second, "Duplicate FF load row");
                        continue;
                    }
                    if (section.rfind("door/", 0) == 0 && line.rfind("motion>num=", 0) == 0)
                        check(still.insert(section).second && decimal(line.substr(eq + 1)) == 0,
                              "Wait for the FF doors to stop and save again");
                    static const std::set<string> dimensions{
                        "seats\nbuss>num", "seats\necon>num", "seats\nfirst>num", "seats\ncrew>num",
                        "seats\ntotal>num", "data/load/config\nb>num", "data/load/config\ne>num",
                        "data/load/config\nf>num", "data/load/config\nld3>num", "data/load/config\nplt>num"};
                    if (dimensions.count(key)) {
                        auto n = decimal(line.substr(eq + 1));
                        check(n >= 0 && n <= 1000 * scale && n % scale == 0 && layout.emplace(key, n).second,
                              "Invalid FF cabin layout");
                    }
                }
                if (name == "service") {
                    if (section.rfind("ground/", 0) == 0) {
                        if (line.rfind("motion>num=", 0) == 0) {
                            check(still.insert(section).second && decimal(line.substr(eq + 1)) == 0,
                                  "Wait for ground vehicles to stop and save again");
                        }
                        if (line.rfind("override>bool=", 0) == 0 || line.rfind("use3dparty>bool=", 0) == 0) {
                            auto value = line.substr(eq + 1);
                            check((value == "0" || value == "1") && serviceFlags.emplace(key, value).second,
                                  "Unknown FF ground control state");
                            if (value == "1")
                                excluded.insert(section);
                        }
                    } else if ((section.rfind("service/", 0) == 0 &&
                                (line.rfind("status>bool=", 0) == 0 || line.rfind("callMade>bool=", 0) == 0 ||
                                 line.rfind("questionAsked>bool=", 0) == 0 || line.rfind("on>bool=", 0) == 0)) ||
                               key == "monitoring\nflag>bool" || key == "monitoring/timer\non>bool") {
                        check(line.substr(eq + 1) == "0", "Finish active FF services before saving");
                        if (key == "service/fuel\nstatus>bool")
                            fuelIdle = true;
                    }
                }
                auto &table = breakers.count(key) ? breakers : permitted;
                auto rule = table.find(key);
                if (rule == table.end())
                    continue;
                auto r = rule->second;
                auto v = line.substr(eq + 1);
                check(!r.flag || v == "0" || v == "1", "Bad FF boolean");
                auto n = r.flag ? (v == "1" ? scale : 0) : decimal(v);
                r.validate(n);
                Slot s{mod, start + eq + 1, v.size(), n, r};
                check(sorted.emplace(key, s).second, "Duplicate FF system field");
            }
            if (name == "service") {
                for (auto it = sorted.begin(); it != sorted.end();) {
                    auto sec = it->first.substr(0, it->first.find('\n'));
                    if (sec == "service/fuel/current") {
                        check(fuelIdle, "Missing FF fuel service status");
                        ++it;
                        continue;
                    }
                    check(still.count(sec) && serviceFlags.count(sec + "\noverride>bool"),
                          "Missing FF ground service flags");
                    if (excluded.count(sec))
                        it = sorted.erase(it);
                    else
                        ++it;
                }
            }
            if (name == "gedw") {
                schema.u16(uint16_t(layout.size()));
                for (auto &spec : layout) {
                    schema.str(spec.first);
                    schema.put(spec.second);
                }
                schema.u8(uint8_t(plan.load.size()));
                for (auto &group : plan.load) {
                    schema.u8(uint8_t(group.first));
                    size_t count = 0;
                    for (auto &row : group.second.rows)
                        checkRow(group.first, row.first, row.second.value, count++);
                    const string cabin = tables[group.first].cabin;
                    if (!cabin.empty()) {
                        auto cap = layout.find("seats\n" + cabin + ">num");
                        auto pax = sorted.find("pax\n" + cabin + ">num");
                        check(cap != layout.end() && pax != sorted.end() && int64_t(count) * scale <= cap->second &&
                                  pax->second.value == int64_t(count) * scale, "FF seat and load counts differ");
                    }
                }
                for (auto &field : sorted)
                    if (field.first.rfind("door/", 0) == 0)
                        check(still.count(field.first.substr(0, field.first.find('\n'))), "Missing FF door motion");
                auto balance = [&](const string &total, std::initializer_list<string> components) {
                    auto t = sorted.find(total + ">num");
                    if (t == sorted.end())
                        return;
                    int64_t diff = t->second.value;
                    for (auto &part : components) {
                        auto entry = sorted.find(part + ">num");
                        check(entry != sorted.end(), "Incomplete FF weight breakdown");
                        diff -= entry->second.value;
                    }
                    check(diff >= -scale && diff <= scale, "Inconsistent FF weights");
                };
                balance("data\ntotal", {"data\nZFW", "data\nfuel"});
                balance("data/load\narw", {"data/load\nzfw", "data/load/fuel\ntotal"});
                for (string sec : {"fuel\n", "data/load/fuel\n"})
                    balance(sec + "total", {sec + "left", sec + "right", sec + "center", sec + "aux"});
            }
            schema.str(engineType);
            schema.u16(uint16_t(sorted.size()));
            for (auto &it : sorted) {
                schema.str(it.first);
                plan.fields.push_back(it.second);
            }
            check(plan.fields.size() <= maxValues, "Too many FF values");
        }
        plan.layout = fingerprint(schema.b);
        return plan;
    }

  public:
    static Bytes encode(const Files &files, Mode mode = Mode::Systems) {
        auto plan = parse(files, mode);
        Writer w;
        w.b = plan.header();
        for (auto &f : plan.faults) {
            w.u8(uint8_t(f.state.value / scale));
            w.put(f.time.value);
        }
        for (auto &s : plan.fields)
            w.put(s.value);
        if (!plan.load.empty()) {
            w.u8(uint8_t(plan.load.size()));
            for (auto &group : plan.load) {
                w.u8(uint8_t(group.first));
                w.u16(uint16_t(group.second.rows.size()));
                for (auto &row : group.second.rows) {
                    w.u16(uint16_t(row.first));
                    w.put(row.second.value);
                }
            }
        }
        return w.b;
    }
    static Stats inspect(const Bytes &payload) {
        Reader r{payload};
        check(r.u8() == version, "Unsupported FF save format");
        Stats s;
        s.failures = r.u16();
        s.aliases = r.u16();
        s.values = r.u16();
        s.modules = r.u16();
        check(s.failures && s.failures <= FFCheck::maximum && s.aliases <= maxAliases &&
                  s.values <= maxValues && s.modules && s.modules <= names().size(), "Invalid FF field counts");
        r.bytes(32);
        for (size_t i = 0; i < s.failures; ++i) {
            s.active += r.u8() != 0;
            auto t = r.take<int64_t>();
            check(t >= -limit && t <= limit, "Invalid FF failure timer");
        }
        for (size_t i = 0; i < s.values; ++i) {
            auto v = r.take<int64_t>();
            check(v >= -400000 * scale && v <= 2000000 * scale, "Invalid FF system value");
        }
        for (auto &table : readTables(r))
            s.values += table.second.size();
        r.end();
        return s;
    }
    static Stats apply(Files &files, const Bytes &payload, Mode mode = Mode::Systems) {
        auto stats = inspect(payload);
        auto plan = parse(files, mode);
        Reader r{payload};
        auto header = plan.header();
        check(r.bytes(header.size()) == header, "Different FF systems, options or failure layouts");
        auto modules = names(mode);
        std::map<size_t, std::map<size_t, std::pair<size_t, string>>> edits;
        auto set = [&](const Slot &s, int64_t v) {
            if (s.value == v)
                return;
            auto text = s.range.flag ? (v ? string("1") : string("0")) : format(v);
            check(edits[s.module].emplace(s.offset, std::make_pair(s.length, text)).second, "Overlapping FF edits");
        };
        for (auto &f : plan.faults) {
            auto state = int64_t(r.u8()) * scale;
            auto time = r.take<int64_t>();
            stats.changedTimers += time != f.time.value;
            set(f.state, state);
            set(f.time, time);
            f.state.value = state;
            f.time.value = time;
        }
        for (auto &a : plan.aliases) {
            auto &source = plan.faults.at(a.first);
            set(a.second.state, source.state.value);
            set(a.second.time, source.time.value);
        }
        for (auto &s : plan.fields) {
            auto v = r.take<int64_t>();
            s.range.validate(v);
            stats.changedValues += v != s.value;
            set(s, v);
        }
        auto incoming = readTables(r);
        check(incoming.size() == plan.load.size(), "Different FF load tables");
        for (auto &group : plan.load) {
            check(incoming.count(group.first), "Different FF load table");
            auto &local = group.second;
            auto &rows = incoming.at(group.first);
            auto &changes = edits[local.module];
            for (auto &old : local.rows) {
                auto item = rows.find(old.first);
                if (item != rows.end() && item->second == old.second.value)
                    continue;
                auto line = item == rows.end() ? string() :
                            std::to_string(old.first) + ">num=" + format(item->second) + local.eol;
                check(changes.emplace(old.second.offset, std::make_pair(old.second.length, line)).second,
                      "Overlapping FF load rows");
                ++stats.changedValues;
            }
            string extra;
            for (auto &item : rows)
                if (!local.rows.count(item.first)) {
                    extra += std::to_string(item.first) + ">num=" + format(item.second) + local.eol;
                    ++stats.changedValues;
                }
            // Insert after the existing section header, never create a section,
            // rewrite a local comment, or use any peer-supplied text.
            if (!extra.empty())
                check(changes.emplace(local.newline, std::make_pair(size_t(1), "\n" + extra)).second,
                      "Overlapping FF load table");
        }
        r.end();
        Files staged;
        for (size_t i = 0; i < modules.size(); ++i) {
            auto local = files.find(modules[i]);
            if (local == files.end())
                continue;
            auto &dst = staged[modules[i]];
            auto &src = local->second;
            size_t pos = 0;
            for (auto &edit : edits[i]) {
                check(edit.first >= pos && edit.first + edit.second.first <= src.size(), "Invalid FF offset");
                dst.append(src, pos, edit.first - pos);
                dst += edit.second.second;
                pos = edit.first + edit.second.first;
            }
            dst.append(src, pos, string::npos);
        }
        check(encode(staged, mode) == payload, "FF field verification failed");
        for (auto &it : staged)
            files.at(it.first).swap(it.second);
        return stats;
    }
};
} // namespace crew
