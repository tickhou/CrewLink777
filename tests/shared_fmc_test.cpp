#include "../src/session.hpp"
#include <cassert>
#include <deque>
#include <iostream>
#include <random>

using namespace crew;
using Shared = SharedFmc;
namespace {
constexpr uint32_t raw = 0x55667788u;
void deliver(Shared &dest, const Bytes &b, bool host, double t,
             const Shared::Page *p, uint32_t stamp = raw) {
    assert(!b.empty() && b.size() <= 57);
    Reader r{b};
    check(r.u8() == 17);
    dest.receive(r,host,t,p,stamp);
    r.end();
}
struct Pair {
    Shared cap, fo;
    Shared::Page page;
    int applied = 0;
    bool allowed = true;
    unsigned last = 999;
    uint32_t native = raw;
    Pair() {
        std::memcpy(page.symbols.data(),"  ACT RTE 1 LEGS",16);
        page.colors[47] = 2;
        cap.apply = [this](unsigned unit, unsigned key, uint32_t stamp) {
            assert(unit == unsigned(cap.selected()) && key < 64 && stamp == native);
            last = key;
            ++applied;
            return allowed;
        };
    }
    void toFo(double t, bool empty = true) {
        auto wire = cap.next(true,t,&page,native,empty);
        // The complete display checksum stays on the CAPT side.
        assert(wire.find(Bytes("\x88\x77\x66\x55",4)) == Bytes::npos);
        deliver(fo,wire,false,t+.005,&page);
    }
    void toCap(double t) {
        deliver(cap,fo.next(false,t,&page),true,t+.005,&page,native);
    }
    void pair(int unit = 1,double t = 0) {
        cap.select(unit);
        fo.select(unit);
        toFo(t);
        assert(!cap.paired(t+.01) && !fo.paired(t+.01));
        toCap(t+.01);
        assert(cap.paired(t+.02) && !fo.paired(t+.02));
        toFo(t+.02);
        assert(fo.ready(t+.03,&page) && fo.scratchEmpty(t+.03));
        assert(!cap.ready(t+.03,&page) && !cap.queue(5,t+.03,&page));
    }
    Bytes stroke(unsigned key = 6, double t = .04) {
        assert(fo.queue(key,t,&page));
        assert(fo.pending() && !fo.ready(t,&page) && !fo.queue(key,t,&page));
        auto b = fo.next(false,t+.01,&page);
        assert(fo.pending() && b.size() == 20);
        return b;
    }
};
template<class F> void invalid(F fn) {
    bool rejected = false;
    try { fn(); } catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
}
}
static void guardCases() {
    for (unsigned mode = 0; mode < 10; ++mode) {
        Session s;
        s.active=s.host=true;
        s.me=s.peer=s.profile=Identity{mode%2?"B77W":"B772","020618",12};
        s.motion.extra.parked=s.other.extra.parked=true;
        s.clock.last=5;
        FmcMirror fo;
        fo.select(1);
        s.mirror.select(1);
        auto packet=fo.next(false,4.81);
        Reader in{packet};
        assert(in.u8()==16);
        s.mirror.receive(in,true,4.82);
        string page(336,' ');
        page.replace(0,8,"PROGRESS");
        s.mirror.capture(1,4.83,page.data());
        s.mirror.capture(1,5.,page.data());
        assert(s.canStartKeys(5));
        s.motion.ground=false;
        assert(!s.canStartKeys(5));
        s.motion.ground=true;
        s.pilot.mode=1;
        assert(!s.canStartKeys(5));
        s.pilot.mode=0;
        s.startKeys(5.);
        assert(s.shared.selected()==1);
        SharedFmc other;
        other.select(1);
        deliver(other,s.shared.next(true,5.,s.mirror.view(5),raw,true),false,5.01,s.mirror.view(5));
        deliver(s.shared,other.next(false,5.02,s.mirror.view(5)),true,5.03,s.mirror.view(5));
        s.guardKeys(5.035);
        assert(s.pairedKeys);
        s.motion.ground=s.other.ground=false;
        s.motion.extra.parked=s.other.extra.parked=false;
        s.guardKeys(5.04);
        assert(s.shared.selected()==1 && s.pairedKeys && s.flying());
        invalid([&] { s.control(5.05); });
        s.remoteEntry=12;
        switch (mode) {
        case 0: s.pilot.mode=1; break;
        case 1: s.otherPilot.mode=2; break;
        case 2: s.motion.paused=true; break;
        case 3: s.other.paused=true; break;
        case 4: s.clock.last=4.; break;
        case 5: s.other.extra.consent=ExtraSystems::Tow; break;
        case 6: s.motion.extra.bp.flags=TugState::Running; break;
        case 7: s.pf.fo=true; break;
        case 8: s.mirror.select(0); break;
        case 9: s.peer.version="020613"; break;
        }
        s.guardKeys(5.07);
        assert(s.shared.selected()==-1 && !s.pairedKeys && !s.remoteEntry && !s.queueKey(1,5.07));
        if (mode==7) {
            s.control(5.08);
            assert(!s.pf.fo);
        }
    }
    std::cout << "Offline parked consent, airborne CAPT authority and 10 disarm conditions passed\n";
}

// One simulated hour per CDU. Both directions are FIFO, with independent
// delay, drift, duplicate key deliveries and invisible scratchpad changes.
// The stamp in this test queue is an assertion oracle, never a wire field.
static void soak() {
    using Page = SharedFmc::Page;
    struct Packet { double when; Bytes bytes; Page view; uint32_t stamp; };
    std::mt19937 engine(201618);
    for(unsigned unit=0;unit!=3;++unit) {
        SharedFmc host, guest;
        Page native, view;
        std::memcpy(native.symbols.data(),"  ACT RTE 1 LEGS",16);
        std::deque<Packet> toCap,toFo;
        uint32_t stamp=1, viewStamp=0, expected=0;
        unsigned count=0,sent=0,dupes=0,attempts=0;
        int wanted=-1;
        host.select(unit); guest.select(unit);
        host.apply=[&](unsigned u, unsigned k,uint32_t raw) {
            assert(u==unit && int(k)==wanted && raw==expected && raw==stamp);
            wanted=-1;
            ++count;
            return true;
        };
        const auto jitter=[&](){return .015+.001*(engine()%177);};
        for(int tick=0;tick<108000;++tick) {
            const double t=tick/30., tc=3000.+t*1.00004,tg=50.+t*.99995;
            // A visible edit every 247 ticks, a hidden one every 439.
            if (tick%247==5) { ++stamp; native.symbols[36]='A'+(stamp%26); }
            if (tick%439==13) ++stamp;
            while (!toCap.empty() && toCap.front().when<=t) {
                auto p=std::move(toCap.front()); toCap.pop_front();
                const unsigned copies = (p.bytes.size()==20 && (engine()%3==0)) ? 2:1;
                dupes+=copies-1;
                for(unsigned i=0;i<copies;++i) {
                    deliver(host,p.bytes,true,tc,&native,stamp);
                }
            }
            while (!toFo.empty() && toFo.front().when<=t) {
                auto p=std::move(toFo.front()); toFo.pop_front();
                view=p.view;
                viewStamp=p.stamp;
                deliver(guest,p.bytes,false,tg,&view);
            }
            if (t<3597 && guest.queue(sent%64,tg,&view)) {
                assert(guest.pending());
                wanted=int(sent%64); expected=viewStamp; ++sent;
            }
            if (auto msg=host.next(true,tc,&native,stamp,true);!msg.empty())
                toFo.push_back({t+jitter(),msg,native,stamp});
            if (auto msg=guest.next(false,tg,&view);!msg.empty()) {
                attempts+=msg.size()==20;
                toCap.push_back({t+jitter(),msg,{},0});
            }
        }
        std::cout<<"CDU "<<"LRC"[unit]<<" 3600s, queued "<<sent<<", authorized on CAPT "<<count
            <<", blocked "<<guest.rejected()<<", duplicate deliveries ignored "<<dupes<<std::endl;
        assert(count>3000 && attempts==sent && guest.accepted()==count && host.accepted()==count &&
            guest.rejected()>0 && guest.rejected()+count==sent && host.rejected()==guest.rejected() && !guest.pending());
    }
}

int main(int argc, char **argv) {
    if (argc==2 && string(argv[1])=="--soak") { soak(); return 0; }
    guardCases();
    for (int unit=0; unit<3; ++unit) {
        Pair p;
        assert(p.cap.next(true,0,nullptr).empty() && p.fo.next(false,0,nullptr).empty());
        p.pair(unit);
        assert(!p.fo.queue(64,.03,&p.page));
        // Keep typing long enough to cross multiple lease boundaries without
        // any additional heartbeat messages sent by this FO.
        for (unsigned key=0; key<64; ++key) {
            double t=.04+key*.20;
            auto b=p.stroke(key,t);
            assert(p.fo.next(false,t+.02,&p.page).empty());
            deliver(p.cap,b,true,t+.03,&p.page);
            deliver(p.cap,b,true,t+.035,&p.page);
            assert(p.applied==int(key+1) && p.cap.accepted()==key+1 && p.last==key);
            p.toFo(t+.04);
            assert(!p.fo.pending() && p.fo.lastAccepted()==int(key) && p.fo.accepted()==key+1);
            assert(!p.fo.ready(t+.05,&p.page) && p.cap.next(true,t+.10,&p.page,raw).empty());
            p.toFo(t+.16,false);
            assert(p.fo.ready(t+.18,&p.page) && !p.fo.scratchEmpty(t+.18));
        }
        assert(p.cap.rejected()==0 && p.fo.rejected()==0);
        auto old = p.stroke(8,13.);
        p.cap.select(-1);
        deliver(p.cap,old,true,13.03,&p.page);
        p.toFo(13.04);
        assert(p.applied==64 && p.fo.selected()==-1 && !p.fo.pending());
        p.cap.reset(); p.fo.reset();
        p.pair(unit,14.);
        deliver(p.cap,old,true,14.04,&p.page);
        assert(p.applied==64);
        auto next = p.stroke(15,14.06);
        deliver(p.cap,next,true,14.09,&p.page);
        assert(p.applied==65 && p.last==15); // reset retained callback
    }
    {
        Pair p;
        p.fo.select(2);
        p.toCap(0);
        assert(p.cap.peer(.1)==2 && !p.cap.paired(.1) && p.cap.next(true,.1,&p.page,raw).empty());
        p.cap.select(1);
        p.toFo(.1);
        p.toCap(.12);
        assert(!p.fo.paired(.14) && !p.cap.paired(.14));
        p.cap.select(2);
        p.toFo(.15);
        p.toCap(.17);
        p.toFo(.19);
        assert(p.fo.ready(.21,&p.page));
        p.fo.select(-1); p.toCap(.22);
        assert(!p.cap.paired(.24) && p.cap.selected()<0);
    }
    {
        Pair p; p.pair();
        auto b=p.stroke();
        for (size_t i=1;i<b.size();++i)
            invalid([&] { deliver(p.cap,b.substr(0,i),true,.06,&p.page); });
        invalid([&] { deliver(p.cap,b+"!",true,.06,&p.page); });
        invalid([&] { deliver(p.fo,b,false,.06,&p.page); });
        for (int pos : {1,2,19}) {
            auto bad=b;
            bad[pos]=char(255);
            invalid([&] { deliver(p.cap,bad,true,.06,&p.page); });
        }
        assert(p.applied==0);
        deliver(p.cap,b,true,.07,&p.page);
        assert(p.applied==1);
        auto ack = p.cap.next(true,.08,&p.page,raw);
        for (size_t i=1;i<ack.size();++i)
            invalid([&] { deliver(p.fo,ack.substr(0,i),false,.09,&p.page); });
        assert(p.fo.pending());
        deliver(p.fo,ack,false,.09,&p.page);
        deliver(p.fo,ack,false,.1,&p.page);
        assert(!p.fo.pending() && p.fo.accepted()==1);
        p.toFo(.21);
        auto second=p.stroke(12,.24);
        deliver(p.fo,ack,false,.28,&p.page);
        assert(p.fo.pending() && p.fo.accepted()==1);
        deliver(p.cap,second,true,.29,&p.page);
        p.toFo(.3);
        assert(p.applied==2 && p.fo.accepted()==2);
    }
    for (int mode=0;mode<10;++mode) {
        Pair p; p.pair();
        auto b=p.stroke();
        auto stamp=raw;
        auto current=&p.page;
        if (mode==0) p.page.symbols[30]='Z';
        if (mode==1) p.page.colors[30]=3;
        if (mode==2) p.page.sizes[30]=2;
        if (mode==3) p.page.effects[30]=2;
        if (mode==4) stamp=0;
        if (mode==5) ++stamp; // newly typed scratchpad unseen by FO
        if (mode==6) current=nullptr;
        if (mode==7) p.allowed=false;
        if (mode==8) p.cap.apply={};
        if (mode==9) {
            // Hidden data changed and reverted in between two sends.
            p.cap.next(true,.07,&p.page,raw+1,true);
            p.cap.next(true,.08,&p.page,raw,true);
        }
        deliver(p.cap,b,true,.09,current,stamp);
        p.toFo(.10);
        assert(p.applied==(mode==7 ? 1:0) && p.cap.rejected()==1 && p.fo.rejected()==1);
        assert(!p.fo.pending() && p.fo.lastAccepted()==-1 && p.fo.status(.12)=="Key blocked");
        p.toFo(.22);
        assert(p.fo.ready(.24,&p.page));
    }
    {
        Pair p; p.pair();
        auto b=p.stroke();
        deliver(p.cap,b,true,1.1,&p.page);
        assert(p.applied==0 && p.cap.rejected()==1);
        assert(!p.fo.ready(1.3,&p.page) && p.fo.pending());
        auto off=p.fo.next(false,1.6,&p.page);
        assert(!p.fo.pending() && p.fo.selected()<0 && !off.empty() &&
               p.fo.status(1.6).find("No ACK")!=string::npos);
        deliver(p.cap,off,true,1.61,&p.page);
        assert(!p.cap.paired(1.62));
    }
    {
        Pair p; p.pair();
        auto b=p.stroke();
        p.cap.select(-1);
        p.cap.select(1);
        deliver(p.cap,b,true,.06,&p.page);
        assert(!p.applied && !p.cap.paired(.06));
        p.toFo(.07);
        assert(p.fo.selected()<0);
    }
    {
        Pair p; p.pair();
        assert(!p.fo.ready(.04,nullptr));
        p.page.colors[2]=3;
        assert(!p.fo.queue(4,.04,&p.page));
        p.page.colors[2]=1;
        assert(p.fo.queue(4,.05,&p.page));
        p.page.symbols[27]='Z';
        auto update=p.fo.next(false,.06,&p.page);
        assert(!p.fo.pending() && p.fo.rejected()==1 && (update.empty() || update.size()==19));
        assert(!p.fo.paired(2.0));
    }
    {
        Pair p; p.pair();
        auto b=p.stroke();
        auto later=b;
        ++later[7]; // fresh request identifier using an already retired grant
        deliver(p.cap,b,true,.1,&p.page);
        deliver(p.cap,later,true,.11,&p.page);
        assert(p.applied==1 && p.cap.rejected()==1);
    }
    {
        Pair p; p.pair();
        const auto displayed=p.fo.grantId();
        p.native++;
        p.toFo(.30,false);
        assert(displayed && p.fo.grantId()!=displayed && !p.fo.scratchEmpty(.31));
    }
    for (auto delay : {std::pair<double,double>{.195,.195},{.17,.04},{.04,.17}}) {
        // Keep the two receiver clocks unrelated. Only an echo of a local
        // send timestamp can authorize a key across this simulated WAN.
        Pair p;
        p.cap.select(1); p.fo.select(1);
        std::deque<std::pair<double,Bytes>> capIn, foIn;
        unsigned sent=0;
        for(int i=0;i<500;++i) {
            const double t=.034*i, captainClock=t+2000, foClock=t+17;
            while (!capIn.empty() && capIn.front().first<=t) {
                deliver(p.cap,capIn.front().second,true,captainClock,&p.page);
                capIn.pop_front();
            }
            while (!foIn.empty() && foIn.front().first<=t) {
                deliver(p.fo,foIn.front().second,false,foClock,&p.page);
                foIn.pop_front();
            }
            if (sent<16 && p.fo.queue(sent,foClock,&p.page)) ++sent;
            auto a=p.cap.next(true,captainClock,&p.page,raw,true);
            auto b=p.fo.next(false,foClock,&p.page);
            if (!a.empty()) foIn.emplace_back(t+delay.first,a);
            if (!b.empty()) capIn.emplace_back(t+delay.second,b);
        }
        assert(sent==16 && p.applied==16 && p.fo.accepted()==16 && !p.fo.rejected() && !p.fo.pending());
    }
    std::cout<<"Shared FMC: explicit matching consent, all 64 keys, host-only raw stamp, ACK, debounce, expiry and replay guards passed\n";
}
