#pragma once
// Included after Ref. Uses openSAM's per-aircraft states and directional
// commands only. It never writes plugin preferences or calls an XP toggle.
namespace crew {
struct Jetways {
    using J = BridgeState;
    Ref stage, status, doors;
    XPLMCommandRef dock = nullptr, undock = nullptr;
    bool enabled = false, automatic = false;
    uint8_t previous = J::Missing, target = J::Missing;
    double requested = 0, readySince = 0;
    string message;
    void bind(const Identity &plane) {
        *this = {};
        if (plane.xp != 12 || !plane.ff())
            return;
        stage = Ref("opensam/api/jw/state");
        status = Ref("opensam/jetway/status");
        doors = Ref("opensam/jetway/door/status");
        dock = XPLMFindCommand("openSAM/dock_jwy");
        undock = XPLMFindCommand("openSAM/undock_jwy");
    }
    J read() const {
        J b;
        if (!stage.scalar() || !status.scalar())
            return b;
        auto v = stage.get();
        if (!(v >= J::Disabled && v <= J::Cannot && std::floor(v) == v))
            return b;
        b.stage = uint8_t(v);
        if (doors.type & xplmType_IntArray) {
            int values[5]{};
            int n = XPLMGetDatavi(doors.h, values, 0, 5);
            if (n > 0 && n <= 5)
                for (int i = 0; i < n; ++i)
                    if (values[i] == 1)
                        b.doors |= uint8_t(1u << i);
        }
        // A fallback status from an unmanaged XP jetway is useful for
        // monitoring, but it cannot authorize a remote toggle.
        double reported = status.get();
        b.capable = dock && undock && dock != undock && b.stage != J::Disabled &&
                    (b.stage != J::Ready || reported == 1) && (b.stage != J::Docked || reported == 2);
        if (reported == 2 && b.stage != J::Docked && b.stage != J::Leaving) {
            b.stage = J::Docked;
            b.capable = false;
        }
        b.consent = enabled && b.capable;
        b.automatic = automatic && b.consent;
        return b;
    }
    static bool parked(const Session &s, double time) {
        auto &a = s.motion.extra, &b = s.other.extra;
        return s.profile.ff() && s.me.xp == 12 && s.peer.xp == 12 && s.practice() && s.live(time) &&
               s.motion.ground && s.other.ground && a.parked && b.parked &&
               a.bridge.capable && b.bridge.capable && !a.tugBusy() && !b.tugBusy() &&
               !((a.consent | b.consent) & ExtraSystems::Tow) && !a.ramp.on(2) && !b.ramp.on(2);
    }
    static bool safeToDock(const Session &s) {
        for (const Motion *m : {&s.motion, &s.other}) {
            const auto &e = m->extra;
            if (e.ramp.on(22) || e.ramp.on(23) || e.ramp.on(24) || e.ramp.on(43))
                return false;
            for (float n : m->systems.n1)
                if (!(n >= 0 && n < 5))
                    return false;
        }
        return true;
    }
    void stop() {
        enabled = automatic = false;
        previous = target = J::Missing;
        requested = readySince = 0;
        message.clear();
    }
    void toggle(Session &s, double t, bool autoDock) {
        if (!autoDock && enabled)
            stop();
        else {
            check(parked(s, t), "Park both aircraft offline with openSAM available");
            if (autoDock) {
                check(enabled, "Link jetways first");
                automatic = !automatic;
                readySince = 0;
            } else {
                enabled = true;
                previous = J::Missing;
            }
        }
        s.motion.extra.bridge = read();
    }
    bool available(const Session &s, double t, bool attach) const {
        auto a = read(), b = s.other.extra.bridge;
        auto from = attach ? J::Ready : J::Docked;
        if (!parked(s, t) || !a.consent || !b.consent || a.stage != from || target != J::Missing ||
            (requested && t - requested < 4) || (attach && (a.doors || !safeToDock(s))))
            return false;
        if (s.host)
            return b.stage == from && (!attach || !b.doors);
        return attach ? (b.stage == J::Docking || b.stage == J::Docked)
                      : (b.stage == J::Leaving || b.stage == J::Ready);
    }
    void issue(Session &s, double t, bool attach) {
        check(available(s, t, attach), "Check both bridges, engines, stairs and parking brakes");
        automatic = false;
        readySince = 0;
        target = attach ? J::Docked : J::Ready;
        requested = t;
        message = attach ? "Dock requested / waiting for confirmation" : "Undock requested / checking both";
        XPLMCommandOnce(attach ? dock : undock);
        s.note(message, t);
    }
    void update(Session &s, double t) {
        auto &a = s.motion.extra.bridge;
        const auto &b = s.other.extra.bridge;
        if (!enabled)
            return;
        if (!parked(s, t)) {
            stop();
            a.consent = a.automatic = false;
            return;
        }
        if (!b.consent) {
            previous = J::Missing;
            readySince = 0;
            target = J::Missing;
            return;
        }
        if (target != J::Missing) {
            auto atTarget = [&](const J &j) {
                return j.stage == target || (target == J::Ready && !j.busy() &&
                       (j.stage == J::Idle || j.stage == J::Cannot));
            };
            if (atTarget(a) && atTarget(b)) {
                message = target == J::Docked ? "Both docked / compare door rows" : "Both retracted";
                target = J::Missing;
                s.note(message, t);
            } else if (t - requested >= 90 ||
                       (t - requested > 6 && (a.stage == J::Ready || a.stage == J::Docked) && !atTarget(a))) {
                target = J::Missing;
                message = "Check bridges locally / no retry";
                s.note(message, t);
            }
        }
        if (s.host) {
            if (automatic && b.automatic && available(s, t, true)) {
                if (!readySince)
                    readySince = t;
                if (t - readySince >= 2)
                    issue(s, t, true);
            } else
                readySince = 0;
        } else {
            // Start only on a new CAPT transition after bilateral consent.
            // A join at an already occupied bridge never moves anything.
            if (previous == J::Ready && available(s, t, true))
                issue(s, t, true);
            else if (previous == J::Docked && available(s, t, false))
                issue(s, t, false);
        }
        previous = b.stage;
        a.automatic = automatic;
    }
};
} // namespace crew
