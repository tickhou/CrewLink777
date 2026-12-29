#include "../src/ff_fault_follow.hpp"
#include <cassert>
#include <iostream>
#include <vector>

using namespace crew;
using LinkUnderTest = FFFaultFollow;

struct Seat {
    LinkUnderTest link;
    Damage cap, fo;
    double t = 1;
    bool writable = true;
    std::vector<string> requests;
    Seat() {
        for (size_t i = 0; i < Damage::count; ++i) cap.mark(i,false);
        fo = cap;
    }
    void step(double dt = .2) {
        t += dt;
        link.sample(cap,fo,t,[this](size_t i){
            assert(i < Failures::count);
            requests.emplace_back(failureKeys[i]);
            return writable;
        });
    }
    void settle() { for (unsigned i=0; i<6; ++i) step(); }
};

int main() {
    // Consent and flags travel in the existing systems frame with or without
    // the general XP failure channel. Other option bits stay reserved.
    for (bool general : {false,true}) {
        ExtraSystems a, b;
        a.options = ExtraSystems::DamageFollow | ExtraSystems::ReverseCB;
        if (general) a.consent = ExtraSystems::Faults;
        a.damage.mark(1, true);
        a.damage.mark(2, false);
        Writer out;
        a.write(out);
        Reader in{out.b};
        b.read(in);
        assert(in.pos == out.b.size() && b.options == a.options && b.consent == a.consent);
        assert(b.damage.has(1) && b.damage.on(1) && b.damage.has(2) && !b.damage.on(2));
        a.options |= 32;
        Writer invalid;
        a.write(invalid);
        Reader bad{invalid.b};
        bool rejected = false;
        try { b.read(bad); } catch (const std::runtime_error &) { rejected = true; }
        assert(rejected);
    }
    for (size_t index = 0; index < Damage::count; ++index) {
        Seat s;
        s.settle();
        s.cap.mark(index,true);
        s.step();
        s.step();
        assert(s.requests.empty());
        s.settle();
        std::vector<string> expected;
        if (index == 0) expected = {"AOA"};
        if (index == 1) expected = {"cop_AOA"};
        if (index == 4) expected = {"g_oat","tat_2"};
        assert(s.requests == expected && s.link.writes == expected.size());
        s.cap.mark(index,false);
        s.settle();
        s.cap.mark(index,true);
        s.settle();
        assert(s.requests == expected);
    }
    for (unsigned i : {2u,3u}) {
        Seat s;
        s.cap.mark(i,true);
        s.settle();
        assert(s.requests.empty());
        s.cap.mark(5-i,true);
        s.settle();
        assert(s.requests == std::vector<string>{"ice_detect"});
    }
    {
        Seat s;
        s.cap.mark(0,true);
        s.settle();
        assert(s.requests.empty());
        s.cap.mark(1,true);
        s.step();
        for (unsigned i=0; i<10; ++i) s.step(0);
        s.step(.34);
        assert(s.requests.empty());
        s.step(.36);
        s.settle();
        assert(s.requests.empty()); // stale packet gap
    }
    {
        Seat s;
        s.settle();
        s.cap.mark(1,true);
        s.step();
        s.cap.mark(1,false);
        s.settle();
        s.cap.mark(1,true);
        s.step();
        s.cap = {};
        s.settle();
        s.cap.mark(1,true);
        s.settle();
        assert(s.requests.empty()); // transient then missing evidence
    }
    {
        Seat s;
        s.settle();
        s.cap.mark(1,true);
        s.step();
        s.fo.mark(1,true);
        s.settle();
        s.fo.mark(1,false);
        s.settle();
        assert(s.requests.empty()); // do not shadow an FO fault or repair
    }
    {
        Seat s;
        s.settle();
        s.cap.mark(0,true);
        s.cap.mark(1,true);
        s.cap.mark(4,true);
        s.settle();
        assert(s.requests.empty() && s.link.skipped == 4);
    }
    {
        Seat s;
        s.settle();
        s.writable = false;
        s.cap.mark(0,true);
        s.settle();
        s.writable = true;
        s.settle();
        assert(s.requests.size() == 1 && !s.link.writes && s.link.skipped == 1);
    }
    std::cout << "FF damage -> XP12 sensor effects / offline tests passed\n";
}
