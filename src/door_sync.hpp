#pragma once
// Included in sim.hpp after the SDK adapter. FF custom door animations are
// independent feedback, never targets. Only use XP12's explicit open/close
// commands for the corresponding simulator slot on matching airframes.
namespace crew {
struct DoorSync {
    Ref request;
    std::array<XPLMCommandRef, 20> open{}, close{};
    Signals<20> prior;
    bool baseline = false;
    unsigned pending = 20;
    bool target = false;
    double until = 0;
    string message;
    void bind(const Identity &plane) {
        *this = {};
        if (!plane.ff() || plane.xp != 12)
            return;
        request = Ref("sim/cockpit2/switches/door_open");
        if (!(request.type & xplmType_IntArray))
            return;
        for (unsigned i = 0; i < open.size(); ++i) {
            auto cmd = "sim/flight_controls/door_";
            auto number = std::to_string(i + 1);
            open[i] = XPLMFindCommand((cmd + string("open_") + number).c_str());
            close[i] = XPLMFindCommand((cmd + string("close_") + number).c_str());
        }
    }
    void read(ExtraSystems &e) const {
        if (!(request.type & xplmType_IntArray))
            return;
        int values[20]{};
        int n = XPLMGetDatavi(request.h, values, 0, 20);
        if (n <= 0 || n > 20)
            return;
        for (int i = 0; i < n; ++i) {
            if (values[i] != 0 && values[i] != 1)
                continue;
            e.xpDoors.mark(i, values[i] == 1);
            if (open[i] && close[i] && open[i] != close[i])
                e.doorCommands |= 1u << i;
        }
    }
    static unsigned candidates(const Session &s) {
        const auto &cap = s.host ? s.motion.extra : s.other.extra;
        const auto &fo = s.host ? s.other.extra : s.motion.extra;
        unsigned count = 0;
        for (size_t i = 0; i < 20; ++i)
            count += cap.xpDoors.has(i) && fo.xpDoors.has(i) && (fo.doorCommands & (1u << i));
        return count;
    }
    static bool safe(const Session &s, double t) {
        if (s.me.xp != 12 || s.peer.xp != 12 || !s.exchangeWindow(t) || !candidates(s))
            return false;
        for (auto side : {&s.motion, &s.other}) {
            const auto &e = side->extra;
            if (e.tugBusy() || e.ramp.on(2) || e.ramp.on(43) || (e.consent & ExtraSystems::Tow) ||
                e.bridge.stage == BridgeState::Docking || e.bridge.stage == BridgeState::Leaving)
                return false;
            for (float n : side->systems.n1)
                if (!(n >= 0 && n < 5))
                    return false;
        }
        return true;
    }
    void reset() {
        prior = {};
        baseline = false;
        pending = 20;
        until = 0;
        message.clear();
    }
    void follow(Session &s, double t) {
        const auto &a = s.motion.extra, &b = s.other.extra;
        if (s.host || !safe(s, t) || !s.optionReady(t, ExtraSystems::Doors)) {
            reset();
            return;
        }
        auto changed = prior.compare(b.xpDoors);
        prior = b.xpDoors;
        if (!baseline) {
            baseline = true;
            return;
        }
        if (pending < 20) {
            if (a.xpDoors.has(pending) && a.xpDoors.on(pending) == target) {
                message = "XP switch matched / check FF door position";
                pending = 20;
            } else if (t > until) {
                message = "No switch feedback / check locally";
                pending = 20;
            }
            if (changed.different) {
                message = "Door changed during response / check both";
                s.note(message, t);
            }
            return;
        }
        if (!changed.different)
            return;
        if (changed.different != 1) {
            message = "Multiple XP doors changed / check locally";
            s.note(message, t);
            return;
        }
        unsigned i = unsigned(changed.first);
        if (!a.xpDoors.has(i) || !(a.doorCommands & (1u << i)) || !open[i] || !close[i]) {
            message = "No paired XP door command";
            return;
        }
        target = b.xpDoors.on(i);
        if (a.xpDoors.on(i) == target)
            return;
        pending = i;
        until = t + 1.5;
        message = "XP door " + std::to_string(i + 1) + (target ? " open" : " close") + " requested";
        XPLMCommandOnce(target ? open[i] : close[i]);
        s.note(message, t);
    }
};
} // namespace crew
