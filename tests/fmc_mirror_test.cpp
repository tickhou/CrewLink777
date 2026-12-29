#include "../src/fmc_mirror.hpp"
#include <cassert>
#include <iostream>

using namespace crew;
using Mirror = FmcMirror;
struct Screen {
    std::array<char, Mirror::cells> text;
    std::array<int, Mirror::cells> colors{}, sizes{}, effects{};
    Screen(const string &title) {
        text.fill(' ');
        put(0, 0, title);
        put(13, 0, "PRIVATE SCRATCHPAD");
        colors.fill(1);
        sizes.fill(1);
    }
    void put(unsigned row, unsigned col, const string &s) {
        assert(row < 14 && col + s.size() <= 24);
        std::copy(s.begin(), s.end(), text.begin() + row * 24 + col);
    }
    void capture(Mirror &cap, double t) const {
        cap.capture(unsigned(cap.selected()), t, text.data(), colors.data(), sizes.data(), effects.data());
    }
};
static void inject(Mirror &m, const Bytes &b, bool host, double t) {
    Reader r{b};
    assert(b.size() <= 631 && r.u8() == 16);
    m.receive(r, host, t);
    r.end();
}
static void reject(Mirror &m, const Bytes &b, bool host) {
    try {
        inject(m, b, host, .35);
        assert(false);
    } catch (const std::runtime_error &) {
    }
}
static void paired(Mirror &cap, Mirror &fo, int unit) {
    cap.select(unit);
    fo.select(unit);
    inject(fo, cap.next(true, 0), false, 0);
    inject(cap, fo.next(false, 0), true, 0);
    assert(cap.wants(unsigned(unit), 0) && fo.peer(0) == unit);
    assert(!cap.wants((unit + 1) % 3, 0));
}
static Bytes display(Mirror &cap, Mirror &fo, Screen s, int unit) {
    paired(cap, fo, unit);
    s.capture(cap, .01);
    assert(!cap.view(.01));
    s.capture(cap, .22);
    Bytes frame = cap.next(true, .22);
    if (frame.empty())
        return {};
    assert(frame.size() == 631 && frame.find("PRIVATE") == string::npos);
    inject(fo, frame, false, .25);
    assert(fo.view(.25) && *cap.view(.25) == *fo.view(.25));
    return frame;
}
int main() {
    Screen legs("ACT RTE 1 LEGS     1/12");
    legs.put(2, 0, "LACRE");
    legs.put(2, 14, "272/ 15500");
    legs.colors[48] = 2;
    legs.sizes[62] = 2;
    legs.effects[49] = 1;
    legs.effects[50] = 2;
    legs.colors[51] = 8;
    legs.sizes[51] = -1;
    legs.effects[51] = 3;
    legs.text[53] = '\0';
    legs.text[54] = char(0xfe);
    legs.colors.back() = 6;
    Mirror cap, fo;
    assert(cap.next(true, 0).empty() && fo.next(false, 0).empty());
    fo.select(1);
    inject(cap, fo.next(false, 0), true, 0);
    assert(!cap.wants(1, .01) && cap.next(true, .3).empty());
    cap.select(2);
    assert(!cap.wants(2, .04));
    inject(fo, cap.next(true, .05), false, .06);
    assert(!fo.view(.06) && fo.peer(.06) == 2);
    cap.reset();
    fo.reset();

    Bytes good = display(cap, fo, legs, 1);
    assert(good.find("272/ 15500") != string::npos);
    auto &p = *fo.view(.25);
    assert(p.colors[48] == 2 && p.sizes[62] == 2 && p.effects[49] == 1 && p.effects[50] == 2);
    assert(p.colors[51] == 1 && p.sizes[51] == 1 && p.effects[51] == 0);
    assert(p.symbols[53] == ' ' && p.symbols[54] == '?');
    for (unsigned i = Mirror::visible; i < Mirror::cells; ++i)
        assert(p.symbols[i] == ' ' && p.colors[i] == 1);
    reject(cap, good, true);
    reject(fo, fo.next(false, .51), false);
    for (unsigned n = 1; n < good.size(); ++n)
        reject(fo, good.substr(0, n), false);
    for (auto pos : {1, 2, 7, 319, 630}) {
        Bytes bad = good;
        bad[pos] = char(255);
        reject(fo, bad, false);
    }
    for (int attr : {0, 7, 49}) {
        Bytes bad = good;
        bad[319] = char(attr);
        reject(fo, bad, false);
    }
    Bytes bad = good;
    bad.replace(7, 24, "ACARS                   ");
    reject(fo, bad, false);
    assert(fo.view(.35) && fo.view(.35)->symbols[48] == 'L');
    assert(fo.differences(.35) == -1);
    fo.compare(1, .35, legs.text.data());
    assert(fo.differences(.35) == 0);
    auto own = legs;
    own.put(13, 0, "DIFFERENT SCRATCHPAD");
    fo.compare(1, .36, own.text.data());
    assert(fo.differences(.36) == 0);
    own.put(2, 14, "276");
    own.put(12, 0, "MOD");
    fo.compare(1, .37, own.text.data());
    assert(fo.differences(.37) == ((1 << 2) | (1 << 12)));
    fo.compare(1, .38, Screen("ACT RTE 1 LEGS     2/12").text.data());
    assert(fo.differences(.38) == -1);
    own.put(4, 0, "PASSWORD");
    fo.compare(1, .39, own.text.data());
    assert(fo.differences(.39) == -1);
    fo.compare(1, .40, legs.text.data());
    assert(fo.differences(.40) == 0);
    fo.compare(1, .41, nullptr);
    assert(fo.differences(.41) == -1);
    fo.compare(1, .42, legs.text.data());
    assert(fo.differences(.42) == 0);
    assert(cap.next(true, .31).empty());
    legs.put(2, 14, "275");
    legs.capture(cap, .32);
    assert(cap.next(true, .32).empty());
    inject(fo, cap.next(true, .43), false, .44);
    assert(fo.view(.44)->symbols[64] == '5');
    assert(fo.differences(.44) == -1);
    cap.capture(1, .45, nullptr);
    inject(fo, cap.next(true, .45), false, .46);
    assert(!fo.view(.46));

    // A delayed frame cannot reopen a closed or reselected display.
    fo.select(-1);
    fo.select(1);
    inject(fo, good, false, .60);
    assert(!fo.view(.60));
    fo.reset();
    fo.select(1);
    fo.next(false, .61);
    inject(fo, good, false, .62);
    assert(!fo.view(.62));
    assert(cap.peer(1.7) == -1 && !cap.wants(1, 1.7));

    for (auto title : {"MOD RTE 2 LEGS    1 / 2", "RTE 1 LEGS", "LEGS", "ACT ECON CLB   1/3",
                       "ACT ECON CRZ       2/3", "MOD 270KT DES       3/3", "ACT .840 CRZ",
                       "ACT 310/.840 CLB", "VNAV", "PERF INIT", "PROG", "PROGRESS   1/4", "TAKEOFF REF",
                       "THRUST LIM", "APPROACH REF", "FIX INFO", "ACT RTE 1 HOLD", "MOD KJFK DEPARTURES",
                       "EGLL ARRIVALS", "DEP/ARR INDEX", "TAKEOFF", "CLB", "CRZ", "DES",
                       "INIT/REF INDEX", "ACT RTE 2 DATA   3/5", "NAV RAD", "DES FORECAST"}) {
        Mirror c, f;
        Screen screen(title);
        screen.put(2, 8, "1208Z");
        assert(display(c, f, screen, 2).find("1208Z") != string::npos);
        assert(!c.view(.70));
        assert(!f.view(1.7));
    }
    for (auto title : {"ATC", "ACARS", "MESSAGE", "CABIN INTERPHONE", "COMM", "LEGSMESSAGE",
                       "SECRET CLB", "LOGON", "ACT RTE 3 LEGS", "RTE 1 REQUEST", "MENU", "", "IDENT"}) {
        Mirror c, f;
        assert(display(c, f, Screen(title), 0).empty());
    }
    for (auto body : {"PASSWORD", "PASS CODE", "USERNAME", "name@example.com", "ACARS", "ACCOUNT",
                      "MESSAGE", "USER ID", "CPDLC", "LOGON", "CO ROUTE", "FLT NO"}) {
        Mirror c, f;
        Screen s("PROGRESS");
        s.put(6, 0, body);
        assert(display(c, f, s, 1).empty());
    }
    {
        Mirror c, f;
        Screen route("ACT RTE 1            1/3");
        route.put(1, 0, "ORIGIN");
        route.put(1, 20, "DEST");
        route.put(2, 0, "KJFK");
        route.put(2, 20, "EGLL");
        route.put(3, 0, "RUNWAY");
        route.put(3, 18, "FLT NO");
        route.put(4, 0, "31L");
        route.put(4, 16, "SECRET1");
        route.put(6, 10, "SECRET2");
        Bytes b = display(c, f, route, 0);
        assert(b.find("KJFK") != string::npos && b.find("EGLL") != string::npos &&
               b.find("31L") != string::npos && b.find("SECRET") == string::npos);
        route.put(4, 16, "SOMEONE");
        route.put(6, 10, "PRIVATE");
        f.compare(0, .26, route.text.data());
        assert(f.differences(.27) == 0);
        Screen via("MOD RTE 2            2/3");
        via.put(1, 0, "VIA");
        via.put(1, 22, "TO");
        via.put(2, 0, "LACRE3.VAMPS");
        via.capture(c, .33);
        inject(f, c.next(true, .33), false, .34);
        assert(!f.view(.34));
        via.capture(c, .55);
        inject(f, c.next(true, .55), false, .56);
        assert(f.view(.56)->symbols[48] == 'L');
        c.select(-1);
        inject(f, c.next(true, .57), false, .58);
        assert(!f.view(.58) && f.peer(.58) == -1);
    }
    {
        Mirror c, f;
        auto delayed = display(c, f, legs, 1);
        f.compare(1, .45, legs.text.data());
        legs.capture(c, .6);
        inject(f, c.next(true, .75), false, .76);
        assert(f.differences(.76) == 0);
        assert(f.view(.92) && f.differences(.92) == -1);
        inject(f, delayed, false, 2);
        assert(!f.view(2));
        f.select(-1);
        inject(c, f.next(false, 2), true, 2);
        assert(!c.wants(1, 2));
    }
    std::cout << "FF FMC display: two-seat consent, L/R/C, planning pages, privacy, timing and framing passed\n";
}
