#pragma once
#include "link.hpp"
#include <array>

namespace crew {
// Fixed cockpit order. No peer-supplied path, command or arbitrary timer.
struct EngineFault {
    const char *title;
    const char *xp;
    const char *ff[2];
};
inline constexpr EngineFault engineFaults[] = {
    {"Power loss", "engfai", {"Left engine severe damage", "Right engine severe damage"}},
    {"Flameout", "engfla", {"Left engine flame out", "Right engine flameout"}},
    {"Fire", "engfir", {"Left engine fire", "Right engine fire"}},
    {"Separation", "engsep", {"Left engine separation", "Right engine separation"}},
    {"Seizure", "seize_", {"Left engine seizure", "Right engine seizure"}},
    {"Stall", "comsta", {"Left engine single surge", "Right engine single surge"}}
};
inline constexpr unsigned engineSlots = 2 * std::size(engineFaults);
inline constexpr unsigned engineMinutes[] = {5,10,15,30,60};
inline string engineLabel(unsigned slot, bool ff = false) {
    check(slot < engineSlots);
    return ff ? engineFaults[slot/2].ff[slot%2] :
                string(slot%2 ? "R " : "L ") + engineFaults[slot/2].title;
}
struct EnginePlan {
    uint8_t event = 0, minutes = 0; // 0 = normal timer share. Other events are one-based.
    bool active() const { return event != 0; }
    bool valid() const {
        if (!active()) return minutes == 0;
        return event <= engineSlots && std::find(std::begin(engineMinutes),std::end(engineMinutes),minutes)
                                         != std::end(engineMinutes);
    }
    bool operator==(const EnginePlan &b) const {return event == b.event && minutes == b.minutes;}
    uint64_t time() const {
        check(active() && valid(), "Invalid FF engine exercise");
        return uint64_t(minutes)*60000000u;
    }
    string label() const {
        check(active() && valid());
        return engineLabel(event-1,true) + " / " + std::to_string(minutes) + " min";
    }
};
// Twelve public XP failure flags. Structural FF separation and corroborated
// loss of combustion have independent source bits. Never write an FF animation.
struct EngineFrame {
    bool armed = false;
    uint16_t known = 0, failed = 0, applied = 0;
    uint8_t sepKnown = 0, separated = 0, lossKnown = 0, lost = 0;
    uint8_t runningKnown = 0, running = 0;
    uint8_t fireKnown = 0, fire = 0;
    static constexpr size_t bytes = 15;
    static constexpr uint16_t side(unsigned n) { return uint16_t(0x555u << n); }
    static constexpr uint16_t bit(unsigned n) {return uint16_t(1u<<n);}
    bool valid() const {
        return !(known >> engineSlots) && !(failed & ~known) && !(applied & ~failed) &&
               sepKnown < 4 && !(separated & ~sepKnown) && lossKnown < 4 && !(lost & ~lossKnown) &&
               runningKnown < 4 && !(running & ~runningKnown) &&
               fireKnown < 4 && !(fire & ~fireKnown) && !(lost & ~runningKnown) && !(lost & running) &&
               (armed || !(known || sepKnown || lossKnown || runningKnown || fireKnown));
    }
    void write(Writer &w) const {
        check(valid(), "Invalid local engine indicators");
        w.u8(armed); w.u16(known); w.u16(failed); w.u16(applied);
        w.u8(sepKnown); w.u8(separated); w.u8(lossKnown); w.u8(lost);
        w.u8(runningKnown); w.u8(running);
        w.u8(fireKnown); w.u8(fire);
    }
    void read(Reader &r) {
        auto enabled = r.u8();
        armed = enabled != 0;
        known = uint16_t(r.u16()); failed = uint16_t(r.u16()); applied = uint16_t(r.u16());
        sepKnown = uint8_t(r.u8()); separated = uint8_t(r.u8());
        lossKnown = uint8_t(r.u8()); lost = uint8_t(r.u8());
        runningKnown = uint8_t(r.u8()); running = uint8_t(r.u8());
        fireKnown = uint8_t(r.u8()); fire = uint8_t(r.u8());
        check(enabled < 2 && valid(),"Invalid engine indicators");
    }
    string status(unsigned n) const {
        if (!armed) return "Off";
        auto m = bit(n);
        if (separated & m) return "FF separated";
        for(unsigned k = n; k < engineSlots; k+=2)
            if (failed & bit(k))
                return string(applied & bit(k) ? "XP linked " : "XP ") + engineFaults[k/2].title;
        if (fire & m) return "Fire detected";
        if (lost & m) return "Power lost";
        if (runningKnown & m) return running & m ? "Running" : "Stopped";
        return (known & side(n)) ? "No XP event" : "Unavailable";
    }
};
} // namespace crew
