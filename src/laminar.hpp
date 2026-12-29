#pragma once
#include "model.hpp"
#include <initializer_list>

namespace crew {
// Only cockpit commands, in a deterministic order shared by both seats.
// Never forward a peer-supplied path. Radio tuning and flight controls that
// already have a state channel must not be replayed a second time here.
inline std::vector<Action> laminarActions(const Identity &id) {
    const bool xp12 = id.xp == 12, boeing = id.model == "B738", airbus = id.model == "A333";
    const bool cessna = id.model == "C172", baron = id.model == "BE58", glass = id.glass();
    if ((!xp12 && id.xp != 11) || (!boeing && !airbus && !cessna && !baron && !(xp12 && id.stockGlassSingle())) || (airbus && !xp12))
        return {};

    std::vector<Action> out;
    struct Key {
        const char *label, *name;
    };
    using Keys = std::initializer_list<Key>;
    auto add = [&](const string &label, const string &path) { out.push_back({label, path, ""}); };
    auto keys = [&](const string &title, const string &base, Keys items, const string &suffix = "") {
        for (auto k : items)
            add(title + k.label, base + k.name + suffix);
    };
    auto steps = [&](const string &title, const string &base, Keys items, const string &minus = "_down",
                     const string &plus = "_up") {
        for (auto k : items) {
            add(title + k.label + " -", base + k.name + minus);
            add(title + k.label + " +", base + k.name + plus);
        }
    };
    auto switches = [&](const string &base, Keys items) {
        for (auto k : items) {
            add(string(k.label) + " ON", base + k.name + "_on");
            add(string(k.label) + " OFF", base + k.name + "_off");
        }
    };
    const string ap = "sim/autopilot/", inst = "sim/instruments/", nav = "sim/radios/";
    const string elec = "sim/electrical/", ice = "sim/ice/", sys = "sim/systems/";

    // Match only the selectors present in each stock XP12 cockpit. Radio
    // tuning uses the existing state channel. Each seat keeps its own popups.
    if (id.stockGlassSingle()) {
        const bool rv = id.model == "RV10";
        for (const string unit : {"1", "3"}) {
            const string title = unit == "1" ? "PFD " : "MFD ";
            const string base = "sim/GPS/g1000n" + unit + "_";
            steps(title, base, {{"FMS INNER", "fms_inner"}, {"FMS OUTER", "fms_outer"}});
            for (int n = 1; n <= 12; ++n)
                add(title + "KEY " + std::to_string(n), base + "softkey" + std::to_string(n));
            if (!rv && unit == "3") continue;
            steps(title, base, {{"BARO", "baro"}, {"RANGE", "range"}});
            keys(title, base, {{"CLR", "clr"}, {"DIRECT", "direct"}, {"CURSOR", "cursor"},
                               {"ENT", "ent"}, {"FPL", "fpl"}, {"MENU", "menu"}, {"PROC", "proc"},
                               {"PAN L", "pan_left"}, {"PAN R", "pan_right"},
                               {"PAN UP", "pan_up"}, {"PAN DN", "pan_down"}});
            if (rv) {
                steps(title, base, {{"HDG", "hdg"}, {"ALT INNER", "alt_inner"},
                                    {"ALT OUTER", "alt_outer"}, {"CRS", "crs"}});
                keys(title, base, {{"HDG SYNC", "hdg_sync"}, {"CRS SYNC", "crs_sync"}});
                if (unit == "1") add(title + "PAN", base + "pan_push");
            }
        }
        add("DISPLAY BACKUP", "sim/GPS/G1000_display_reversion");
        return out;
    }
    if (boeing || airbus) {
        steps(boeing ? "MCP " : "FCU ", ap,
              {{"HDG", "heading"}, {"ALT", "altitude"}, {"SPD", "airspeed"}, {"V/S", "vertical_speed"}});
        if (xp12)
            keys("FD ", ap, {{"CAPT", "fdir_command_bars_toggle"}, {"FO", "fdir2_command_bars_toggle"}});
    }
    if (boeing) {
        const string b = "laminar/B738/", mcp = b + "autopilot/";
        keys("MCP ", mcp,
             {{"CMD A", "cmd_a"}, {"CMD B", "cmd_b"}, {"CWS A", "cws_a"}, {"CWS B", "cws_b"},
              {"LNAV", "lnav"}, {"VNAV", "vnav"}, {"LVL CHG", "lvl_chg"}, {"HDG SEL", "hdg_sel"},
              {"VOR LOC", "vorloc"}, {"APP", "app"}, {"ALT HOLD", "alt_hld"}, {"V/S", "vs"},
              {"N1", "n1"}, {"SPEED", "speed"}, {"IAS MACH", "change_over"},
              {"L TOGA", "capt_toga"}, {"R TOGA", "fo_toga"},
              {"L AT DISC", "capt_autothro_disco"}, {"R AT DISC", "fo_autothro_disco"}}, "_press");
        add("MCP AP DISC", mcp + "disconnect_toggle");
        steps("MCP ", mcp, {{"BANK", "bank_angle"}}, "_dn");
        if (xp12) {
            keys("MCP ", mcp,
                 {{"ALT INTV", "altitude_intervene"}, {"SPD INTV", "speed_intervene"}}, "_press");
            keys("MCP ", ap, {{"AT ARM", "autothrottle_arm"}, {"AT OFF", "autothrottle_hard_off"}});
        } else {
            keys("", mcp, {{"FD CAPT", "flight_director_toggle"}, {"FD FO", "flight_director_fo_toggle"},
                           {"MCP AT ARM", "autothrottle_arm_toggle"}});
        }

        steps("", nav, {{"CRS L", "obs_HSI"}, {"CRS R", "copilot_obs_HSI"}});
        steps("", inst, {{"ND L MODE", "EFIS_mode"}}, "_dn");
        if (xp12) {
            steps("", inst, {{"ND R MODE", "EFIS_copilot_mode"}}, "_dn");
            steps("", inst, {{"MIN L", "minimum"}, {"MIN R", "minimum_copilot"}});
            keys("MFD ", b + "MFD_control/push_button/", {{"ENG", "ENG"}, {"SYS", "SYS"}}, "_press");
            keys("STBY ", b + "standby_instr/",
                 {{"BRT +", "brightness_pos"}, {"BRT -", "brightness_neg"}, {"UNITS", "hp_in_tog"}},
                 "_press");
        } else {
            steps("", inst, {{"DH L", "dh_ref"}, {"DH R", "dh_ref_copilot"}});
            keys("MAP ", inst, {{"IN", "map_zoom_in"}, {"OUT", "map_zoom_out"}});
        }
        for (const string side : {"capt", "fo"}) {
            const string title = side == "capt" ? "EFIS L " : "EFIS R ";
            const string base = b + "EFIS_control/" + side + "/";
            keys(title, base + "push_button/",
                 {{"WXR", "wxr"}, {"STA", "sta"}, {"WPT", "wpt"}, {"ARPT", "arpt"}, {"DATA", "data"},
                  {"POS", "pos"}, {"TERR", "terr"}, {"TFC", "tfc"}, {"CTR", "ctr"}, {"STD", "std"},
                  {"FPV", "fpv"}, {"MTRS", "mtrs"}, {"RST", "rst"}}, "_press");
            steps(title, base, {{"UNITS", "baro_in_hpa"}, {"VOR1", "vor1_off"}, {"VOR2", "vor2_off"}}, "_dn");
            if (xp12) {
                keys(title, base, {{"MIN BARO", "minimums_baro_sel"}, {"MIN RA", "minimums_radio_sel"}});
                steps(title, b + "wxr_radar/" + side, {{"WX MODE", "_mode"}}, "_left", "_right");
            }
        }
        const string sw = b + "switch/", toggle = b + "toggle_switch/", push = b + "push_button/";
        steps("", toggle, {{"SEAT BELT", "seatbelt_sign"}, {"DOME", "cockpit_dome"},
                           {"GND POWER", "gpu_pos"}, {"TEST LIGHTS", "bright_test"}}, "_dn");
        steps("", sw, {{"L PACK", "Lpack"}, {"R PACK", "Rpack"}, {"ISO VALVE", "iso_valve"},
                       {"GEN 1", "gen1"}, {"GEN 2", "gen2"}, {"APU L", "apuL"}, {"APU R", "apuR"}}, "_dn");
        steps("", b + "knob/", {{"AC METER", "ac_power"}, {"DC METER", "dc_power"}}, "_dn");
        steps("", b + "spring_toggle_switch/", {{"APU", "APU_start_pos"}}, "_dn");
        switches(sw, {{"RECIRC L", "Lrecirc"}, {"RECIRC R", "Rrecirc"}, {"CAB UTIL", "cab_util"},
                      {"IFE", "ife_pass_seat"}});
        switches(toggle, {{"L PROBE", "capt_probes_pos"}, {"R PROBE", "fo_probes_pos"}});
        switches("sim/bleed_air/", {{"BLEED 1", "engine_1"}, {"BLEED 2", "engine_2"}, {"APU BLEED", "apu"}});
        switches(elec, {{"BAT 1", "battery_1"}, {"BAT 2", "battery_2"}, {"BUS TIE", "cross_tie"}});
        switches(ice, {{"ENG 1 ICE", "inlet_heat0"}, {"ENG 2 ICE", "inlet_heat1"},
                       {"WING HEAT", "wing_heat"}, {"WINDOW 1", "window_heat"}});
        switches(sys, {{"YAW DAMPER", "yaw_damper"}});
        keys("", push, {{"CAUTION L", "master_caution1"}, {"CAUTION R", "master_caution2"},
                        {"CLOCK L DISP", "chrono_disp_mode_capt"}, {"CLOCK R DISP", "chrono_disp_mode_fo"}});
        if (xp12) {
            switches(ice, {{"WINDOW 2", "window2_heat"}, {"WINDOW 3", "window3_heat"},
                           {"WINDOW 4", "window4_heat"}});
            keys("", inst, {{"CHR L", "chrono1_cycle"}, {"CHR R", "chrono2_cycle"},
                            {"ET L", "elapsed1_start_stop"}, {"ET R", "elapsed2_start_stop"},
                            {"ET L RST", "elapsed1_reset"}, {"ET R RST", "elapsed2_reset"}});
        } else {
            keys("", push, {{"CHR L", "chrono_cycle_capt"}, {"CHR R", "chrono_cycle_fo"},
                            {"ET L", "chrono_capt_et_mode"}, {"ET R", "chrono_fo_et_mode"},
                            {"ET L RST", "et_reset_capt"}, {"ET R RST", "et_reset_fo"}});
        }
    }
    if (airbus) {
        const string a = "laminar/A333/", fcu = a + "autopilot/", btn = a + "buttons/", sw = a + "switches/";
        keys("FCU ", ap, {{"AP1", "servos_toggle"}, {"AP2", "servos2_toggle"}, {"LOC", "NAV"},
                           {"APPR", "approach"}, {"ALT HOLD", "altitude_hold"},
                           {"SPD MACH", "knots_mach_toggle"}, {"TRK FPA", "trkfpa"}});
        keys("FCU ", fcu, {{"A/THR", "a_thr_toggle"}, {"METRIC", "metric_alt_push"},
                            {"L AT DISC", "a_thr_off_eng1"}, {"R AT DISC", "a_thr_off_eng2"}});
        steps("FCU ", fcu, {{"ALT STEP", "alt_step"}}, "_left", "_right");
        steps("FCU ", fcu, {{"FPA", "fpa"}}, "_decrease", "_increase");
        for (auto k : Keys{{"SPD", "speed"}, {"HDG", "heading"}, {"ALT", "altitude"}, {"V/S", "vertical"}}) {
            add(string("FCU ") + k.label + " PUSH", fcu + k.name + "_knob_push");
            add(string("FCU ") + k.label + " PULL", fcu + k.name + "_knob_pull");
        }
        for (const string side : {"capt", "fo"}) {
            const bool left = side == "capt";
            const string title = left ? "EFIS L " : "EFIS R ";
            steps(title, a + "knobs/" + side, {{"MODE", "_EFIS_knob"}}, "_left", "_right");
            steps(title, inst,
                  left ? Keys{{"BRG1", "EFIS_1_pilot_sel"}, {"BRG2", "EFIS_2_pilot_sel"}}
                       : Keys{{"BRG1", "EFIS_1_copilot_sel"}, {"BRG2", "EFIS_2_copilot_sel"}}, "_dn");
            keys(title, inst + (left ? "EFIS_" : "EFIS_copilot_"),
                 {{"ARPT", "apt"}, {"WPT", "fix"}, {"NDB", "ndb"}, {"VOR", "vor"}, {"TERR", "terr"}});
            keys(title, btn + side, {{"CSTR", "_EFIS_CSTR"}, {"LS", "_ils_bars_push"}});
            keys(title, a + "knob/baro/" + side, {{"HPA", "_hPa"}, {"INHG", "_inHg"}});
            add(title + "STD PULL", a + "pull/baro/" + side + "_std");
            add(title + "STD PUSH", a + "push/baro/" + side + "_std");
            add(title + "PFD ND", btn + "pfd_nd_" + side + "_swap");
        }
        add("EFIS TRUE N", btn + "EFIS_tru_north");
        keys("STBY ", btn + "standby_", {{"STD", "standard"}, {"BUGS", "bugs"}, {"LS", "ls"},
                                         {"RST", "rst"}}, "_toggle");
        steps("", btn, {{"MCDU1 BRT", "fms1_brightness"}, {"MCDU2 BRT", "fms2_brightness"},
                        {"MCDU3 BRT", "fms3_brightness"}, {"STBY BRT", "standby_brightness"}}, "_dn");
        steps("WX ", sw, {{"RADAR", "weather_radar"}, {"MODE", "weather_radar_mode"}}, "_left", "_right");
        switches(inst, {{"WX GCS", "EFIS_wxr_gcs"}, {"WX PWS", "EFIS_wxr_pws"}});
        keys("WX SCAN ", inst, {{"AUTO", "EFIS_wxr_multiscan_auto"}, {"OFF", "EFIS_wxr_multiscan_off"}});
        keys("ECAM ", a + "button/ecam/",
             {{"ENG", "eng"}, {"BLEED", "bleed"}, {"PRESS", "press"}, {"AC", "el_ac"}, {"DC", "el_dc"},
              {"HYD", "hyd"}, {"C/B", "cbs"}, {"FUEL", "fuel"}, {"APU", "apu"}, {"COND", "cond"},
              {"DOOR", "door"}, {"WHEEL", "wheel"}, {"F/CTL", "f_ctl"}, {"ALL", "all"},
              {"STATUS", "sts"}, {"RCL", "rcl"}}, "_mode");
        keys("ECAM ", a + "button/ecam/", {{"CLR L", "clr_capt"}, {"CLR R", "clr_fo"},
                                          {"TO CONFIG", "to_config_test"}});
        keys("", "sim/annunciator/",
             {{"CAUTION L", "clear_master_caution"}, {"WARN L", "clear_master_warning"}});
        keys("", btn, {{"CAUTION R", "fo_mast_caut_push"}, {"WARN R", "fo_mast_warn_push"},
                       {"APU MASTER", "APU_master"}, {"APU START", "APU_start"},
                       {"CAB FAN", "cabin_fan_tog"}});
        keys("", btn, {{"EXT PWR A", "external_powerA"}, {"EXT PWR B", "external_powerB"},
                       {"APU BAT", "APU_batt"}, {"APU GEN", "APU_gen"}, {"GALLEY", "galley"},
                       {"COMMERCIAL", "commercial"}, {"PROBE HEAT", "probe_window_heat"}}, "_toggle");
        keys("", elec, {{"BAT 1", "battery_1"}, {"BAT 2", "battery_2"}, {"BUS TIE", "cross_tie"},
                        {"GEN 1", "generator_1"}, {"GEN 2", "generator_2"}}, "_toggle");
        keys("", "sim/bleed_air/", {{"APU BLEED", "apu"}, {"BLEED 1", "engine_1"}, {"BLEED 2", "engine_2"},
                                    {"L PACK", "pack_left"}, {"R PACK", "pack_right"}}, "_toggle");
        keys("", ice, {{"ENG 1 ICE", "inlet_heat0"}, {"ENG 2 ICE", "inlet_heat1"},
                       {"WING HEAT", "wing_heat"}}, "_tog");
        keys("", sw, {{"HOT AIR 1", "hot_air1"}, {"HOT AIR 2", "hot_air2"}}, "_toggle");
        steps("", a + "knobs/", {{"PACK FLOW", "press_press_flow"}, {"ISOL VALVE", "press_isol_valve"}},
              "_left", "_right");
        steps("", sw, {{"SEAT BELT", "seatbelt_signs"}, {"NO SMOKING", "smoking_signs"},
                       {"BAT DISPLAY", "battery_display"}}, "_dn");
        steps("", a + "toggle_switch/", {{"DOME 1", "dome_1_pos"}, {"DOME 2", "dome_2_pos"},
                                         {"DOME BRT", "dome_bright"}, {"ANN LT", "ann_lt"}}, "_dn");
        keys("", inst, {{"CHR", "chrono1_start_stop"}, {"CHR RST", "chrono1_reset"},
                        {"ET L", "elapsed2_cycle"}, {"ET R", "elapsed3_cycle"}, {"DATE", "timer_show_date"}});
        steps("", a + "clock/", {{"ET", "ET_run_stop_reset"}}, "_dn");
    }
    // Match only the selectors present in each stock XP12 cockpit. Radio
    // tuning uses the existing state channel. Each seat keeps its own popups.
    if (id.stockGlassSingle()) {
        const bool rv = id.model == "RV10";
        for (const string unit : {"1", "3"}) {
            const string title = unit == "1" ? "PFD " : "MFD ";
            const string base = "sim/GPS/g1000n" + unit + "_";
            steps(title, base, {{"FMS INNER", "fms_inner"}, {"FMS OUTER", "fms_outer"}});
            for (int n = 1; n <= 12; ++n)
                add(title + "KEY " + std::to_string(n), base + "softkey" + std::to_string(n));
            if (!rv && unit == "3") continue;
            steps(title, base, {{"BARO", "baro"}, {"RANGE", "range"}});
            keys(title, base, {{"CLR", "clr"}, {"DIRECT", "direct"}, {"CURSOR", "cursor"},
                               {"ENT", "ent"}, {"FPL", "fpl"}, {"MENU", "menu"}, {"PROC", "proc"},
                               {"PAN L", "pan_left"}, {"PAN R", "pan_right"},
                               {"PAN UP", "pan_up"}, {"PAN DN", "pan_down"}});
            if (rv) {
                steps(title, base, {{"HDG", "hdg"}, {"ALT INNER", "alt_inner"},
                                    {"ALT OUTER", "alt_outer"}, {"CRS", "crs"}});
                keys(title, base, {{"HDG SYNC", "hdg_sync"}, {"CRS SYNC", "crs_sync"}});
                if (unit == "1") add(title + "PAN", base + "pan_push");
            }
        }
        add("DISPLAY BACKUP", "sim/GPS/G1000_display_reversion");
        return out;
    }
    if (boeing || airbus) {
        steps("", sys, {{"WIPER L", "wipers"}}, "_dn");
        if (xp12)
            steps("", sys, {{"WIPER R", "wipers2"}}, "_dn");

        // The third unit on the A330 uses CDU3. Popup windows stay local.
        for (int unit = 1; unit <= (airbus ? 3 : 2); ++unit) {
            const string title = string(airbus ? "MCDU" : "FMS") + std::to_string(unit) + " ";
            const string base = unit == 1 ? "sim/FMS/" : unit == 2 ? "sim/FMS2/" : "sim/CDU3/";
            keys(title, base, {{"DIR", "dir_intc"}, {"FPLN", "fpln"}, {"INIT", "index"},
                               {"NAV RAD", "navrad"}, {"PREV", "prev"}, {"NEXT", "next"}, {"PROG", "prog"},
                               {"CLR", "key_clear"}, {"+/-", "key_minus"}, {".", "key_period"},
                               {"/", "key_slash"}, {"SPACE", "key_space"}});
            if (airbus)
                keys(title, base, {{"AIRPORT", "airport"}, {"DATA", "data"}, {"FUEL PRED", "fuel_pred"},
                                   {"MENU", "menu"}, {"PERF", "perf"}, {"SEC FPLN", "sec_fpln"},
                                   {"UP", "up"}, {"DOWN", "down"}, {"OVERFLY", "key_overfly"}});
            else
                keys(title, base, {{"DEP ARR", "dep_arr"}, {"CLB", "clb"}, {"CRZ", "crz"}, {"DES", "des"},
                                   {"EXEC", "exec"}, {"FIX", "fix"}, {"HOLD", "hold"}, {"LEGS", "legs"},
                                   {"DEL", "key_delete"}});
            for (char key : string("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"))
                add(title + key, base + "key_" + key);
            for (char line = '1'; line <= '6'; ++line) {
                add(title + "LSK " + line + "L", base + "ls_" + line + "l");
                add(title + "LSK " + line + "R", base + "ls_" + line + "r");
            }
        }
    }
    if (glass) {
        // The stock C172 uses unit 1 for the PFD and unit 3 for the MFD with AP panel.
        const string mfd = "sim/GPS/g1000n3_";
        keys("AP ", mfd, {{"MASTER", "ap"}, {"FD", "fd"}, {"HDG", "hdg"}, {"NAV", "nav"},
                          {"APR", "apr"}, {"BC", "bc"}, {"ALT", "alt"}, {"FLC", "flc"},
                          {"VNV", "vnv"}, {"VS", "vs"}});
        steps("AP ", mfd, {{"NOSE", "nose"}});
        for (const string unit : {"1", "3"}) {
            const string title = unit == "1" ? "PFD " : "MFD ";
            const string base = "sim/GPS/g1000n" + unit + "_";
            steps(title, base, {{"HDG", "hdg"}, {"ALT INNER", "alt_inner"}, {"ALT OUTER", "alt_outer"},
                                {"CRS", "crs"}, {"BARO", "baro"}, {"FMS INNER", "fms_inner"},
                                {"FMS OUTER", "fms_outer"}, {"RANGE", "range"}});
            keys(title, base, {{"CRS SYNC", "crs_sync"}, {"HDG SYNC", "hdg_sync"}, {"CLR", "clr"},
                               {"DIRECT", "direct"}, {"CURSOR", "cursor"}, {"ENT", "ent"}, {"FPL", "fpl"},
                               {"MENU", "menu"}, {"PROC", "proc"}, {"PAN", "pan_push"}, {"PAN L", "pan_left"},
                               {"PAN R", "pan_right"}, {"PAN UP", "pan_up"}, {"PAN DN", "pan_down"}});
            if (xp12)
                keys(title, base, {{"PAN UL", "pan_up_left"}, {"PAN UR", "pan_up_right"},
                                   {"PAN DL", "pan_down_left"}, {"PAN DR", "pan_down_right"}});
            for (int n = 1; n <= 12; ++n)
                add(title + "KEY " + std::to_string(n), base + "softkey" + std::to_string(n));
        }
        add("DISPLAY BACKUP", "sim/GPS/G1000_display_reversion");
    }
    if ((cessna && !glass) || baron) {
        keys("AP ", ap, {{"HDG", "heading"}, {"NAV", "NAV"}, {"ALT", "altitude_hold"},
                          {"APP", "approach"}, {"BC", "back_course"}});
        steps("AP ", ap, {{"HDG", "heading"}});
        if (cessna) {
            keys("AP ", ap, {{"HDG NAV", "hdg_nav"}, {"ALT VS", "alt_vs"}, {"VS", "vertical_speed"},
                              {"GPS", "hsi_select_gps"}, {"NAV1", "hsi_select_nav_1"}});
            steps("AP ", ap, {{"V/S", "vertical_speed"}});
            steps("", inst, {{"DG", "DG_sync"}});
            steps("", nav, {{"OBS1", "obs1"}, {"OBS2", xp12 ? "copilot_obs2" : "obs2"}});
            keys("TIMER ", inst, {{"START", "timer_start_stop"}, {"RST", "timer_reset"}});
        } else {
            keys("AP ", ap, {{"MASTER", "servos_toggle"}, {"FD", "fdir_toggle"},
                              {"NOSE UP", "nose_up_pitch_mode"}, {"NOSE DN", "nose_down_pitch_mode"}});
            steps("", ap, {{"HSI SRC", "hsi_select"}});
            steps("", nav, {{"OBS HSI", "obs_HSI"}, {"OBS2", "obs2"}});
            steps("", inst, {{"GYRO", "free_gyro"}});
            keys("", inst,
                 {{"FREE GYRO", "free_gyro"}, {"SLAVE GYRO", "slave_gyro"}, {"TIMER", "timer_cycle"}});
            if (xp12)
                add("AP TOGA", ap + "take_off_go_around");
        }
        add("TIMER MODE", inst + "timer_mode");
        for (int n = 1; n <= (cessna ? 2 : 1); ++n) {
            const string title = "GPS" + std::to_string(n) + " ";
            const string base = "sim/GPS/g430n" + std::to_string(n) + "_";
            keys(title, base, {{"CDI", "cdi"}, {"CLR", "clr"}, {"CURSOR", "cursor"}, {"DIRECT", "direct"},
                               {"ENT", "ent"}, {"FPL", "fpl"}, {"MENU", "menu"}, {"MSG", "msg"},
                               {"OBS", "obs"}, {"PROC", "proc"}, {"IN", "zoom_in"}, {"OUT", "zoom_out"}});
            if (n == 1)
                add(title + "VNAV", base + "vnav");
            steps(title, base, {{"CHAPTER", "chapter"}, {"PAGE", "page"}}, "_dn");
        }
        if (cessna || xp12) {
            add("ADF SWAP", nav + "adf1_standy_flip");
            steps("ADF ", nav, {{"CARD", "adf1_card"}, {"COARSE", "stby_adf1_hundreds_thous"},
                                {"FINE", "stby_adf1_ones_tens"}});
        } else {
            steps("ADF ", nav + "actv_adf1_", {{"100", "hundreds"}, {"10", "tens"}, {"1", "ones"}});
        }
    }
    if (cessna) {
        switches(elec, {{"BAT 1", "battery_1"}, {"ALT", "generator_1"}});
        if (glass)
            switches(elec, {{"BAT 2", "battery_2"}});
        else
            switches(elec, {{"BUS TIE", "cross_tie"}});
        switches(sys, {{"AVIONICS", "avionics"}});
        switches(ice, {{"PITOT", "pitot_heat0"}});
        switches("sim/fuel/", {{"FUEL PUMP", "fuel_pumps"}});
        steps("", inst, {{"ATT REF", "ah_ref"}});
        add("BARO STD", inst + "barometer_2992");
        add("ANN TEST", "sim/annunciator/test_all_annunciators");
    }
    if (baron) {
        keys("", elec, {{"BAT", "batteries_toggle"}, {"GEN 1", "generator_1_toggle"},
                        {"GEN 2", "generator_2_toggle"}});
        keys("", sys, {{"AVIONICS", "avionics_toggle"}, {"YAW DAMPER", "yaw_damper_toggle"}});
        keys("", ice, {{"AOA HEAT", "AOA_heat0"}, {"PITOT L", "pitot_heat0"}, {"PITOT R", "pitot_heat1"},
                       {"WINDOW HEAT", "window_heat"}}, "_tog");
        keys("", "sim/fuel/", {{"FUEL PUMP 1", "fuel_pump_1_tog"}, {"FUEL PUMP 2", "fuel_pump_2_tog"}});
        keys("", "laminar/b58/lighting/",
             {{"FLOOD LT", "flood_light_switch"}, {"PANEL LT", "panel_light_switch"}});
        if (xp12) {
            steps("", "laminar/b58/", {{"DME", "dme_mode"}}, "_dwn");
            steps("", "laminar/b58/", {{"SURFACE ICE", "surface_ice_switch"}}, "_dn");
            steps("", inst, {{"ATT REF R", "ah_ref_copilot"}});
            keys("", inst, {{"BARO L STD", "barometer_std"}, {"BARO R STD", "barometer_copilot_std"}});
        } else {
            add("WING HEAT", ice + "wing_heat_tog");
        }
    }
    if (cessna || (baron && xp12))
        add("AP DISC", ap + "servos_off_any");
    if (!glass)
        steps("", inst, {{"BARO L", "barometer"}});
    if (!cessna || glass)
        steps("", inst, {{"BARO R", "barometer_copilot"}});
    if ((boeing || airbus) && xp12)
        steps("", inst, {{"BARO STBY", "barometer_stby"}});
    return out;
}
} // namespace crew
