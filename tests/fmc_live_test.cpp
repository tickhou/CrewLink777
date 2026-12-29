#include "../src/fmc_live.hpp"
#include "../src/model.hpp"
#include <cassert>
#include <iostream>

using namespace crew;

// A fixture for the three read-only XPLMNavigation calls. FF pages come
// through the real CduCheck parser, independently of this native flight plan.
struct NativeFixture {
    int count = 0, to = 0, lookups = 0, navRef = -1, altitude = 24000;
    string identifier = "PRIVATE";
    float lat = 37.1234f;
    bool unterminated = false, changing = false;
    FmcLive sample(FmcMonitor &monitor, double t) {
        return monitor.sample(
            t, [this] { return count; }, [this] { return to; },
            [this](int i, int *type, char *id, int *ref, int *alt, float *y, float *x) {
                assert(*ref == -1 && i >= 0 && i < count);
                ++lookups;
                *type = i == 1 ? 2048 : 512;
                if (unterminated)
                    std::memset(id, 'Q', 256);
                else if (i != 1)
                    std::strcpy(id, identifier.c_str());
                *ref = navRef; // Simulator-local lookup result, deliberately excluded.
                *alt = altitude + i;
                *y = lat;
                *x = -122.4f + i;
                if (changing && i == count - 1)
                    --count;
            });
    }
};

static FmcLive snapshot(FmcMonitor &monitor, double t) {
    return NativeFixture{}.sample(monitor, t);
}
static void display(FmcMonitor &monitor, unsigned unit, double t, const string &title, const string &fix,
                    const string &limit = "250/ 2500A", bool fonts = true, bool stable = true) {
    string text(14 * 24, ' ');
    assert(title.size() <= 24 && fix.size() < 10 && limit.size() <= 10);
    text.replace(0, title.size(), title);
    if (title.find("LEGS") != string::npos) {
        text.replace(2 * 24, fix.size(), fix);
        text.replace(2 * 24 + 14, limit.size(), limit);
    } else {
        bool first = title.find("1/") != string::npos;
        text.replace(24, 24, first ? "ORIGIN              DEST" : "VIA                   TO");
        text.replace(2 * 24, fix.size(), fix);
        text.replace(2 * 24 + 20, 4, "EGLL");
    }
    CduCheck::Sizes sizes;
    sizes.fill(1);
    if (limit == "276/ 7630" || limit == "277/ 7642")
        std::fill_n(sizes.begin() + 2 * 24 + 14, limit.size(), 2);
    CduCheck cdu;
    cdu.readPrompts(text.data(), 14, 24, false, fonts ? &sizes : nullptr);
    monitor.observe(unit, t, text.data(), 14, 24, cdu.fixes, cdu.fields);
    if (stable)
        monitor.observe(unit, t + .06, text.data(), 14, 24, cdu.fixes, cdu.fields);
}
static FmcLive roundTrip(const FmcLive &frame) {
    Writer w;
    frame.write(w);
    static_assert(FmcLive::wireSize == 80 && FmcLive::wireSize <= 96);
    assert(w.b.size() == FmcLive::wireSize);
    for (auto label : {"PRIVATE", "LACRE", "EGLL", "LEGS", "2500A"})
        assert(w.b.find(label) == string::npos);
    Reader r{w.b};
    FmcLive received;
    received.read(r);
    r.end();
    return received;
}
static void nativeChecks() {
    NativeFixture a, b;
    FmcMonitor left, right;
    assert(!a.sample(left, 1).xp.count);
    a.count = b.count = 3;
    b.navRef = 567;
    auto l = roundTrip(a.sample(left, 2));
    auto r = b.sample(right, 2);
    assert(l.xp.count == 3 && l.xp.to == 1 && l.xpStatus(r) == "XP FMS / 3 entries agree / TO 1");
    assert(l.diff(r).empty() && l.ffStatus(r, 0) == "View numbered RTE or LEGS");
    b.identifier = "OTHER";
    assert(l.xpStatus(b.sample(right, 2.9)) == l.xpStatus(r) && b.lookups == 3);
    r = roundTrip(b.sample(right, 3));
    assert(l.xpStatus(r).find("waypoints differ") != string::npos && b.lookups == 6);
    assert(l.diff(r).empty()); // Never issue an FF alarm for an independent XP route.
    b.identifier = a.identifier;
    b.lat += .01f;
    assert(l.xpStatus(b.sample(right, 4)).find("waypoints differ") != string::npos);
    b.lat = a.lat;
    b.altitude++;
    assert(l.xpStatus(b.sample(right, 5)).find("altitudes differ") != string::npos);
    b.altitude--;
    b.to = 1;
    assert(l.xpStatus(b.sample(right, 6)).find("TO index differs") != string::npos);
    b.to = -1;
    assert(l.xpStatus(b.sample(right, 7)).find("TO unknown") != string::npos);
    b.count = 2;
    assert(l.xpStatus(b.sample(right, 8)).find("counts differ") != string::npos);
    b.count = 0;
    assert(l.xpStatus(b.sample(right, 9)) == "XP FMS / no paired plan");
    b.count = 100;
    assert(b.sample(right, 10).xp.count == 100);
    b.count = 101;
    assert(!b.sample(right, 11).xp.count);
    b.count = 3;
    b.lat = NAN;
    assert(!b.sample(right, 12).xp.count);
    b.lat = 12;
    b.unterminated = true;
    assert(!b.sample(right, 13).xp.count);
    b.unterminated = false;
    b.identifier.assign(255, 'A');
    assert(b.sample(right, 14).xp.count == 3);
    b.changing = true;
    assert(!b.sample(right, 15).xp.count);
    assert(!a.sample(left, NAN).xp.count);
}
static void ffChecks() {
    FmcMonitor left, right;
    display(left, 0, 1, "ACT RTE 1 LEGS   1/3", "LACRE", "276/ 7630");
    display(right, 0, 1, "ACT RTE 1 LEGS   2/3", "JONZE");
    auto l = roundTrip(snapshot(left, 1.1)), r = snapshot(right, 1.1);
    assert(l.cdu[0].seen == 1 && l.cdu[0].total == 3 && l.cdu[0].limits);
    assert(l.diff(r).empty() && l.ffStatus(r, 0).find("same pages") != string::npos);
    display(left, 0, 2, "ACT RTE 1 LEGS   2/3", "JONZE");
    display(right, 0, 2, "ACT RTE 1 LEGS 1 / 3", "LACRE", "277/ 7642");
    display(left, 0, 3, "ACT RTE 1 LEGS   3/3", "VAMPS");
    display(right, 0, 3, "ACT RTE 1 LEGS   3/3", "VAMPS");
    l = roundTrip(snapshot(left, 3.1));
    r = roundTrip(snapshot(right, 3.1));
    assert(l.diff(r).empty() && l.ffStatus(r, 0).find("3/3 fixes+limits agree") != string::npos);
    assert(l.cdu[0].age == 2);
    // A redraw can show the new title and old rows for a frame. Do not
    // publish a stale result or lose the whole review during that frame.
    display(left, 0, 3.2, "ACT RTE 1 LEGS   2/3", "VAMPS", "250/ 2500A", true, false);
    assert(!snapshot(left, 3.2).cdu[0].seen);
    display(left, 0, 3.25, "ACT RTE 1 LEGS   2/3", "JONZE");
    assert(snapshot(left, 3.4).cdu[0].seen == 3);
    string blank(14 * 24, ' ');
    left.observe(0, 3.5, blank.data(), 14, 24, 0, 0);
    assert(!snapshot(left, 3.5).cdu[0].seen);
    display(left, 0, 3.6, "ACT RTE 1 LEGS   3/3", "VAMPS");
    assert(snapshot(left, 3.7).cdu[0].seen == 3);
    // Same final visible page but different earlier legs.
    right.resetPages();
    display(right, 0, 4, "ACT RTE 1 LEGS   1/3", "OTHER");
    display(right, 0, 5, "ACT RTE 1 LEGS   2/3", "JONZE");
    display(right, 0, 6, "ACT RTE 1 LEGS   3/3", "VAMPS");
    assert(l.diff(snapshot(right, 6.1)) == "CDU L ACT RTE1 LEGS fixes");
    display(right, 0, 7, "ACT RTE 1 LEGS   1/3", "LACRE", "276/ 7630");
    assert(snapshot(right, 7.1).cdu[0].seen == 1); // An edited page invalidated the old review.
    display(right, 0, 8, "ACT RTE 1 LEGS   2/3", "JONZE", "250/ 2500B");
    display(right, 0, 9, "ACT RTE 1 LEGS   3/3", "VAMPS");
    assert(l.diff(snapshot(right, 9.1)) == "CDU L ACT RTE1 LEGS limits");
    display(right, 0, 10, "ACT RTE 1 LEGS   2/3", "JONZE", "250/ 2500B", false);
    display(right, 0, 11, "ACT RTE 1 LEGS   1/3", "LACRE");
    display(right, 0, 12, "ACT RTE 1 LEGS   3/3", "VAMPS");
    r = snapshot(right, 12.1);
    assert(!r.cdu[0].limits && l.diff(r).empty() && l.ffStatus(r, 0).find("fixes agree") != string::npos);
    display(right, 0, 13, "ACT RTE 1 LEGS   1/4", "LACRE");
    assert(l.diff(snapshot(right, 13.1)) == "CDU L ACT RTE1 LEGS page count");
    display(right, 0, 14, "MOD RTE 1 LEGS   1/4", "LACRE");
    display(right, 0, 15, "MOD RTE 1 LEGS   2/4", "JONZE");
    assert(l.diff(snapshot(right, 15.1)).empty() && snapshot(right, 15.1).cdu[0].seen == 2);
    display(right, 0, 16, "MOD RTE 2 LEGS   3/4", "VAMPS");
    assert(snapshot(right, 16.1).cdu[0].seen == 1);

    left.resetPages();
    right.resetPages();
    for (auto *monitor : {&left, &right}) {
        display(*monitor, 0, 1, "RTE 1 LEGS      1/2", "LACRE");
        display(*monitor, 1, 1, "RTE 2           1/2", "KJFK");
        display(*monitor, 1, 2, "RTE 2           2/2", monitor == &left ? "V336" : "V337");
        display(*monitor, 2, 2, "MOD RTE 1 LEGS  1/1", "LACRE");
    }
    l = roundTrip(snapshot(left, 2.1));
    r = roundTrip(snapshot(right, 2.1));
    assert(l.diff(r) == "CDU R RTE2 segments" && l.cdu[0].seen == 1 && l.cdu[1].seen == 2);
    assert(l.cdu[2].seen == 1 && l.cdu[2].label() == "MOD RTE1 LEGS ");
    display(right, 1, 3, "RTE 2 LEGS       1/2", "LACRE");
    assert(l.diff(snapshot(right, 3.1)).empty());
}
static void limitsAndExpiry() {
    FmcMonitor monitor;
    for (auto title : {"RTE 1 LEGS", "LEGS 1/3", "RTE 3 LEGS 1/3", "RTE 2 LEGS 0/2", "RTE 2 LEGS 2/1",
                       "RTE 1 LEGS 01/100", "RTE 2 LEGS 1/3XYZ", "RTE 1 LEGS 2//3", "RTE 2 DATA 1/1"}) {
        display(monitor, 0, 1, title, "LACRE");
        assert(!snapshot(monitor, 1.1).cdu[0].seen);
    }
    display(monitor, 0, 2, "RTE 2 LEGS 1/2", "FIRST", "", true, false);
    assert(!snapshot(monitor, 2).cdu[0].seen);
    display(monitor, 0, 3, "RTE 2 LEGS 1/2", "FIRST");
    for (int t = 4; t <= 124; t += 5)
        display(monitor, 0, t, "RTE 2 LEGS 2/2", "FINAL");
    assert(snapshot(monitor, 124.1).cdu[0].seen == 1);
    assert(!snapshot(monitor, 135).cdu[0].seen);
    display(monitor, 2, 136, "ACT RTE 1 LEGS 99/99", "LAST");
    assert(snapshot(monitor, 136.1).cdu[2].total == 99);
    assert(!snapshot(monitor, 130).cdu[2].seen);
    string empty(14 * 24, ' ');
    empty.replace(0, 9, "RTE 1 1/2");
    for (double t : {130., 130.1})
        monitor.observe(0, t, empty.data(), 14, 24, 0, 0x80000123u);
    assert(!snapshot(monitor, 130.1).cdu[0].seen);
    monitor.observe(5, 1, nullptr, 14, 24, 0, 0);
    monitor.observe(0, 1, nullptr, 14, 24, 0, 0);
    monitor.observe(1, 1, "", 14, 25, 0, 0);
    auto blank = snapshot(monitor, 140);
    Writer wire;
    blank.write(wire);
    auto rejects = [](const Bytes &bytes) {
        try {
            Reader input{bytes};
            FmcLive result;
            result.read(input);
            input.end();
            assert(false);
        } catch (const std::runtime_error &) {
        }
    };
    for (size_t i = 0; i < wire.b.size(); ++i)
        rejects(wire.b.substr(0, i));
    for (int pos : {0, 1, 2, 3, 4, 8, 16, 20, 40, 60, 62, 64, 72}) {
        auto damaged = wire.b;
        damaged[pos] = char(255);
        rejects(damaged);
    }
}
int main() {
    nativeChecks();
    ffChecks();
    limitsAndExpiry();
    std::cout << "XP FMS native entries and independent FF RTE/LEGS multi-page review passed\n";
}
