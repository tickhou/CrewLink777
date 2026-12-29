#pragma once
#include "link.hpp"
#include "afds.hpp"

namespace crew {
inline constexpr const char *knobNames[]{"HDG", "ALT", "SPD", "V/S"};
inline constexpr const char *knobBases[]{"Hdg", "Alt", "Spd", "Vs"};
inline constexpr const char *dialPaths[]{"heading_dial_deg_mag_pilot", "altitude_dial_ft",
                                         "airspeed_dial_kts_mach", "vvi_dial_fpm"};
inline constexpr const char *lampNames[]{"LNAV",   "VNAV", "FLCH", "LOC",     "APP", "AltHOLD",
                                         "CaptAP", "FoAP", "AT",   "HdgHOLD", "VS"};
inline constexpr const char *modePaths[]{"servos_on",
                                         "flight_director_mode",
                                         "autothrottle_on",
                                         "heading_mode",
                                         "altitude_mode",
                                         "nav_status",
                                         "vnav_status",
                                         "glideslope_status",
                                         "approach_status",
                                         "airspeed_is_mach",
                                         "roll_status",
                                         "heading_status",
                                         "heading_hold_status",
                                         "track_status",
                                         "runway_status",
                                         "runway_track_status",
                                         "gpss_status",
                                         "rollout_status",
                                         "flare_status",
                                         "backcourse_status",
                                         "TOGA_lateral_status",
                                         "pitch_status",
                                         "vvi_status",
                                         "fpa_status",
                                         "speed_status",
                                         "altitude_hold_status",
                                         "vnav_speed_status",
                                         "TOGA_status",
                                         "flight_director2_mode",
                                         "master_flight_director",
                                         "flight_director_command_bars_pilot",
                                         "flight_director_command_bars_copilot",
                                         "attitude_status"};
inline constexpr const char *modeNames[]{
    "AP SERVOS",   "FD",        "A/T",          "LATERAL",    "VERTICAL", "NAV",         "VNAV PATH",
    "GLIDESLOPE",  "APPROACH",  "IAS/MACH",     "ROLL",       "HDG SEL",  "HDG HOLD",    "TRK",
    "RWY",         "RWY TRK",   "GPSS",         "ROLLOUT",    "FLARE",    "BACK COURSE", "TOGA LAT",
    "PITCH",       "V/S",       "FPA",          "SPD",        "ALT HOLD", "VNAV SPD",    "TOGA",
    "FO DIRECTOR", "MASTER FD", "CAPT FD BARS", "FO FD BARS", "ATTITUDE"};
static_assert(std::size(modePaths) == std::size(modeNames));
inline constexpr const char *windowNames[]{"ok", "isSpdOpen", "isVsOpen", "isTrk", "isFpa"};
constexpr unsigned unknown = 255;
constexpr unsigned rotaryStart = 16;
inline bool isRotary(unsigned action) {
    return action >= rotaryStart && action < rotaryStart + 8;
}
inline unsigned rotaryCommand(unsigned dial, bool plus) {
    return rotaryStart + dial * 2 + unsigned(!plus);
}
inline float dialError(int i, float target, float current) {
    return i == 0 ? std::remainder(target - current, 360.f) : target - current;
}
inline bool validDial(int i, float v, bool mach, bool fpa = false) {
    if (fpa)
        return i == 3 && std::abs(v) <= 10 && std::abs(v * 10 - std::round(v * 10)) < .01f;
    switch (i) {
    case 0:
        return v >= 0 && v <= 360;
    case 1:
        return v >= 0 && v <= 50000;
    case 2:
        return mach ? (v >= .1f && v <= 1.f) : (v >= 80 && v <= 450);
    case 3:
        return v >= -10000 && v <= 10000;
    }
    return false;
}
inline float tolerance(int i, bool mach, bool fpa = false) {
    return i == 2 && mach ? .0006f : i == 3 && fpa ? .045f : .45f;
}
struct Turn {
    uint32_t stamp = 0;
    float target = 0;
    bool mach = false, automatic = false, fpa = false;
};
// Report only independently observed indications. Unknown is distinct from off.
struct Deck {
    std::array<uint8_t, 11> lamps;
    std::array<uint8_t, std::size(modePaths)> modes;
    std::array<uint8_t, std::size(windowNames)> windows;
    uint8_t dials = 0, rotaries = 0;
    AFDS afds;
    std::array<Turn, 4> moves{};
    Deck() {
        lamps.fill(unknown);
        modes.fill(unknown);
        windows.fill(unknown);
    }
    bool mach() const { return modes[9] == 1; }
    bool fpa() const { return windows[4] == 1; }
    bool confirmedFpa() const {
        return fpa() && windows[0] == 1 && windows[2] == 1 && afds.xpFpa() &&
               modes[23] == 2 && (modes[4] == 19 || modes[4] == unknown);
    }
    bool targetValid(int i, float v) const { return validDial(i, v, mach(), i == 3 && fpa()); }
    float targetTolerance(int i) const { return tolerance(i, mach(), i == 3 && fpa()); }
    const char *targetLabel(int i) const {
        return i == 2 && mach() ? "MACH" : i == 3 && fpa() ? "FPA" : knobNames[i];
    }
    string modeText(size_t i) const {
        if (i >= modes.size() || modes[i] == unknown)
            return "--";
        auto v = modes[i];
        if (i == 3 || i == 4) {
            // X-Plane's lateral/vertical enums do not identify every FF FMA mode.
            constexpr const char *names[] = {"ROLL", "HDG SEL", "NAV", "PITCH", "V/S", "FLCH",
                                             "ALT HOLD", "TERRAIN", "G/S", "VNAV PATH", "TO/GA",
                                             "RE-ENTRY", "FREE", "GPSS", "HDG HOLD", "RATE",
                                             "ROLLOUT", "FLARE", "TRACK", "FPA", "VNAV SPD"};
            bool lateral = v <= 2 || (v >= 10 && v <= 16) || v == 18;
            bool vertical = (v >= 3 && v <= 12) || v == 17 || v == 19 || v == 20;
            if (v < std::size(names) && (i == 3 ? lateral : vertical))
                return names[v];
        } else if (i == 9 && v <= 1)
            return v ? "MACH" : "IAS";
        else if (i == 29 && v <= 2)
            return !v ? "CAPT" : v == 1 ? "FO" : "DUAL";
        else if ((i == 1 || i == 28) && v <= 2)
            return !v ? "OFF" : v == 1 ? "ON" : "SERVOS";
        else if ((i == 0 || i == 2 || i == 30 || i == 31) && v <= 1)
            return v ? "ON" : "OFF";
        else if ((i >= 5 && i <= 8) || (i >= 10 && i <= 27) || i == 32) {
            if (v > 2)
                return std::to_string(v);
            return !v ? "OFF" : v == 1 ? "ARM" : "CAP";
        }
        return std::to_string(v);
    }
    // A matching native detent may be replayed in TRK or FPA, but the XP
    // heading / vertical speed readouts are not targets in those units.
    uint8_t turnMode(int i) const {
        if (windows[0] == 0)
            return unknown;
        switch (i) {
        case 0: return windows[3];
        case 1: return 0;
        case 2: return windows[1] == 1 && modes[9] <= 1 ? modes[9] : unknown;
        case 3: return windows[2] == 1 ? windows[4] : unknown;
        default: return unknown;
        }
    }
    bool canTurn(int i, const Deck &peer) const {
        auto mode = turnMode(i);
        return mode != unknown && mode == peer.turnMode(i);
    }
    bool commonUnits(int i, const Deck &peer) const {
        return canTurn(i, peer) && ((i != 0 && i != 3) || turnMode(i) == 0 ||
                                     (i == 3 && confirmedFpa() && peer.confirmedFpa()));
    }
    bool available(int i) const {
        if (i == 3 && windows[4] != unknown && (fpa() ? !confirmedFpa() : modes[23] == 2 || modes[4] == 19))
            return false;
        return (dials & (1u << i)) && windows[0] != 0 && (i != 2 || (windows[1] != 0 && modes[9] <= 1)) &&
               (i != 3 || windows[2] != 0);
    }
    bool compatibleFpa(const Deck &peer, float here, float there) const {
        if (!confirmedFpa() || !peer.confirmedFpa() || !available(3) || !peer.available(3) ||
            !targetValid(3, here) || !peer.targetValid(3, there) || std::abs(here - there) > 1.001f ||
            afds.modeConflict(peer.afds))
            return false;
        for (size_t i : {0, 1, 2, 3, 4, 22, 23, 28, 29, 30, 31})
            if (modes[i] != unknown && peer.modes[i] != unknown && modes[i] != peer.modes[i])
                return false;
        for (size_t i = 0; i < lamps.size(); ++i)
            if (lamps[i] != unknown && peer.lamps[i] != unknown && lamps[i] != peer.lamps[i])
                return false;
        return true;
    }
    void write(Writer &w) const {
        for (auto x : lamps)
            w.u8(x);
        for (auto x : modes)
            w.u8(x);
        for (auto x : windows)
            w.u8(x);
        w.u8(dials);
        w.u8(rotaries);
        afds.write(w);
        for (auto &m : moves) {
            w.u32(m.stamp);
            if (m.stamp) {
                w.f(m.target);
                w.u8(uint8_t(m.mach | (m.automatic ? 2 : 0) | (m.fpa ? 4 : 0)));
            }
        }
    }
    static Deck read(Reader &r) {
        Deck d;
        auto bit = [&]() {
            auto v = r.u8();
            check(v <= 1 || v == unknown, "Invalid MCP indication");
            return uint8_t(v);
        };
        for (auto &v : d.lamps)
            v = bit();
        for (auto &v : d.modes)
            v = uint8_t(r.u8());
        for (auto &v : d.windows)
            v = bit();
        d.dials = uint8_t(r.u8());
        d.rotaries = uint8_t(r.u8());
        check(d.dials < 16 && d.rotaries < 16);
        d.afds.read(r);
        for (int i = 0; i < 4; i++) {
            auto &move = d.moves[i];
            move.stamp = r.u32();
            if (!move.stamp)
                continue;
            move.target = r.f(-10000, 50000);
            auto unit = r.u8();
            move.mach = (unit & 1) != 0;
            move.automatic = (unit & 2) != 0;
            move.fpa = (unit & 4) != 0;
            check(move.stamp >= 2 && move.stamp < 0x7fffffff && unit <= 4 && (!move.mach || i == 2) &&
                      (!move.fpa || (i == 3 && d.confirmedFpa() && d.available(3))) &&
                      validDial(i, move.target, move.mach, move.fpa),
                  "Invalid MCP target");
        }
        return d;
    }
};
// A physical movement authorizes a target. No actuation from unrelated
// autopilot readouts, stale targets or lamp differences alone.
struct Rotary {
    bool initialized = false, pending = false, waiting = false;
    bool lastMach = false, lastFpa = false;
    uint32_t latest = 0;
    float angle = 0, reading = 0, lastError = 0;
    double inputUntil = 0, changedUntil = 0, quietUntil = 0, expires = 0, next = 0, publishedUntil = 0;
    unsigned budget = 0;
    Turn outgoing{}, goal{};
    string problem;
    void stop() {
        initialized = pending = waiting = false;
        inputUntil = changedUntil = publishedUntil = 0;
        problem.clear();
    }
    void remote(double t) {
        quietUntil = t + .32;
        inputUntil = changedUntil = 0;
        next = t + .09;
    }
    void localKey(double t) {
        inputUntil = t + .25;
        quietUntil = 0;
        pending = waiting = false;
        problem.clear();
    }
    void observe(int i, bool host, float v, float a, bool hasAngle, bool usable, bool mach, double t,
                 bool fpa = false) {
        // A unit conversion alone is not a physical turn. Drop the old
        // input window, feedback and retransmission even on a simultaneous switch.
        if (initialized && ((i == 2 && mach != lastMach) || (i == 3 && fpa != lastFpa)))
            stop();
        lastMach = mach;
        lastFpa = fpa;
        if (!usable || !validDial(i, v, mach, fpa) || !std::isfinite(a)) {
            stop();
            return;
        }
        bool rotated = initialized && hasAngle && std::abs(std::remainder(a - angle, 360.f)) > .002f;
        bool changed = initialized && std::abs(dialError(i, v, reading)) > tolerance(i, mach, fpa);
        initialized = true;
        angle = a;
        reading = v;
        if (t < quietUntil || pending)
            return;
        if (rotated)
            inputUntil = t + .17;
        if (changed)
            changedUntil = t + .12;
        if ((changed || rotated) && inputUntil > t && changedUntil > t) {
            sendTarget(host, v, mach, t, false, fpa);
        }
    }
    void sendTarget(bool host, float v, bool mach, double t, bool automatic = false, bool fpa = false) {
        check(!fpa || (!automatic && !mach && validDial(3, v, false, true)), "Invalid FPA target");
        latest = ((latest >> 1) + 1) * 2 + unsigned(host);
        outgoing = {latest, v, mach, automatic, fpa};
        publishedUntil = t + .42;
        changedUntil = 0;
        pending = waiting = false;
        problem.clear();
    }
    Turn publish(double t) const {
        return t < publishedUntil && outgoing.stamp == latest ? outgoing : Turn{};
    }
    void accept(int i, const Turn &move, bool host, bool usable, bool mach, double t, bool fpa = false) {
        if (!move.stamp || move.stamp <= latest)
            return;
        check((move.stamp % 2) == unsigned(!host), "Incorrect MCP owner");
        bool tracking = pending && goal.mach == move.mach && goal.fpa == move.fpa;
        latest = move.stamp;
        pending = false;
        problem.clear();
        if (!usable || move.mach != mach || move.fpa != fpa || (fpa && move.automatic) ||
            !validDial(i, move.target, mach, fpa))
            return;
        if (tracking && waiting) {
            // Keep the last feedback reference in the new target's units.
            // Repeated targets must not hide an unresponsive selector.
            lastError = dialError(i, move.target, goal.target - lastError);
        } else
            waiting = false;
        goal = move;
        pending = true;
        if (!tracking) {
            expires = t + 3.;
            budget = fpa ? 10 : 160;
        }
        // Let native commands received in the same frame settle first.
        if (!tracking)
            next = std::max(t + .025, next);
        inputUntil = changedUntil = 0;
    }
    // Return a bounded number of detents, then require positive feedback.
    int drive(int i, float v, bool usable, bool mach, double t, bool fpa = false) {
        if (!pending)
            return 0;
        auto fail = [&]() {
            pending = waiting = false;
            problem = string("CHECK MCP ") + (goal.fpa ? "FPA" : knobNames[i]);
            return 0;
        };
        if (!usable || mach != goal.mach || fpa != goal.fpa || !validDial(i, v, mach, fpa))
            return fail();
        float err = dialError(i, goal.target, v);
        if (fpa && std::abs(err) > 1.001f)
            return fail();
        if (std::abs(err) <= tolerance(i, mach, fpa)) {
            pending = waiting = false;
            problem.clear();
            quietUntil = t + .22;
            return 0;
        }
        if (t > expires || !budget)
            return fail();
        if (t < next)
            return 0;
        int count = 1;
        if (waiting) {
            if (std::abs(err) >= std::abs(lastError) - .0001f || err * lastError < 0) {
                if (std::abs(err - lastError) < .0001f && t - next < .18)
                    return 0;
                return fail();
            }
            // Estimate one detent only from the first observed step. Limit
            // bursts in case the user switches between 100 and 1000 ft.
            float moved = std::abs(lastError - err);
            count = std::clamp(int(std::abs(err) / std::max(.001f, moved)), 1, fpa ? 1 : 4);
        }
        count = std::min(count, int(budget));
        budget -= count;
        waiting = true;
        lastError = err;
        quietUntil = t + .32;
        next = t + .046;
        return err > 0 ? count : -count;
    }
};
// A single correction for a stable, bounded discrepancy. A failed
// attempt stays latched until the two indications actually converge.
struct AutoAlign {
    bool attempted = false, watching = false;
    double since = 0;
    float source = 0, peer = 0;
    static bool compatible(int i, const Deck &a, const Deck &b) {
        if (a.windows[0] != 1 || b.windows[0] != 1 || !a.available(i) || !b.available(i))
            return false;
        if (i == 0 && (a.windows[3] != 0 || b.windows[3] != 0))
            return false;
        if (i == 2 && (a.mach() != b.mach() || a.windows[1] != 1 || b.windows[1] != 1))
            return false;
        if (i == 3 && (a.windows[2] != 1 || b.windows[2] != 1 || a.windows[4] != 0 || b.windows[4] != 0))
            return false;
        auto same = [](const auto &x, const auto &y) {
            for (size_t j = 0; j < x.size(); ++j)
                if (x[j] != unknown && y[j] != unknown && x[j] != y[j])
                    return false;
            return true;
        };
        return same(a.lamps, b.lamps) && same(a.modes, b.modes) && same(a.windows, b.windows) &&
               !a.afds.modeConflict(b.afds);
    }
    static bool bounded(int i, float x, float y, bool mach) {
        const float limit[] = {30, 3000, mach ? .05f : 30.f, 1000};
        return validDial(i, x, mach) && validDial(i, y, mach) && std::abs(dialError(i, x, y)) <= limit[i];
    }
    bool propose(int i, float x, float y, bool mach, bool quiet, double t) {
        auto delta = std::abs(dialError(i, x, y));
        if (delta <= tolerance(i, mach)) {
            *this = {};
            return false;
        }
        if (!quiet || attempted || !bounded(i, x, y, mach)) {
            watching = false;
            return false;
        }
        if (!watching || x != source || y != peer) {
            watching = true;
            source = x;
            peer = y;
            since = t;
            return false;
        }
        if (t - since < 1.8)
            return false;
        attempted = true;
        return true;
    }
};
struct ModeMonitor {
    string candidate, warning;
    double since = 0;
    void update(const Deck &a, const Deck &b, const std::array<float, 4> &av, const std::array<float, 4> &bv,
                double t, bool ff = true) {
        string diff;
        auto different = [](unsigned x, unsigned y) { return x != unknown && y != unknown && x != y; };
        for (size_t i = 0; i < a.windows.size() && diff.empty(); i++)
            if ((!i || (a.windows[0] != 0 && b.windows[0] != 0)) && different(a.windows[i], b.windows[i]))
                diff = i == 0   ? "MCP POWER"
                       : i == 1 ? "SPD WINDOW"
                       : i == 2 ? "V/S WINDOW"
                       : i == 3 ? "HDG / TRK"
                                : "VS / FPA";
        if (a.windows[0] != 0 && b.windows[0] != 0) {
            for (unsigned i = 0; i < a.lamps.size() && diff.empty(); i++)
                if (different(a.lamps[i], b.lamps[i]))
                    diff = lampNames[i];
            for (unsigned i = 0; i < a.modes.size() && diff.empty(); i++)
                if (different(a.modes[i], b.modes[i]))
                    diff = modeNames[i];
            for (size_t i = 0; ff && i < AFDS::count && diff.empty(); ++i)
                if (a.afds.differs(i, b.afds))
                    diff = afdsNames[i];
            for (int i = 0; i < 4 && diff.empty(); i++)
                if (a.available(i) && b.available(i) && (!ff || a.commonUnits(i, b)) &&
                    a.targetValid(i, av[i]) && b.targetValid(i, bv[i]) &&
                    std::abs(dialError(i, av[i], bv[i])) > a.targetTolerance(i))
                    diff = a.targetLabel(i);
        }
        if (diff != candidate) {
            candidate = diff;
            since = t;
            warning.clear();
        }
        if (!diff.empty() && t - since > 1.2)
            warning = "MCP DISAGREE / " + diff;
    }
};
} // namespace crew
