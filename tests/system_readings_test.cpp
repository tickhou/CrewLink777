#include "../src/system_readings.hpp"
#include <iostream>
#include <map>
#include <set>

using namespace crew;

namespace {
template <class F> void rejects(F fn) {
    try {
        fn();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Expected invalid XP reading rejection");
}
size_t indexOf(const string &label) {
    for (size_t i = 0; i < SystemReadings::count; ++i)
        if (systemReadingSpecs[i].label == label)
            return i;
    throw std::runtime_error("Missing instrument " + label);
}
Bytes encode(const SystemReadings &x) {
    Writer writer;
    x.write(writer);
    return writer.b;
}
void decode(const Bytes &bytes, SystemReadings &out) {
    Reader reader{bytes};
    out.read(reader);
    reader.end();
}
void wire() {
    SystemReadings a, b;
    check(encode(a) == Bytes(1, 0) && a.text(0) == "--", "Non-FF wire cost");
    static_assert(SystemReadings::count == 96 && SystemReadings::wireBytes == 193);
    static_assert(SystemReadings::wireBytes <= 230);
    std::set<string> paths, labels;
    for (const auto &item : systemReadingSpecs) {
        check(paths.insert(item.path).second && labels.insert(item.label).second);
        const auto &s = item.scale;
        check(s.low < s.high && s.factor > 0 && s.step > 0 && s.tolerance >= 0);
        check(s.steps(s.high - s.low) <= 65534, "Code width");
    }
    for (bool high : {false, true}) {
        for (size_t i = 0; i < a.count; ++i) {
            const auto &s = systemReadingSpecs[i].scale;
            a.observe(i, (high ? s.high : s.low) / s.factor);
            check(a.has(i), systemReadingSpecs[i].label);
        }
        auto bytes = encode(a);
        check(bytes.size() == SystemReadings::wireBytes);
        decode(bytes, b);
        check(encode(b) == bytes);
        for (size_t i = 0; i < a.count; ++i)
            check(b.has(i) && b.text(i) == a.text(i), "Extremes must round trip");
    }
    auto full = encode(a);
    for (size_t n = 0; n < full.size(); ++n)
        rejects([&] { decode(full.substr(0, n), b); });
    check(!b.has(0), "Truncated frame clears old data");
    auto bad = full;
    ++bad[0];
    rejects([&] { decode(bad, b); });
    for (size_t i = 0; i < a.count; ++i) {
        bad = full;
        bad[2 * i + 1] = bad[2 * i + 2] = char(0xff);
        rejects([&] { decode(bad, b); });
    }
    bad = full;
    bad[2 * indexOf("HDG SEL") + 1] = 2; // an armed state does not exist for HDG SEL
    rejects([&] { decode(bad, b); });
    decode(full, b);
    decode(Bytes(1, 0), b);
    check(encode(b) == Bytes(1, 0) && !b.has(b.count));
    rejects([&] { a.observe(a.count, 1); });
    for (size_t i = 0; i < a.count; ++i) {
        auto s = systemReadingSpecs[i].scale;
        for (double value : {double(NAN), double(INFINITY), double(-INFINITY),
                             (s.high + s.step) / s.factor, (s.low - s.step) / s.factor}) {
            a.observe(i, value);
            check(!a.has(i));
        }
    }
    check(encode(a).size() == 1);
}
struct FakeRef {
    static inline std::map<string, double> sources;
    static inline unsigned lookups = 0, reads = 0;
    const double *value = nullptr;
    static FakeRef input(const string &name) {
        ++lookups;
        auto it = sources.find(name);
        return {it == sources.end() ? nullptr : &it->second};
    }
    bool scalar() const { return value != nullptr; }
    double get() const {
        check(scalar(), "Invalid sensor read");
        ++reads;
        return *value;
    }
    void set(double) = delete;
};
void source() {
    SystemReadingSource<FakeRef> input;
    SystemReadings readings;
    auto &data = FakeRef::sources;
    data = {{"sim/aircraft/electrical/num_buses", 1},
            {"sim/aircraft/electrical/num_generators", 1},
            {"sim/aircraft/electrical/num_batteries", 1},
            {"sim/aircraft/overflow/acf_tank_rat[0]", .2},
            {"sim/aircraft/overflow/acf_tank_rat[1]", 0},
            {"sim/aircraft/engine/acf_oilT_is_C", 0},
            {"sim/cockpit2/electrical/bus_volts[0]", 0},
            {"sim/cockpit2/electrical/bus_volts[1]", 0},
            {"sim/cockpit2/electrical/generator_amps[1]", 0},
            {"sim/cockpit2/electrical/battery_amps[0]", -12.4},
            {"sim/cockpit2/fuel/fuel_quantity[0]", 41002},
            {"sim/cockpit2/fuel/fuel_quantity[1]", 0},
            {"sim/cockpit2/hydraulics/indicators/hydraulic_pressure_1", 950},
            {"sim/cockpit2/hydraulics/indicators/hydraulic_fluid_ratio_2", .80},
            {"sim/cockpit2/pressurization/indicators/pressure_diffential_psi", -.4},
            {"sim/cockpit2/engine/indicators/oil_temperature_deg_C[0]", 212},
            {"sim/cockpit2/engine/indicators/fuel_flow_kg_sec[0]", 1.25},
            {"sim/flightmodel2/engines/EGT_deg_C[0]", 510},
            {"sim/cockpit2/autopilot/autopilot_on", 0},
            {"sim/cockpit2/autopilot/heading_status", 1},
            {"sim/cockpit2/autopilot/glideslope_status", 1},
            {"sim/cockpit2/autopilot/nav_status", 2},
            {"sim/cockpit2/annunciators/ice", .2}};
    auto text = [&](const string &label) { return readings.text(indexOf(label)); };
    input.bind(false);
    input.sample(readings, 1);
    check(!FakeRef::reads && !FakeRef::lookups && encode(readings).size() == 1);
    input.bind(true);
    input.sample(readings, 1);
    check(text("BUS 1 VOLTS") == "0.0 V" && text("BUS 2 VOLTS") == "--" && text("GEN 2 LOAD") == "--");
    check(text("BAT AMPS") == "-12.4 A" && text("TANK 1 FUEL") == "41000 kg" && text("TANK 2 FUEL") == "--");
    check(text("HYD 1 PRESS") == "950 raw" && text("HYD 2 QTY") == "80 %" && text("HYD 3 QTY") == "--");
    check(text("CABIN DIFF") == "-0.4 psi" && text("FLOW L") == "4500 kg/h");
    check(text("EGT L") == "510 C" && text("OIL TEMP L") == "100 C");
    check(text("A/P 1") == "OFF" && text("HDG SEL") == "--" && text("ICE WARN") == "--");
    check(text("G/S") == "ARM" && text("NAV") == "CAP");
    auto reads = FakeRef::reads;
    data["sim/cockpit2/electrical/bus_volts[0]"] = NAN;
    input.sample(readings, 1.15);
    check(FakeRef::reads == reads && text("BUS 1 VOLTS") == "0.0 V", "Rate-limited polling");
    input.sample(readings, 1.2);
    check(text("BUS 1 VOLTS") == "--", "Failed array read cannot become a valid zero");
    data["sim/flightmodel2/engines/EGT_deg_cel[0]"] = 615;
    data["sim/aircraft/engine/acf_oilT_is_C"] = 1;
    data["sim/aircraft/electrical/num_buses"] = 2;
    input.bind(true);
    input.sample(readings, 1.21);
    check(text("EGT L") == "615 C" && text("OIL TEMP L") == "212 C" && text("BUS 2 VOLTS") == "0.0 V");
    input.bind(false);
    input.sample(readings, 1.23);
    check(encode(readings).size() == 1);
}
void monitor() {
    SystemReadings a, b;
    SystemReadingMonitor m;
    const auto bus = indexOf("BUS 1 VOLTS"), ap = indexOf("A/P 1");
    a.observe(bus, 28);
    b.observe(bus, 25);
    a.observe(ap, 1);
    for (int i = 0; i <= 10; ++i)
        m.update(a, b, i * .25, true);
    check(m.common == 1 && !m.different && m.warning.empty(), "Missing and exact-threshold comparisons");
    b.observe(bus, 24.9);
    for (int i = 0; i < 8; ++i)
        m.update(a, b, 3 + i * .25, true);
    check(!m.different, "Ignore transients");
    b.observe(ap, 0);
    m.update(a, b, 5, true);
    check(m.common == 2 && m.first == bus && m.differs(bus) && !m.differs(ap));
    check(m.warning == "BUS 1 VOLTS 28.0 V / 24.9 V");
    for (int i = 1; i <= 8; ++i)
        m.update(a, b, 5 + i * .25, true);
    check(m.different == 2 && m.differs(ap));
    b.observe(bus, NAN);
    m.update(a, b, 7.1, true);
    check(m.first == ap && m.common == 1 && m.different == 1 && !m.differs(bus));
    b.observe(ap, 1);
    m.update(a, b, 7.2, true);
    check(!m.different && m.first == m.count && m.warning.empty(), "Matching values clear immediately");
    b.observe(ap, 0);
    m.update(a, b, 7.3, true);
    m.update(a, b, 10, true);
    check(!m.different, "A sampling gap cannot confirm a mismatch");
    m.update(a, b, 10.1, false);
    check(!m.common && !m.different && !m.differs(ap), "Inactive or stale link resets comparison");
}
} // namespace

int main() {
    try {
        wire();
        source();
        monitor();
        std::cout << "96 XP indications, 193-byte validation, optional sources and persistence passed\n";
    } catch (const std::exception &e) {
        std::cerr << "Failed: " << e.what() << '\n';
        return 1;
    }
}
