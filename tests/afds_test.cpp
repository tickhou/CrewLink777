#include "../src/mcp.hpp"
#include <iostream>
#include <map>

using namespace crew;
namespace {
template <class Fn> void rejects(Fn fn) {
    try {
        fn();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Expected invalid guidance packet rejection");
}
struct Gauge {
    static inline std::map<string, double> sources;
    const double *value = nullptr;
    Gauge() = default;
    explicit Gauge(const string &name) {
        auto it = sources.find(name);
        if (it != sources.end())
            value = &it->second;
    }
    bool scalar() const { return value != nullptr; }
    double get() const { return *value; }
    void set(double) = delete;
};
const string prefix = "sim/cockpit2/autopilot/";
Deck activeFpa() {
    Deck d;
    d.windows = {1, 1, 1, 0, 1};
    d.modes[23] = 2;
    d.modes[4] = 19;
    d.dials = 15;
    d.afds.observe(AFDS::TrkFpa, 1);
    return d;
}
Deck roundtrip(const Deck &d) {
    Writer w;
    d.write(w);
    Reader r{w.b};
    Deck peer = Deck::read(r);
    r.end();
    return peer;
}
void indications() {
    auto &data = Gauge::sources;
    data[prefix + "flight_director_pitch_deg"] = -2.3;
    data[prefix + "flight_director_roll_deg"] = 9.2;
    data[prefix + "flight_director2_pitch_deg"] = 1;
    data[prefix + "altitude_hold_ft"] = 30000;
    data[prefix + "altitude_vnav_ft"] = 35000;
    data[prefix + "autothrottle_enabled"] = -1;
    data[prefix + "trk_fpa"] = 1;
    auto &target = data[prefix + "fpa"];
    target = -3.1;
    AFDSSource<Gauge> source;
    source.bind();
    Deck d = activeFpa();
    auto inactive = d;
    inactive.modes[4] = 0;
    inactive.modes[3] = 19;
    check(inactive.modeText(4) != "ROLL" && inactive.modeText(3) != "FPA", "Keep mode enums separate");
    float vertical = -800;
    source.sample(d, vertical);
    check(vertical == -3.1f && d.available(3) && d.targetValid(3, vertical) && d.modeText(4) == "FPA");
    check(d.afds.text(AFDS::Throttle) == "OFF" && d.afds.text(AFDS::PitchL) == "--");
    check(!d.afds.has(AFDS::Hold) && !d.afds.has(AFDS::Vnav));
    d.modes[1] = d.modes[28] = 1;
    d.modes[30] = 1;
    d.modes[31] = 0;
    d.modes[25] = 2;
    d.modes[6] = 1;
    source.sample(d, vertical);
    check(d.afds.text(AFDS::PitchL) == "-2.3 deg" && d.afds.text(AFDS::RollL) == "9.2 deg");
    check(!d.afds.has(AFDS::PitchR) && d.afds.text(AFDS::Hold) == "30000 ft");
    check(!d.afds.has(AFDS::Vnav) && d.modeText(6) == "ARM" && d.modeText(25) == "CAP");
    d.modes[6] = 2;
    d.modes[31] = unknown; // XP11: command bar flag is absent
    source.sample(d, vertical);
    check(d.afds.has(AFDS::PitchR) && !d.afds.has(AFDS::RollR) && d.afds.has(AFDS::Vnav));
    auto peer = roundtrip(d);
    peer.afds.observe(AFDS::PitchL, -.3);
    check(!d.afds.differs(AFDS::PitchL, peer.afds), "Pitch tolerance inclusive");
    peer.afds.observe(AFDS::PitchL, 1);
    check(d.afds.differs(AFDS::PitchL, peer.afds));
    ModeMonitor monitor;
    monitor.update(d, peer, {}, {}, 1);
    monitor.update(d, peer, {}, {}, 1.4);
    check(monitor.warning.empty());
    monitor.update(d, peer, {}, {}, 2.4);
    check(monitor.warning.find("FD L PITCH") != string::npos);
    peer.afds.observe(AFDS::PitchL, NAN);
    monitor.update(d, peer, {}, {}, 2.5);
    check(monitor.warning.empty() && !d.afds.differs(AFDS::PitchL, peer.afds));
    peer.afds.observe(AFDS::Throttle, 2);
    check(!AutoAlign::compatible(1, d, peer), "Different A/T modes inhibit auto correction");
    for (double bad : {double(NAN), double(INFINITY), 12., -2.33, -800.}) {
        target = bad;
        vertical = -900;
        source.sample(d, vertical);
        check(!d.available(3) && vertical == 0, "No V/S fallback as FPA");
    }
    target = -3;
    for (int i = 0; i < 5; ++i) {
        auto x = activeFpa();
        if (i == 0)
            x.windows[0] = 0;
        if (i == 1)
            x.windows[2] = 0;
        if (i == 2)
            x.modes[4] = 4;
        if (i == 3)
            x.modes[23] = unknown;
        data[prefix + "trk_fpa"] = i == 4 ? 0 : 1;
        source.sample(x, vertical);
        check(!x.available(3) && !x.commonUnits(3, d), "Unconfirmed FPA source");
    }
    auto vs = activeFpa();
    vs.windows[4] = 0;
    vs.modes[4] = 4;
    vs.modes[23] = 0;
    vertical = -700;
    source.sample(vs, vertical);
    check(vertical == -700 && vs.available(3) && !vs.commonUnits(3, d));
}
void targets() {
    auto c = activeFpa(), f = activeFpa();
    check(c.compatibleFpa(f, -3.5f, -3.f) && !AutoAlign::compatible(3, c, f));
    check(!c.compatibleFpa(f, -4.1f, -3.f), "FPA gap exceeds one degree");
    f.lamps[6] = 0;
    c.lamps[6] = 1;
    check(!c.compatibleFpa(f, -3.5f, -3.f), "AP lamp disagreement");
    c.lamps[6] = 0;
    Rotary local, remote;
    local.observe(3, true, -3, 0, true, true, false, 1, true);
    local.observe(3, true, -3.1f, 0, true, true, false, 1.01, true);
    check(!local.publish(1.02).stamp, "No movement from changing numbers alone");
    local.observe(3, true, -3.5f, 5, true, true, false, 1.03, true);
    c.moves[3] = local.publish(1.05);
    auto turn = roundtrip(c).moves[3];
    check(turn.stamp && turn.fpa && !turn.mach && !turn.automatic);
    remote.accept(3, turn, false, true, false, 1.05, true);
    float angle = -3.f;
    for (int n = 0; n < 5; ++n) {
        int pulses = remote.drive(3, angle, true, false, 1.1 + n * .06, true);
        check(pulses == -1, "Only one FPA detent per verified step");
        angle -= .1f;
    }
    check(!remote.drive(3, angle, true, false, 1.5, true) && !remote.pending);
    local.observe(3, true, -900, 5, true, true, false, 1.1);
    check(!local.publish(1.11).stamp, "Switching to V/S cancels FPA publication");
    Rotary blocked;
    blocked.accept(3, turn, false, true, false, 2);
    check(!blocked.pending, "FPA target rejected in V/S mode");
    turn.stamp += 2;
    blocked.accept(3, turn, false, true, false, 2.1, true);
    check(!blocked.drive(3, 0, true, false, 2.2) && !blocked.pending, "Mid-turn unit change cancels");
    turn.stamp += 2;
    blocked.accept(3, turn, false, true, false, 2.3, true);
    check(blocked.drive(3, -3, true, false, 2.4, true) == -1);
    check(!blocked.drive(3, -3, true, false, 2.7, true) && !blocked.pending, "No retry on stalled FPA");
    c.moves[3].automatic = true;
    rejects([&] { roundtrip(c); });
    c.moves[3].automatic = false;
    c.moves[3].target = -700;
    rejects([&] { roundtrip(c); });
    c.moves[3].target = -3;
    c.windows[2] = 0;
    rejects([&] { roundtrip(c); });
}
void wire() {
    Writer w;
    AFDS d;
    d.write(w);
    check(w.b.size() == AFDS::wireBytes && w.b.size() <= 70);
    for (size_t n = 0; n < w.b.size(); ++n)
        rejects([&] {
            auto cut = w.b.substr(0, n);
            Reader r{cut};
            d.read(r);
        });
    for (size_t i = 0; i < AFDS::count; ++i)
        rejects([&] {
            auto invalid = w.b;
            invalid[2 * i] = invalid[2 * i + 1] = char(0xff);
            Reader r{invalid};
            d.read(r);
        });
}
} // namespace

int main() {
    try {
        indications();
        targets();
        wire();
        std::cout << "AFDS guidance, 24-byte validation, FPA feedback and V/S isolation passed\n";
    } catch (const std::exception &e) {
        std::cerr << "Failed: " << e.what() << '\n';
        return 1;
    }
}
