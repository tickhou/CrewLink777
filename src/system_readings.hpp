#pragma once
#include "link.hpp"
#include <cstdio>

namespace crew {
// Stock X-Plane indications. A FlightFactor plugin can calculate its instruments
// independently, so none of these is authority for the FF internal system.
namespace reading {
enum class Format { Number, Switch, Status, Capture };
enum Gate { Any, Bus1, Bus2, Battery, Gen1, Gen2, Tank1, Tank2, Tank3, Oil, Egt, GateCount };
struct Scale {
    const char *unit;
    double low, high, step, tolerance; // in displayed units
    double factor = 1;
    Format format = Format::Number;
    int steps(double value) const { return int(std::lround(value / step)); }
    bool valid(unsigned code) const {
        return !code || (code <= unsigned(steps(high - low) + 1) && !(format == Format::Capture && code == 2));
    }
};
struct Spec {
    const char *label, *path;
    Scale scale;
    Gate gate = Any;
};
inline constexpr Scale volts{"V", 0, 500, .1, 3}, amps{"A", -3000, 3000, .1, 30},
    rpm{"%", 0, 160, .1, 5}, egt{"C", -100, 1800, 1, 60}, temp{"C", -100, 300, 1, 12},
    fuelTemp{"C", -100, 150, 1, 6}, kg{"kg", 0, 200000, 5, 250}, flow{"kg/h", 0, 72000, 5, 600, 3600},
    psi{"psi", 0, 1500, .1, 12}, pump{"psi", 0, 1000, .1, 5}, ratio{"%", 0, 100, 1, 10, 100},
    pressure{"raw", 0, 20000, 1, 150}, altitude{"ft", -5000, 65000, 5, 250},
    vvi{"fpm", -50000, 50000, 10, 500}, delta{"psi", -20, 30, .1, .5},
    epr{"", 0, 10, .01, .1}, thrust{"kN", -500, 1000, .1, 30, .001}, angle{"deg", -90, 90, .1, 2},
    on{"", 0, 1, 1, 0, 1, Format::Switch}, mode{"", 0, 2, 1, 0, 1, Format::Status},
    capture{"", 0, 2, 1, 0, 1, Format::Capture};

// Units, array indices and status enums follow Resources/plugins/DataRefs.txt.
// Configuration gates keep unused XP bus/generator/tank slots out of comparisons.
inline constexpr Spec specs[] = {
    {"BUS 1 VOLTS", "sim/cockpit2/electrical/bus_volts[0]", volts, Bus1},
    {"BUS 1 LOAD", "sim/cockpit2/electrical/bus_load_amps[0]", amps, Bus1},
    {"BUS 2 VOLTS", "sim/cockpit2/electrical/bus_volts[1]", volts, Bus2},
    {"BUS 2 LOAD", "sim/cockpit2/electrical/bus_load_amps[1]", amps, Bus2},
    {"BAT VOLTS", "sim/cockpit2/electrical/battery_voltage_actual_volts[0]", volts, Battery},
    {"BAT AMPS", "sim/cockpit2/electrical/battery_amps[0]", amps, Battery},
    {"GEN 1 VOLTS", "sim/cockpit2/electrical/generator_volts[0]", volts, Gen1},
    {"GEN 1 LOAD", "sim/cockpit2/electrical/generator_amps[0]", amps, Gen1},
    {"GEN 2 VOLTS", "sim/cockpit2/electrical/generator_volts[1]", volts, Gen2},
    {"GEN 2 LOAD", "sim/cockpit2/electrical/generator_amps[1]", amps, Gen2},
    {"GPU VOLTS", "sim/cockpit2/electrical/GPU_generator_volts", volts},
    {"GPU LOAD", "sim/cockpit2/electrical/GPU_generator_amps", amps},

    {"APU RUN", "sim/cockpit2/electrical/APU_running", on},
    {"APU N1", "sim/cockpit2/electrical/APU_N1_percent", rpm},
    {"APU EGT", "sim/cockpit2/electrical/APU_EGT_c", egt},
    {"APU GEN VOLTS", "sim/cockpit2/electrical/APU_generator_volts", volts},
    {"APU GEN LOAD", "sim/cockpit2/electrical/APU_generator_amps", amps},
    // XP pressure is in aircraft-specific Plane Maker units, not necessarily psi.
    {"HYD 1 PRESS", "sim/cockpit2/hydraulics/indicators/hydraulic_pressure_1", pressure},
    {"HYD 2 PRESS", "sim/cockpit2/hydraulics/indicators/hydraulic_pressure_2", pressure},
    {"HYD 3 PRESS", "sim/cockpit2/hydraulics/indicators/hydraulic_pressure_3", pressure},
    {"HYD 1 QTY", "sim/cockpit2/hydraulics/indicators/hydraulic_fluid_ratio_1", ratio},
    {"HYD 2 QTY", "sim/cockpit2/hydraulics/indicators/hydraulic_fluid_ratio_2", ratio},
    {"HYD 3 QTY", "sim/cockpit2/hydraulics/indicators/hydraulic_fluid_ratio_3", ratio},
    {"BRAKE ACCUM", "sim/cockpit2/hydraulics/indicators/brake_accumulator_pressure_ratio", ratio},

    {"TANK 1 FUEL", "sim/cockpit2/fuel/fuel_quantity[0]", kg, Tank1},
    {"TANK 2 FUEL", "sim/cockpit2/fuel/fuel_quantity[1]", kg, Tank2},
    {"TANK 3 FUEL", "sim/cockpit2/fuel/fuel_quantity[2]", kg, Tank3},
    {"TANK 1 TEMP", "sim/cockpit2/fuel/fuel_temp_at_fuel_tank[0]", fuelTemp, Tank1},
    {"TANK 2 TEMP", "sim/cockpit2/fuel/fuel_temp_at_fuel_tank[1]", fuelTemp, Tank2},
    {"TANK 3 TEMP", "sim/cockpit2/fuel/fuel_temp_at_fuel_tank[2]", fuelTemp, Tank3},
    {"PUMP 1 PRESS", "sim/cockpit2/fuel/tank_pump_pressure_psi[0]", pump, Tank1},
    {"PUMP 2 PRESS", "sim/cockpit2/fuel/tank_pump_pressure_psi[1]", pump, Tank2},
    {"PUMP 3 PRESS", "sim/cockpit2/fuel/tank_pump_pressure_psi[2]", pump, Tank3},
    {"FUEL PRESS L", "sim/cockpit2/engine/indicators/fuel_pressure_psi[0]", psi},
    {"FUEL PRESS R", "sim/cockpit2/engine/indicators/fuel_pressure_psi[1]", psi},
    {"FUEL QTY WARN", "sim/cockpit2/annunciators/fuel_quantity", on},

    {"CABIN ALT", "sim/cockpit2/pressurization/indicators/cabin_altitude_ft", altitude},
    {"CABIN V/S", "sim/cockpit2/pressurization/indicators/cabin_vvi_fpm", vvi},
    {"CABIN DIFF", "sim/cockpit2/pressurization/indicators/pressure_diffential_psi", delta},
    {"OUTFLOW", "sim/cockpit2/pressurization/indicators/outflow_valve", ratio},
    {"BLEED L", "sim/cockpit2/bleedair/indicators/bleed_available_left", ratio},
    {"BLEED C", "sim/cockpit2/bleedair/indicators/bleed_available_center", ratio},
    {"BLEED R", "sim/cockpit2/bleedair/indicators/bleed_available_right", ratio},
    {"PACK L CMD", "sim/cockpit2/bleedair/actuators/pack_left", on},
    {"PACK R CMD", "sim/cockpit2/bleedair/actuators/pack_right", on},
    {"APU BLEED CMD", "sim/cockpit2/bleedair/actuators/apu_bleed", on},
    {"DUCT HOT", "sim/cockpit2/annunciators/hvac", on},
    {"CABIN HI", "sim/cockpit2/annunciators/cabin_altitude_12500", on},

    {"N1 L", "sim/cockpit2/engine/indicators/N1_percent[0]", rpm},
    {"N1 R", "sim/cockpit2/engine/indicators/N1_percent[1]", rpm},
    {"N2 L", "sim/cockpit2/engine/indicators/N2_percent[0]", rpm},
    {"N2 R", "sim/cockpit2/engine/indicators/N2_percent[1]", rpm},
    {"EGT L", "sim/flightmodel2/engines/EGT_deg_cel[0]", egt, Egt},
    {"EGT R", "sim/flightmodel2/engines/EGT_deg_cel[1]", egt, Egt},
    {"FLOW L", "sim/cockpit2/engine/indicators/fuel_flow_kg_sec[0]", flow},
    {"FLOW R", "sim/cockpit2/engine/indicators/fuel_flow_kg_sec[1]", flow},
    {"OIL PRESS L", "sim/cockpit2/engine/indicators/oil_pressure_psi[0]", psi},
    {"OIL PRESS R", "sim/cockpit2/engine/indicators/oil_pressure_psi[1]", psi},
    {"OIL TEMP L", "sim/cockpit2/engine/indicators/oil_temperature_deg_C[0]", temp, Oil},
    {"OIL TEMP R", "sim/cockpit2/engine/indicators/oil_temperature_deg_C[1]", temp, Oil},

    {"EPR L", "sim/cockpit2/engine/indicators/EPR_ratio[0]", epr},
    {"EPR R", "sim/cockpit2/engine/indicators/EPR_ratio[1]", epr},
    {"OIL QTY L", "sim/cockpit2/engine/indicators/oil_quantity_ratio[0]", ratio},
    {"OIL QTY R", "sim/cockpit2/engine/indicators/oil_quantity_ratio[1]", ratio},
    {"THRUST L", "sim/cockpit2/engine/indicators/thrust_n[0]", thrust},
    {"THRUST R", "sim/cockpit2/engine/indicators/thrust_n[1]", thrust},
    {"REV L", "sim/flightmodel2/engines/thrust_reverser_deploy_ratio[0]", ratio},
    {"REV R", "sim/flightmodel2/engines/thrust_reverser_deploy_ratio[1]", ratio},
    {"GEAR 1", "sim/flightmodel2/gear/deploy_ratio[0]", ratio},
    {"GEAR 2", "sim/flightmodel2/gear/deploy_ratio[1]", ratio},
    {"GEAR 3", "sim/flightmodel2/gear/deploy_ratio[2]", ratio},
    {"STABILIZER", "sim/flightmodel2/controls/stabilizer_deflection_degrees", angle},

    {"A/P 1", "sim/cockpit2/autopilot/autopilot_on", on},
    {"A/P 2", "sim/cockpit2/autopilot/autopilot2_on", on},
    {"A/P 3", "sim/cockpit2/autopilot/autopilot3_on", on},
    {"A/T", "sim/cockpit2/autopilot/autothrottle_on", on},
    {"A/T ARM", "sim/cockpit2/autopilot/autothrottle_arm", on},
    {"HDG SEL", "sim/cockpit2/autopilot/heading_status", capture},
    {"NAV", "sim/cockpit2/autopilot/nav_status", mode},
    {"ALT HOLD", "sim/cockpit2/autopilot/altitude_hold_status", mode},
    {"G/S", "sim/cockpit2/autopilot/glideslope_status", mode},
    {"VNAV PATH", "sim/cockpit2/autopilot/vnav_status", mode},
    {"VNAV SPD", "sim/cockpit2/autopilot/vnav_speed_status", mode},
    {"APP", "sim/cockpit2/autopilot/approach_status", mode},

    {"FLAPS 1", "sim/flightmodel2/controls/flap1_deploy_ratio", ratio},
    {"SLATS 1", "sim/flightmodel2/controls/slat1_deploy_ratio", ratio},
    {"SPEEDBRAKE", "sim/flightmodel2/controls/speedbrake_ratio", ratio},
    {"ICE WARN", "sim/cockpit2/annunciators/ice", on},
    {"WING ICE L", "sim/flightmodel/failures/frm_ice", ratio},
    {"WING ICE R", "sim/flightmodel/failures/frm_ice2", ratio},
    {"PITOT ICE L", "sim/flightmodel/failures/pitot_ice", ratio},
    {"PITOT ICE R", "sim/flightmodel/failures/pitot_ice2", ratio},
    {"INLET ICE L", "sim/flightmodel/failures/inlet_ice_per_engine[0]", ratio},
    {"INLET ICE R", "sim/flightmodel/failures/inlet_ice_per_engine[1]", ratio},
    {"STATIC ICE L", "sim/flightmodel/failures/stat_ice", ratio},
    {"STATIC ICE R", "sim/flightmodel/failures/stat_ice2", ratio},
};
} // namespace reading

inline constexpr auto &systemReadingSpecs = reading::specs;
inline constexpr const char *systemReadingGroups[] = {"ELEC", "APU / HYD", "FUEL", "CABIN / AIR",
                                                      "ENGINE", "ENGINE / GEAR", "AUTOPILOT", "FLAPS / ICE"};

struct SystemReadings {
    static constexpr size_t count = std::size(systemReadingSpecs), groupSize = 12;
    static constexpr size_t wireBytes = 1 + 2 * count;
    static_assert(wireBytes <= 230 && count == groupSize * std::size(systemReadingGroups));

  private:
    // Zero is unavailable. One encodes the lowest permitted value, including
    // genuine zero volts, stopped engines, switches off and retracted gear.
    std::array<uint16_t, count> code{};
    friend struct SystemReadingMonitor;

  public:
    bool has(size_t i) const { return i < count && code[i] != 0; }
    void observe(size_t i, double value) {
        check(i < count, "Unknown XP reading");
        const auto &scale = systemReadingSpecs[i].scale;
        code[i] = 0;
        value *= scale.factor;
        if (!std::isfinite(value) || value < scale.low || value > scale.high ||
            (scale.format != reading::Format::Number && value != std::floor(value)))
            return;
        unsigned sample = unsigned(scale.steps(value - scale.low) + 1);
        if (scale.valid(sample))
            code[i] = uint16_t(sample);
    }
    string text(size_t i) const {
        if (!has(i))
            return "--";
        const auto &s = systemReadingSpecs[i].scale;
        unsigned level = code[i] - 1;
        if (s.format == reading::Format::Switch)
            return level ? "ON" : "OFF";
        if (s.format != reading::Format::Number)
            return !level ? "OFF" : level == 1 ? "ARM" : "CAP";
        char buf[48];
        int decimals = s.step >= 1 ? 0 : s.step >= .1 ? 1 : 2;
        std::snprintf(buf, sizeof buf, "%.*f%s%s", decimals, s.low + level * s.step,
                      *s.unit ? " " : "", s.unit);
        return buf;
    }
    void write(Writer &w) const {
        if (std::none_of(code.begin(), code.end(), [](uint16_t v) { return v; })) {
            w.u8(0);
            return;
        }
        w.u8(uint8_t(count));
        for (auto v : code)
            w.u16(v);
    }
    void read(Reader &r) {
        code.fill(0);
        auto n = r.u8();
        if (!n)
            return;
        check(n == count, "Unexpected XP readings count");
        std::array<uint16_t, count> next{};
        for (size_t i = 0; i < count; ++i) {
            auto v = r.u16();
            check(systemReadingSpecs[i].scale.valid(v), "Invalid XP instrument reading");
            next[i] = uint16_t(v);
        }
        code = next;
    }
};

// The simulator thread resolves optional stock refs on aircraft load, then
// samples at 5 Hz. A missing array element must not impersonate a valid zero.
template <class Ref> struct SystemReadingSource {
  private:
    std::array<Ref, SystemReadings::count> refs{};
    bool enabled = false, oilFahrenheit = false;
    double last = -1;
    SystemReadings values;
    static double config(const char *path) {
        auto ref = Ref::input(path);
        return ref.scalar() ? ref.get() : NAN;
    }

  public:
    void bind(bool ff) {
        *this = {};
        if (!ff)
            return;
        enabled = true;
        auto buses = config("sim/aircraft/electrical/num_buses");
        auto generators = config("sim/aircraft/electrical/num_generators");
        auto batteries = config("sim/aircraft/electrical/num_batteries");
        auto oilC = config("sim/aircraft/engine/acf_oilT_is_C");
        oilFahrenheit = oilC == 0;
        auto tank = [](const char *path) {
            double ratio = config(path);
            return ratio > 0 && ratio <= 1;
        };
        auto fitted = [](double n, int slot, int maxSlots) {
            return n >= slot && n <= maxSlots && n == std::floor(n);
        };
        std::array<bool, reading::GateCount> available{};
        available[reading::Any] = available[reading::Egt] = true;
        available[reading::Bus1] = fitted(buses, 1, 6);
        available[reading::Bus2] = fitted(buses, 2, 6);
        available[reading::Battery] = fitted(batteries, 1, 8);
        available[reading::Gen1] = fitted(generators, 1, 8);
        available[reading::Gen2] = fitted(generators, 2, 8);
        available[reading::Tank1] = tank("sim/aircraft/overflow/acf_tank_rat[0]");
        available[reading::Tank2] = tank("sim/aircraft/overflow/acf_tank_rat[1]");
        available[reading::Tank3] = tank("sim/aircraft/overflow/acf_tank_rat[2]");
        available[reading::Oil] = oilC == 0 || oilC == 1;
        for (size_t i = 0; i < refs.size(); ++i) {
            auto &s = systemReadingSpecs[i];
            if (!available[s.gate])
                continue;
            refs[i] = Ref::input(s.path);
            // XP11 exposes the older flight-model EGT name, also in Celsius.
            if (!refs[i].scalar() && s.gate == reading::Egt) {
                string legacy(s.path);
                legacy.replace(legacy.find("_cel"), 4, "_C");
                refs[i] = Ref::input(legacy);
            }
        }
    }
    void sample(SystemReadings &out, double t) {
        if (!enabled || !std::isfinite(t)) {
            out = {};
            last = -1;
            return;
        }
        if (last < 0 || t < last || t - last >= .2 - 1e-6) {
            last = t;
            values = {};
            for (size_t i = 0; i < refs.size(); ++i) {
                if (!refs[i].scalar())
                    continue;
                double native = refs[i].get();
                if (oilFahrenheit && systemReadingSpecs[i].gate == reading::Oil)
                    native = (native - 32) / 1.8;
                values.observe(i, native);
            }
        }
        out = values;
    }
};

struct SystemReadingMonitor {
    static constexpr size_t count = SystemReadings::count;
    static constexpr double persistence = 2;
    size_t common = 0, different = 0, first = count;
    string warning;

  private:
    std::array<double, count> since{};
    std::array<bool, count> pending{}, flagged{};
    double last = -1;

  public:
    bool differs(size_t i) const { return i < count && flagged[i]; }
    void update(const SystemReadings &local, const SystemReadings &peer, double t, bool enabled) {
        if (!enabled || !std::isfinite(t) || t < 0) {
            *this = {};
            return;
        }
        if (t < last || t - last > .65)
            pending.fill(false);
        last = t;
        common = different = 0;
        first = count;
        warning.clear();
        for (size_t i = 0; i < count; ++i) {
            const auto &s = systemReadingSpecs[i];
            flagged[i] = false;
            if (!local.has(i) || !peer.has(i)) {
                pending[i] = false;
                continue;
            }
            ++common;
            int delta = std::abs(int(local.code[i]) - int(peer.code[i]));
            if (delta <= s.scale.steps(s.scale.tolerance)) {
                pending[i] = false;
                continue;
            }
            if (!pending[i]) {
                pending[i] = true;
                since[i] = t;
            }
            if (t - since[i] < persistence)
                continue;
            flagged[i] = true;
            if (++different == 1) {
                first = i;
                warning = string(s.label) + " " + local.text(i) + " / " + peer.text(i);
            }
        }
    }
};
} // namespace crew
