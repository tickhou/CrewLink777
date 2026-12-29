#pragma once
#include "link.hpp"
namespace crew {
// Two local FF browser devices, never screen pixels, keys or a remote URL.
// A consumed gesture cannot travel back. Each seat arms for one minute.
struct EfbGesture {
    uint16_t serial = 0, x = 0, y = 0, endX = 0, endY = 0, ms = 0;
    static constexpr int scale = 10000, base = scale + 1, durationUnit = 4096, maxMs = 3000;
    // Up to two bends. Straight strokes retain their original representation.
    uint16_t bends = 0;
    std::array<uint16_t,4> via{};
    int duration() const { return ms + durationUnit * bends; }
    static int pack(int x,int y) { return x*base+y; }
    static bool unpack(int pair,uint16_t &x,uint16_t &y) {
        if(pair < 0 || pair >= base*base) return false;
        x=uint16_t(pair/base); y=uint16_t(pair%base);
        return true;
    }
    bool valid() const {
        return serial && serial < 1000 && x <= scale && y <= scale && endX <= scale &&
               endY <= scale && ms > 0 && ms <= maxMs && bends <= 2 &&
               std::all_of(via.begin(),via.begin()+2*bends,[](uint16_t n){return n<=scale;});
    }
    void write(Writer &w) const {
        w.u16(serial);
        if (serial) {
            check(valid());
            w.u16(x); w.u16(y); w.u16(endX); w.u16(endY); w.u16(uint16_t(duration()));
            // Quantize only the interior bends to fit both paths in a full record.
            for(int i=0;i<2*bends;++i) w.u8(uint8_t((via[i]*255+scale/2)/scale));
        }
    }
    static EfbGesture read(Reader &r) {
        EfbGesture g;
        g.serial = uint16_t(r.u16());
        if (g.serial) {
            g.x = uint16_t(r.u16()); g.y = uint16_t(r.u16());
            g.endX = uint16_t(r.u16()); g.endY = uint16_t(r.u16());
            auto encoded = r.u16();
            g.bends = uint16_t(encoded / durationUnit);
            g.ms = uint16_t(encoded % durationUnit);
            check(g.bends <= 2, "Invalid EFB path length");
            for(int i=0;i<2*g.bends;++i) g.via[i]=uint16_t((r.u8()*scale+127)/255);
            check(g.valid(), "Invalid EFB gesture");
        }
        return g;
    }
};
struct EfbFrame {
    uint32_t epoch = 0, peer = 0;
    unsigned connected = 0;
    std::array<EfbGesture,2> gestures{};
    std::array<uint16_t,2> seen{};
    static constexpr size_t maxBytes = 45;
    void write(Writer &w) const {
        w.u32(epoch);
        if (!epoch) return;
        w.u32(peer);
        w.u8(uint8_t(connected));
        for(size_t i=0;i<2;++i) {
            gestures[i].write(w);
            w.u16(seen[i]);
        }
    }
    static EfbFrame read(Reader &r) {
        EfbFrame f;
        f.epoch = r.u32();
        if (!f.epoch) return f;
        f.peer = r.u32();
        f.connected = r.u8();
        check(f.epoch <= INT32_MAX && f.peer <= INT32_MAX && f.connected < 4);
        for(size_t i=0;i<2;++i) {
            f.gestures[i] = EfbGesture::read(r);
            f.seen[i] = uint16_t(r.u16());
            check(f.seen[i] < 1000 && ((!f.gestures[i].serial && !f.seen[i]) ||
                                      (f.peer && (f.connected & (1u<<i)))));
        }
        return f;
    }
};
struct EfbTouch {
    using Row = std::array<int,12>;
    struct Side {
        EfbGesture outgoing{}, incoming{};
        int client=0;
        bool extended=false;
        uint16_t sent=0, received=0, ack=0, peerAck=0;
        double heartbeat=-10, queued=-10, arrived=-10;
        bool present(double t) const { return client && t>=heartbeat && t-heartbeat<1.2; }
    };
    std::array<Side,2> side{};
    uint32_t epoch=0, peer=0;
    int port=0;
    double until=0;
    unsigned peerMask=0;
    bool enabled(double t) const { return epoch && t < until; }
    void reset(){ *this = {}; }
    void arm(int localPort, double t) {
        check(localPort >= 1027 && localPort <= 65535, "Check local EFB port");
        auto bytes = randomBytes(4);
        uint32_t id=0;
        std::memcpy(&id, bytes.data(), 4);
        reset();
        epoch = (id & 0x7fffffffu) | 1u;
        port = localPort;
        until=t+60;
    }
    // Local API: magic, port, local epoch, confirmed peer epoch, owner,
    // received serial, start X/Y, end X/Y, duration and last remote dispatch.
    // PATCH action 5 negotiates v14 instead of 1. Readback [11] then includes
    // 1,000,000 + sent*1000 + peerAck. Gesture PATCH [11] requires sent+1 so
    // delayed/duplicate writes cannot generate a second press. A successful
    // HTTP PATCH alone does not imply that XP accepted the command.
    // Curved paths pack XY pairs in [6..9]: start, end, bend 1, bend 2.
    // [10] is duration + 4096*bendCount. Dispatch (3) and stop (4) unchanged.
    Row get(unsigned i,double t) const {
        if(i>=2 || !enabled(t)) return {};
        const auto &a=side[i];
        bool both=a.present(t) && (peerMask & (1u<<i));
        EfbGesture g{};
        if(both && t-a.arrived<.65) g=a.incoming;
        int status = a.extended && a.present(t) ? 1000000+1000*a.sent+a.peerAck : a.peerAck;
        if(g.bends)
            return {77712,port,int(epoch),int(peer),a.client,g.serial,
                    g.pack(g.x,g.y),g.pack(g.endX,g.endY),g.pack(g.via[0],g.via[1]),
                    g.pack(g.via[2],g.via[3]),g.duration(),status};
        return {77712,port,int(epoch),both?int(peer):0,a.present(t)?a.client:0,
                g.serial,g.x,g.y,g.endX,g.endY,g.ms,status};
    }
    bool set(unsigned i,const Row &v,double t) {
        if(i>=2 || !enabled(t) || v[0]!=77712 || v[1]!=port || v[2]!=int(epoch) || v[4]<=0)
            return false;
        auto &a=side[i];
        if(a.present(t) && v[4]!=a.client) return false;
        if(v[5]==1 || v[5]==5) {
            if(a.present(t) && a.extended!=(v[5]==5)) return false;
            if(!a.present(t)) { a.incoming={}; a.outgoing={}; a.extended=v[5]==5; }
            a.heartbeat=t; a.client=v[4];
            return true;
        }
        if(!a.present(t) || v[4]!=a.client) return false;
        if(v[5]==4) { a.client=0; a.incoming={}; a.outgoing={}; return true; }
        if(!peer || v[3]!=int(peer) || !(peerMask & (1u<<i))) return false;
        if(v[5]==3 && a.incoming.serial && v[11]==a.incoming.serial && t-a.arrived<.65) {
            a.ack=a.incoming.serial;
            a.incoming={};
            return true;
        }
        if(v[5]!=2 || t-a.queued<.16 || t-a.arrived<.16 || a.sent>=999 ||
           (a.outgoing.serial && t-a.queued<.25) || (a.incoming.serial && t-a.arrived<.65) ||
           (a.extended && v[11]!=a.sent+1) || v[10]<1 || v[10]>=3*EfbGesture::durationUnit)
            return false;
        EfbGesture g;
        g.serial=a.sent+1;
        g.ms=uint16_t(v[10]%g.durationUnit);
        g.bends=uint16_t(v[10]/g.durationUnit);
        if(g.bends) {
            if(!a.extended || !g.unpack(v[6],g.x,g.y) || !g.unpack(v[7],g.endX,g.endY) ||
               !g.unpack(v[8],g.via[0],g.via[1]) || !g.unpack(v[9],g.via[2],g.via[3]) ||
               (g.bends==1 && v[9])) return false;
        } else {
            for(int j=6;j<10;j++) if(v[j]<0 || v[j]>g.scale) return false;
            g.x=uint16_t(v[6]); g.y=uint16_t(v[7]);
            g.endX=uint16_t(v[8]); g.endY=uint16_t(v[9]);
        }
        if(!g.valid()) return false;
        a.outgoing=g;
        a.sent=g.serial;
        a.queued=t;
        return true;
    }
    EfbFrame outgoing(double t) {
        EfbFrame f;
        if(!enabled(t)) { reset(); return f; }
        f.epoch=epoch; f.peer=peer;
        for(unsigned i=0;i<2;i++) {
            auto &a=side[i];
            if(a.present(t)) f.connected |= 1u<<i;
            if(!a.present(t) || !(peerMask & (1u<<i))) {
                a.outgoing={}; a.incoming={}; continue;
            }
            // Repeat only inside the original freshness window. The receiver
            // deduplicates by serial before exposing a gesture to the browser.
            if(t-a.queued>=.25) a.outgoing={};
            f.gestures[i]=a.outgoing;
            f.seen[i]=a.ack;
        }
        return f;
    }
    void receive(const EfbFrame &f,double t) {
        if(!enabled(t)) { reset(); return; }
        if(peer!=f.epoch) {
            for(auto &a:side) {
                a.outgoing={}; a.incoming={}; a.ack=a.peerAck=a.received=0;
            }
        }
        peer=f.epoch;
        peerMask=f.peer==epoch ? f.connected : 0;
        for(unsigned i=0;i<2;i++) {
            auto &a=side[i];
            auto g=f.gestures[i];
            if(!(peerMask & (1u<<i)) || !a.present(t)) {
                a.incoming={}; a.outgoing={};
                a.received=std::max(a.received,g.serial);
                continue;
            }
            if(f.seen[i] && f.seen[i]<=a.sent) {
                a.peerAck=std::max(a.peerAck,f.seen[i]);
                if(a.outgoing.serial==a.peerAck) a.outgoing={};
            }
            if(g.serial<=a.received) continue;
            a.received=g.serial;
            if(!g.valid() || (g.bends && !a.extended) || t-a.arrived<.15 ||
               t-a.queued<.15 || (a.incoming.serial && t-a.arrived<.65)) continue;
            a.incoming=g; a.arrived=t;
        }
    }
};
} // namespace crew
