#pragma once
#include "link.hpp"
#include <functional>
namespace crew {
// Session-scoped arbitration of locally bound, momentary PTT keys.
// A packet cannot key a station unless that pilot is holding their own key.
struct RadioFrame {
    unsigned generation = 0, owner = 0, token = 0;
    bool keyed = false;
    void write(Writer &w) const {
        w.u32(generation);
        w.u8(uint8_t(owner));
        w.u32(token);
        w.u8(keyed);
    }
    static RadioFrame read(Reader &r) {
        RadioFrame p{r.u32(), r.u8(), r.u32(), false};
        auto value = r.u8();
        check(p.owner <= 2 && value <= 1, "Bad PTT header");
        p.keyed = value;
        return p;
    }
};
struct Radio {
    enum { Free = 0, Captain = 1, Officer = 2 };
    unsigned generation = 0, owner = Free, serial = 0, decision = 0, waitFor = 0;
    bool held = false, priority = false, inhibit = false, keyed = false, remoteKeyed = false;
    double began = 0;
    std::function<void(bool)> output;
    void transmit(bool on) {
        if (on == keyed)
            return;
        keyed = on;
        if (output)
            output(on);
    }
    void grant(unsigned next) {
        if (owner != next) {
            // Revoke a remote grant before enabling the Captain. Waiting
            // persists even when the priority key is tapped twice quickly.
            if (owner == Officer)
                waitFor = generation + 1;
            owner = next;
            generation++;
        }
    }
    void cancel(bool host) {
        transmit(false);
        held = priority = inhibit = false;
        if (host && owner == Captain)
            grant(Free);
    }
    void reset() {
        transmit(false);
        auto callback = std::move(output);
        *this = Radio{};
        output = std::move(callback);
    }
    void button(bool host, bool overrideKey, bool pressed, double t) {
        if (overrideKey && !host)
            return;
        if (!pressed) {
            if (held && priority == overrideKey)
                cancel(host);
            return;
        }
        if (held && (!overrideKey || priority))
            return;
        held = true;
        priority = overrideKey;
        began = t;
        inhibit = false;
        // Respect the busy state at key-down. A release can cross an FO
        // request in flight, or a priority tap can still be awaiting release.
        if (!priority && (remoteKeyed || owner == (host ? Officer : Captain))) {
            inhibit = true;
            return;
        }
        if (!host) {
            serial++;
            return;
        }
        grant(Captain);
        transmit(!waitFor && !remoteKeyed);
    }
    RadioFrame frame(bool host) const {
        return {generation, owner, host ? decision : (held && !inhibit ? serial : 0), keyed};
    }
    void tick(bool host, bool fresh, double t) {
        if (!fresh || (held && t - began >= 45))
            cancel(host);
    }
    void receive(bool host, const RadioFrame &peer, bool fresh) {
        remoteKeyed = peer.keyed;
        if (!fresh) {
            cancel(host);
            return;
        }
        if (host) {
            check(peer.generation <= generation, "PTT ack out of range");
            if (waitFor && peer.generation >= waitFor && !peer.keyed)
                waitFor = 0;
            if (owner == Officer && (peer.token == 0 || peer.token != decision)) {
                // A released FO key is itself an acknowledgement.
                grant(Free);
                if (!peer.keyed)
                    waitFor = 0;
            }
            if (peer.token > decision) {
                decision = peer.token;
                if (owner == Free && !waitFor)
                    grant(Officer);
            }
            if (owner == Captain && held && !inhibit && !waitFor && !remoteKeyed)
                transmit(true);
        } else {
            check(peer.generation >= generation, "Old PTT grant");
            generation = peer.generation;
            owner = peer.owner;
            if (held && peer.token == serial && (peer.owner != Officer || peer.keyed))
                inhibit = true;
            transmit(held && !inhibit && peer.token == serial && owner == Officer && !remoteKeyed);
        }
    }
    string label(bool host) const {
        if (keyed)
            return priority ? "CAPT PRIORITY / PTT" : "LOCAL PTT";
        if (inhibit)
            return "BUSY / release and press again";
        if (held)
            return priority ? "PRIORITY / wait for FO release" : "REQUEST / wait for PTT";
        if (remoteKeyed)
            return host ? "FO PTT" : "CAPT PTT";
        return "PTT ready";
    }
};
} // namespace crew
