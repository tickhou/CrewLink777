#include "../src/model.hpp"
#include <cassert>
#include <iostream>

using namespace crew;

// Synthetic cells in FF's documented 14 x 24 symbol and size arrays.
struct Display {
    string text = string(14 * 24, ' ');
    CduCheck::Sizes sizes{};
    explicit Display(const string &title) {
        sizes.fill(1);
        put(0, 0, title);
    }
    void put(int row, int col, const string &value, int font = 1) {
        assert(row >= 0 && row < 14 && col >= 0 && col + value.size() <= 24);
        int pos = row * 24 + col;
        text.replace(pos, value.size(), value);
        std::fill_n(sizes.begin() + pos, value.size(), font);
    }
    CduCheck read(bool withSizes = true, bool center = false) const {
        CduCheck screen{1, CduCheck::checksum(text.data(), 24), CduCheck::checksum(text.data() + 13 * 24, 24)};
        screen.readPrompts(text.data(), 14, 24, center, withSizes ? &sizes : nullptr);
        return screen;
    }
};

static CduCheck packet(const CduCheck &screen) {
    Writer wire;
    screen.write(wire);
    assert(wire.b.size() == 18 && wire.b.find("LACRE") == string::npos && wire.b.find("KJFK") == string::npos);
    Reader reader{wire.b};
    auto peer = CduCheck::read(reader);
    reader.end();
    assert(!peer.execPrompt()); // The last telemetry packet is never an EXEC request.
    return peer;
}

static void compareDisplays(const Display &a, const Display &b, const string &expected, bool sizes = true) {
    auto first = a.read(sizes), second = b.read(sizes);
    assert(first.execPrompt() && second.execPrompt());
    assert(first.compare(packet(second)) == expected);
    assert(second.compare(packet(first)) == expected);
    assert((first.execPrompt() == second.execPrompt()) == expected.empty());
    assert(first.uplink == second.uplink);
}

static void checkNavigation() {
    Display ident("IDENT");
    ident.put(3, 0, "NAV DATA");
    ident.put(3, 18, "ACTIVE");
    ident.put(4, 0, "B06004001");
    ident.put(4, 11, "APR19MAY16/00");
    auto changed = ident;
    changed.put(6, 11, "MAY17JUN13/00");
    changed.put(8, 0, "OTHER BUILD");
    compareDisplays(ident, changed, "");
    changed.put(4, 11, "MAY17JUN13/00");
    compareDisplays(ident, changed, "IDENT");
    changed = ident;
    changed.put(4, 0, "B06004002");
    compareDisplays(ident, changed, "IDENT", false);

    Display index("DEP/ARR INDEX");
    index.put(2, 0, "<DEP     KJFK       ARR>");
    index.put(4, 9, "EGLL");
    changed = index;
    changed.put(4, 9, "EDDF");
    compareDisplays(index, changed, "DEP ARR");

    Display dep("MOD KJFK DEPARTURES  1/3");
    dep.put(1, 0, "SIDS    RTE 1    RUNWAYS");
    dep.put(2, 0, "MERIT5 <SEL><SEL>    31L");
    dep.put(3, 0, "TRANS");
    dep.put(4, 0, "GREKI  <SEL>");
    changed = dep;
    changed.put(6, 0, "OTHER");
    compareDisplays(dep, changed, "");
    changed.put(4, 0, "BETTE");
    compareDisplays(dep, changed, "DEP ARR");
    changed = dep;
    changed.put(2, 21, "31R");
    compareDisplays(dep, changed, "DEP ARR");
    changed = dep;
    changed.put(2, 0, "HAPIE4");
    compareDisplays(dep, changed, "DEP ARR");
    changed = dep;
    changed.put(1, 12, "2");
    compareDisplays(dep, changed, "DEP ARR");

    Display arr("EGLL ARRIVALS      1/2");
    arr.put(1, 0, "STARS  RTE 1  APPROACHES");
    arr.put(2, 0, "LAM3A  <ACT><ACT> ILS27L");
    changed = arr;
    changed.put(2, 0, "OTHER                   ");
    changed.put(4, 0, "LAM3A  <ACT><ACT> ILS27L");
    compareDisplays(arr, changed, "");
    changed.put(4, 18, "ILS27R");
    compareDisplays(arr, changed, "DEP ARR");
    changed = arr;
    changed.put(2, 7, "     ");
    compareDisplays(arr, changed, "DEP ARR");
    // Full state comparison always matches the same CDU across aircraft.
    Systems mine, peer;
    mine.cdu[0] = peer.cdu[0] = dep.read();
    mine.cdu[1] = arr.read();
    peer.cdu[1] = packet(changed.read());
    mine.cdu[2] = peer.cdu[2] = ident.read();
    assert(mine.compare(peer) == "CDU R DEP ARR");
}

static void checkPerformance() {
    Display climb("ACT ECON CLB         1/3");
    climb.put(1, 0, "CRZ ALT");
    climb.put(2, 0, "FL350");
    climb.put(3, 0, "ECON SPD");
    climb.put(4, 0, "290/.842");
    climb.put(5, 0, "SPD TRANS");
    climb.put(6, 0, "250/10000");
    climb.put(5, 15, "TRANS ALT");
    climb.put(6, 19, "18000");
    auto changed = climb;
    changed.put(4, 0, "291/.841");
    changed.put(4, 12, "350LO 2LONG");
    compareDisplays(climb, changed, "");
    changed.put(6, 19, "12000");
    compareDisplays(climb, changed, "VNAV");
    changed = climb;
    changed.put(6, 0, "240/10000");
    compareDisplays(climb, changed, "VNAV");
    Display cruise("ACT ECON CRZ        2/3");
    cruise.put(1, 0, "CRZ ALT");
    cruise.put(2, 0, "FL370");
    changed = cruise;
    changed.put(4, 12, "1300Z/1512NM");
    changed.put(6, 12, "2030Z/34.5");
    changed.put(8, 12, "FL376 FL350");
    compareDisplays(cruise, changed, "");
    changed.put(2, 0, "FL390");
    compareDisplays(cruise, changed, "VNAV");
    Display descent("MOD 270KT DES        3/3");
    descent.put(1, 0, "E/D AT");
    descent.put(2, 0, "2800 PELLY");
    descent.put(7, 0, "SPD RESTR");
    descent.put(8, 0, "240/8000");
    changed = descent;
    changed.put(8, 0, "220/8000");
    compareDisplays(descent, changed, "VNAV");

    Display takeoff("TAKEOFF REF          1/2");
    takeoff.put(1, 0, "FLAPS");
    takeoff.put(2, 0, "15");
    takeoff.put(3, 0, "THRUST");
    takeoff.put(4, 0, "38 C D-TO");
    takeoff.put(5, 0, "CG   TRIM");
    takeoff.put(6, 0, "25%  5.75");
    takeoff.put(7, 0, "RWY/POS  GR WT");
    takeoff.put(8, 0, "31L/A9   505.1");
    for (int row : {2, 4, 6}) {
        takeoff.put(row - 1, 22, row == 2 ? "V1" : row == 4 ? "VR" : "V2");
        takeoff.put(row, 21, "151", 2);
    }
    changed = takeoff;
    changed.put(8, 9, "504.6");
    changed.put(2, 21, "150", 2);
    compareDisplays(takeoff, changed, "");
    assert(takeoff.read().compare(changed.read(false)).empty());
    for (int row : {2, 4, 6}) {
        changed = takeoff;
        changed.put(row, 21, "151", 1);
        compareDisplays(takeoff, changed, "TAKEOFF");
        compareDisplays(takeoff, changed, "", false); // No sizes, so no V-speed inference.
        changed = takeoff;
        changed.put(row, 0, "20");
        compareDisplays(takeoff, changed, "TAKEOFF", false);
    }
    changed = takeoff;
    changed.put(8, 0, "31L/A3");
    compareDisplays(takeoff, changed, "TAKEOFF");
    Display heights("TAKEOFF REF          2/2");
    heights.put(1, 13, "EO ACCEL HT");
    heights.put(2, 18, "1000FT");
    changed = heights;
    changed.put(2, 18, "1200FT");
    compareDisplays(heights, changed, "TAKEOFF");

    Display thrust("THRUST LIM");
    thrust.put(1, 0, "SEL    OAT");
    thrust.put(2, 0, "65 C  14 C");
    thrust.put(4, 0, "<TO    <SEL><ARM>   CLB>");
    changed = thrust;
    changed.put(2, 6, "15 C");
    changed.put(2, 19, "97.1");
    compareDisplays(thrust, changed, "");
    changed.put(2, 0, "59");
    compareDisplays(thrust, changed, "THRUST LIM");
    changed = thrust;
    changed.put(4, 0, "<TO 1");
    compareDisplays(thrust, changed, "THRUST LIM");
    Display approach("APPROACH REF");
    approach.put(7, 14, "FLAP/SPEED");
    approach.put(8, 16, "30/135KT");
    changed = approach;
    changed.put(2, 0, "320.1");
    changed.put(4, 16, "25 140KT");
    compareDisplays(approach, changed, "");
    changed.put(8, 16, "25/140KT");
    compareDisplays(approach, changed, "APPROACH REF");
}

static void checkFixAndHold() {
    Display fix("FIX INFO             1/4");
    fix.put(1, 0, "FIX    BRG/DIS FR");
    fix.put(2, 0, "LACRE  111/29");
    fix.put(3, 0, "BRG/DIS  ETA   DTG   ALT");
    fix.put(4, 0, "130/24  2004Z");
    fix.put(6, 0, "   /30");
    auto changed = fix;
    changed.put(2, 7, "120/33");
    changed.put(4, 7, "2010Z   22  FL280");
    changed.put(6, 7, "2014Z");
    compareDisplays(fix, changed, "");
    changed.put(6, 4, "50");
    compareDisplays(fix, changed, "FIX INFO");
    changed = fix;
    changed.put(2, 0, "OTHER");
    compareDisplays(fix, changed, "FIX INFO");
    auto padded = fix;
    padded.put(4, 0, "130/ 24 2010Z");
    compareDisplays(fix, padded, "");
    padded.put(4, 0, "130/ 25 2010Z");
    compareDisplays(fix, padded, "FIX INFO");
    padded.put(4, 0, "130/   0922Z ");
    changed = padded;
    changed.put(4, 7, "1322Z");
    compareDisplays(padded, changed, "");

    Display hold("ACT RTE 1 HOLD       1/1");
    hold.put(1, 0, "FIX");
    hold.put(1, 13, "SPD/TGT ALT");
    hold.put(2, 0, "LACRE");
    hold.put(2, 15, "215/ 8000");
    hold.put(3, 17, "FIX ETA");
    hold.put(5, 0, "INBD CRS/DIR");
    hold.put(6, 0, "090/R");
    hold.put(5, 16, "EFC TIME");
    hold.put(6, 19, "1228Z");
    hold.put(7, 0, "LEG TIME");
    hold.put(8, 0, "1.0 MIN");
    hold.put(7, 14, "HOLD AVAIL");
    hold.put(9, 14, "BEST SPEED");
    changed = hold;
    changed.put(4, 19, "1210Z");
    changed.put(8, 19, "0+48");
    changed.put(10, 19, "221KT");
    compareDisplays(hold, changed, "");
    for (int pos : {48, 48 + 16, 144 + 4, 144 + 22, 192 + 2}) {
        changed = hold;
        changed.text[pos] = '9';
        compareDisplays(hold, changed, "HOLD");
    }

    Display special("MOD RTE 2 LEGS       1/4");
    special.put(2, 0, "(1000)");
    special.put(4, 0, "GLENN");
    changed = special;
    changed.put(2, 0, "(1500)");
    compareDisplays(special, changed, "LEGS FIXES");
    changed = special;
    changed.put(3, 0, "---ROUTE DISCONTINUITY--");
    compareDisplays(special, changed, "LEGS FIXES");
}

int main() {
    checkNavigation();
    checkPerformance();
    checkFixAndHold();
    Display legs("MOD RTE 1 LEGS      1/4");
    legs.put(2, 0, "LACRE");
    legs.put(2, 8, "<CTR>");
    legs.put(2, 14, "250/ 2500A");
    legs.put(4, 0, "VAMPS");
    legs.put(4, 14, "276/ 8000B");
    legs.put(4, 14, "276", 2);
    legs.put(6, 0, "GLENN");
    legs.put(6, 13, ".637/FL190", 2);
    legs.put(8, 0, "PARKS");
    legs.put(8, 11, "210/220A240B");
    auto before = legs.read();
    assert(before.fixes && before.fields && before.execPrompt());
    legs.put(1, 9, "15NM");
    legs.put(4, 14, "283", 2);
    legs.put(6, 13, ".765/FL250", 2);
    legs.put(10, 13, "1228Z");
    assert(before.compare(packet(legs.read())).empty() && before.execPrompt() == legs.read().execPrompt());
    legs.put(6, 13, "          ");
    assert(before.compare(legs.read()).empty());
    for (auto where : {2 * 24 + 14, 2 * 24 + 23, 4 * 24 + 20, 8 * 24 + 20}) {
        Display changed = legs;
        changed.text[where] = '1';
        assert(before.compare(packet(changed.read())) == "LEGS LIMITS");
        assert(before.execPrompt() != changed.read().execPrompt());
        assert(!changed.read(false).fields && before.compare(changed.read(false)).empty());
        changed.sizes[where] = 0;
        assert(!changed.read().fields);
    }
    legs.put(2, 0, "OTHER");
    assert(before.compare(packet(legs.read())) == "LEGS FIXES");

    Display rte("RTE 2             1/3");
    rte.put(1, 0, "ORIGIN");
    rte.put(1, 20, "DEST");
    rte.put(2, 0, "KJFK");
    rte.put(2, 20, "EGLL");
    rte.put(3, 0, "RUNWAY");
    rte.put(4, 0, "31L");
    rte.put(6, 0, "<REQUEST");
    auto inactive = rte.read();
    assert(inactive.uplink[2] == 3 && inactive.fields);
    rte.put(6, 0, "<LOAD   ");
    rte.put(4, 16, "EXAMPLE");
    assert(rte.read().uplink[2] == 4 && inactive.compare(packet(rte.read())).empty());
    for (int where : {2 * 24, 2 * 24 + 20, 4 * 24 + 2}) {
        Display changed = rte;
        changed.text[where] = 'X';
        assert(inactive.compare(packet(changed.read())) == "ROUTE");
        assert(inactive.execPrompt() != changed.read().execPrompt());
    }
    rte.put(0, 0, "ACT RTE 2");
    assert(rte.read().uplink[2] == 5 && inactive.compare(rte.read()) == "PAGE");
    assert(inactive.execPrompt() != rte.read().execPrompt());
    Display via("MOD RTE 1          2/3");
    via.put(1, 0, "VIA");
    via.put(1, 22, "TO");
    via.put(2, 0, "LACRE3.VAMPS");
    via.put(2, 19, "VAMPS");
    via.put(10, 0, "V336");
    via.put(10, 21, "EPH");
    auto segments = via.read();
    via.put(10, 0, "V337");
    assert(segments.compare(via.read()) == "ROUTE");
    via.put(10, 0, "V336");
    via.put(2, 19, "OTHER");
    assert(segments.compare(via.read()) == "ROUTE");

    Display perf("PERF INIT");
    perf.put(1, 0, "GR WT");
    perf.put(1, 17, "CRZ ALT");
    perf.put(2, 19, "FL350");
    perf.put(3, 0, "FUEL");
    perf.put(3, 14, "COST INDEX");
    perf.put(4, 22, "35");
    perf.put(5, 0, "ZFW");
    perf.put(6, 0, "221.3");
    perf.put(7, 0, "RESERVES");
    perf.put(8, 0, "12.5");
    auto perfInit = perf.read();
    perf.put(2, 0, "295.3");
    perf.put(4, 0, "72.3 CALC");
    assert(perfInit.compare(packet(perf.read())).empty() && perfInit.execPrompt() == perf.read().execPrompt());
    for (int where : {2 * 24 + 22, 4 * 24 + 22, 6 * 24 + 4, 8 * 24 + 3}) {
        Display changed = perf;
        changed.text[where] = '4';
        assert(perfInit.compare(packet(changed.read())) == "PERF INIT");
        assert(perfInit.execPrompt() != changed.read().execPrompt());
    }
    perf.put(13, 0, "FL380");
    assert(perfInit.compare(perf.read()) == "SCRATCHPAD" && perfInit.execPrompt() != perf.read().execPrompt());

    Display prog("PROGRESS");
    auto first = prog.read();
    prog.put(2, 10, "1208Z");
    assert(!prog.read().fields && first.compare(prog.read()).empty());
    assert(cduExecUnit("CDU L exec") == 0 && cduExecUnit("CDU R exec") == 1 && cduExecUnit("CDU B exec") == 2);
    assert(cduExecUnit("CDU C exec") < 0 && cduExecUnit("CDU L LK1") < 0 && cduExecUnit("CDU R legs") < 0);
    assert(!Display("").read().execPrompt());
    auto missing = before;
    {
        Display d("ACT RTE 1 LEGS  1/2");
        d.put(2, 0, "LACRE");
        d.put(4, 0, "AGNES");
        CduCheck::Sizes ink;
        ink.fill(1);
        auto read = [&] {
            auto c = d.read();
            c.readPrompts(d.text.data(), 14, 24, false, &d.sizes, &ink);
            return c;
        };
        assert(read().magenta == 6);
        std::fill_n(ink.begin() + 2 * 24, 5, 2);
        auto first = read();
        assert(first.magenta == 1 && first.execPrompt());
        std::fill_n(ink.begin() + 4 * 24, 5, 2);
        assert(!read().magenta); // ambiguous
        std::fill_n(ink.begin() + 2 * 24, 5, 1);
        auto next = read();
        assert(next.magenta == 2 && next.execPrompt() != first.execPrompt());
        assert(first.compare(packet(next)) == "LEGS MAGENTA");
        assert(first.compare(d.read()).empty()); // color missing on one side
        ink[4 * 24] = 0;
        assert(!read().magenta);
        Writer w;
        first.write(w);
        w.b.back() = char(7);
        bool bad = false;
        try { Reader r{w.b}; CduCheck::read(r); } catch (const std::exception &) { bad = true; }
        assert(bad);
    }
    missing.readPrompts(nullptr, 14, 24);
    assert(!missing.fields && !missing.execPrompt());
    missing = before;
    missing.readPrompts(legs.text.data(), 13, 24);
    assert(!missing.fields && !missing.execPrompt());
    missing = before;
    missing.power = 0;
    assert(!missing.execPrompt() && missing.compare(before) == "POWER");
    missing.power = unknown;
    assert(!missing.execPrompt() && missing.compare(before).empty());
    Display service("CABIN INTERPHONE");
    assert(service.read(true, true).uplink[0] & 0x80000000u);
    std::cout << "FF CDU IDENT, procedures, VNAV, TAKEOFF, THRUST, APPROACH, FIX and HOLD passed\n"
              << "FF CDU LEGS limits, predictions, RTE, PERF INIT, EXEC snapshots and prompt isolation passed\n";
}
