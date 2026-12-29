#pragma once
#include "link.hpp"
namespace crew {
// Simulator selectors and xPilot feedback only. No audio is captured, played
// or forwarded. An RX indication cannot identify a speaker.
struct VoiceCheck {
    struct State {
        enum Bits : unsigned { Key=1, Rx1=2, Rx2=4, Listen1=8, Listen2=16, Power1=32, Power2=64 };
        uint8_t known=0, on=0, tx=0;
        uint32_t freq=0, turn=0, heard=0;
        bool has(unsigned bit) const {return (known & bit) != 0;}
        bool test(unsigned bit) const {return (on & bit) != 0;}
        void observe(unsigned bit,double v) {
            if(v!=0 && v!=1) return;
            known |= bit;
            if(v==1) on |= bit;
            else on &= ~bit;
        }
        string label(unsigned bit) const { return !has(bit) ? "--" : test(bit) ? "ON" : "off"; }
        string selector() const {
            if(!tx) return "--";
            auto f=std::to_string(freq);
            return "COM"+std::to_string(tx)+(freq ? "  "+f.substr(0,3)+"."+f.substr(3) : "  --");
        }
        void write(Writer &w) const {
            w.u8(known);w.u8(on);w.u8(tx);w.u32(freq);w.u32(turn);w.u32(heard);
        }
        static State read(Reader &r) {
            State v;
            v.known=uint8_t(r.u8()); v.on=uint8_t(r.u8());v.tx=uint8_t(r.u8());
            v.freq=r.u32();v.turn=r.u32();v.heard=r.u32();
            check(v.known<128 && !(v.on & ~v.known) && v.tx<=2 &&
                  (!v.freq || (v.tx && v.freq>=118000 && v.freq<=136995)),
                  "Invalid crew radio status");
            return v;
        }
    };
    State mine,other;
    double heardUntil=0, mismatchSince=-1;
    bool mismatch=false;
    void reset(){*this={};}
    void observe(State next,bool crewKeyed,bool online,double t) {
        if(!online) {reset(); return;}
        next.turn=mine.turn;
        next.heard=mine.heard;
        if(next.test(State::Key) && !mine.test(State::Key)) {
            next.turn = next.turn==UINT32_MAX ? 1 : next.turn+1;
        }
        mine=next;
        if(!mine.has(State::Key) || mine.test(State::Key)==crewKeyed) {
            mismatchSince=-1; mismatch=false;
        } else {
            if(mismatchSince<0) mismatchSince=t;
            mismatch=t-mismatchSince>=.35;
        }
    }
    void receive(State v,bool online,double t) {
        if(!online){reset();return;}
        if(v.heard!=mine.turn || !mine.has(State::Key) || mine.test(State::Key)) v.heard=0;
        if(v.turn!=other.turn) heardUntil=0;
        other=v;
        if(v.turn && v.test(State::Key)) heardUntil=t+20;
    }
    bool canConfirm(double t) const {
        return other.turn && other.turn!=mine.heard && t<heardUntil && other.has(State::Key) && !other.test(State::Key);
    }
    void confirm(double t) { if(canConfirm(t)) mine.heard=other.turn; }
    string status() const {
        if(mismatch) return "Check direct xPilot PTT and local button bindings";
        if(!mine.has(State::Key) || !other.has(State::Key)) return "xPilot PTT feedback unavailable";
        if(mine.freq && other.freq && mine.freq!=other.freq) return "Different TX frequencies / verify intended COM";
        if(!mine.tx || !other.tx) return "Verify radio selectors in xPilot";
        unsigned power=mine.tx==1?State::Power1:State::Power2;
        if(mine.has(power) && !mine.test(power)) return "Check local radio power";
        return "Confirm only speech you actually heard through xPilot";
    }
};
} // namespace crew
