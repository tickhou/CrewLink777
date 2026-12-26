#pragma once
// Included by sim.hpp after the XPLM dataref adapter.
namespace crew {
struct BreakerSync {
    struct Channel {
        Ref position, status;
        XPLMCommandRef pull = nullptr;
        bool available() const { return position.scalar() && (pull || (status.scalar() && status.writable)); }
    };
    std::array<Channel, Breakers::count> channels{};
    Breakers previous;
    size_t pending = Breakers::count;
    double checkAt = 0, cooldown = 0;
    string result;
    void bind() {
        for (size_t i = 0; i < channels.size(); ++i) {
            auto &c = channels[i];
            auto name = string("cb/") + breakerNames[i];
            c.position = Ref("1-sim/ckpt/" + name + "/anim");
            if (!c.position.scalar())
                continue;
            c.status = Ref("1-sim/ckpt/" + name + "/stat");
            auto base = "1-sim/command/" + name + "_set_";
            auto off = XPLMFindCommand((base + "0").c_str());
            auto on = XPLMFindCommand((base + "1").c_str());
            if (on && off && off != on)
                c.pull = on;
        }
    }
    void read(ExtraSystems &e) const {
        for (size_t i = 0; i < channels.size(); ++i) {
            auto &c = channels[i];
            if (!c.position.scalar())
                continue;
            auto v = c.position.get();
            if (v == 0 || v == 1)
                e.breakers.mark(i, v == 1);
            if (c.available())
                e.pullable[i / 32] |= 1u << (i % 32);
        }
    }
    void reset() {
        previous = {};
        pending = Breakers::count;
        cooldown = checkAt = 0;
        result.clear();
    }
    // Opt-in, CAPT to FO, rising edge only. No animation writes, no reset,
    // no toggles, no retry. An already open CB stays open after pairing.
    void follow(Session &s, double t) {
        auto &here = s.motion.extra;
        auto &peer = s.other.extra;
        if (pending < Breakers::count) {
            if (here.breakers.has(pending) && here.breakers.on(pending)) {
                result = string("FF CB moved / ") + breakerNames[pending];
            } else if (t >= checkAt) {
                result = string("Check FF CB / ") + breakerNames[pending];
            } else {
                previous = peer.breakers;
                return;
            }
            s.note(result, t);
            pending = Breakers::count;
        }
        size_t changed = Breakers::count;
        for (size_t i = 0; i < channels.size(); ++i) {
            if (!peer.breakers.has(i))
                continue;
            bool value = peer.breakers.on(i);
            if (previous.has(i) && !previous.on(i) && value) {
                if (changed != Breakers::count) {
                    previous = peer.breakers;
                    s.note("Check multiple FF breaker pulls", t);
                    return;
                }
                changed = i;
            }
            previous.mark(i, value);
        }
        if (changed == Breakers::count || t < cooldown)
            return;
        auto &c = channels[changed];
        if (!here.breakers.has(changed) || here.breakers.on(changed))
            return;
        if (!c.available() || c.position.get() != 0 || (c.status.scalar() && c.status.get() != 0)) {
            result = string("Manual FF CB / ") + breakerNames[changed];
            s.note(result, t);
            return;
        }
        if (c.pull)
            XPLMCommandOnce(c.pull);
        else
            c.status.set(1);
        pending = changed;
        checkAt = t + .8;
        cooldown = t + 1;
    }
};
struct Training {
    BreakerSync cb;
    uint8_t consent = 0;
    std::array<Ref, Ramp::count> ground{};
    std::array<Ref, Cautions::count> lights{};
    std::array<Ref, Failures::count> fail{};
    std::vector<size_t> bound;
    Ref parking;
    std::array<XPLMCommandRef, 2> chocks{};
    Failures sample, owned, prior;
    Ramp lastGround;
    double nextRead = 0, nextAction = 0;
    bool monitoring = false, compared = false;
    void bind(const Identity &plane) {
        if (plane.ff())
            cb.bind();
        parking = Ref("sim/cockpit2/controls/parking_brake_ratio");
        for (size_t i = 0; i < ground.size(); ++i) {
            if (i >= 3 && !plane.ff())
                continue;
            if ((i == 9 || i == 14) && plane.model != "B77W")
                continue;
            ground[i] = Ref(groundPaths[i]);
        }
        if (plane.ff())
            for (size_t i = 0; i < lights.size(); ++i)
                lights[i] = Ref(string("1-sim/ckpt/lamps/") + cautionNames[i]);
        chocks = {XPLMFindCommand("sim/flight_controls/remove_chocks"),
                  XPLMFindCommand("sim/flight_controls/install_chocks")};
    }
    void bindFailures() {
        if (!bound.empty())
            return;
        for (size_t i = 0; i < fail.size(); ++i) {
            Ref r(string("sim/operation/failures/rel_") + failureKeys[i]);
            if ((r.type & xplmType_Int) && r.writable) {
                fail[i] = r;
                bound.push_back(i);
            }
        }
    }
    // Never clear an existing FO failure or a locally scheduled event.
    void restore() {
        if (monitoring) {
            for (auto i : bound)
                if (owned.on(i) && fail[i].get() == 6)
                    fail[i].set(0);
        }
        owned = {};
        prior = {};
        monitoring = false;
        nextRead = 0;
    }
    void stop() {
        if (consent || monitoring)
            restore();
        consent = 0;
        cb.reset();
        lastGround = {};
        compared = false;
        nextAction = 0;
    }
    void toggle(Session &s, uint8_t feature, double time) {
        check(feature == ExtraSystems::Ground || feature == ExtraSystems::Faults ||
              feature == ExtraSystems::Pulls || feature == ExtraSystems::Align);
        if (!(consent & feature)) {
            check(s.live(time) && s.practice(), "Training requires both xPilot clients offline");
            check(s.motion.extra.parked && s.other.extra.parked, "Both park with parking brakes first");
            if (feature == ExtraSystems::Align)
                check(s.profile.ff(), "FF777 required");
            if (feature == ExtraSystems::Pulls) {
                auto &fo = s.host ? s.other.extra : s.motion.extra;
                auto &cap = s.host ? s.motion.extra : s.other.extra;
                check(s.profile.ff() && fo.pairedPulls(cap) > 0, "FF CB positions are comparison only");
            }
            if (feature == ExtraSystems::Faults) {
                bindFailures();
                check(!bound.empty(), "No supported X-Plane failures");
            }
        }
        if (feature == ExtraSystems::Pulls)
            cb.reset();
        else if (feature == ExtraSystems::Faults)
            restore();
        else if (feature == ExtraSystems::Ground) {
            lastGround = {};
            compared = false;
        }
        consent ^= feature;
        s.motion.extra.consent = consent;
    }
    void read(Motion &m, double t, bool captain, bool peerRequested) {
        auto &e = m.extra;
        e.parked = m.ground && std::hypot(m.vel[0], m.vel[2]) < .4 && parking.scalar() && parking.get() > .95;
        e.consent = consent;
        cb.read(e);
        for (size_t i = 0; i < ground.size(); ++i) {
            auto &r = ground[i];
            if (i == 1) {
                if (r.type & xplmType_IntArray) {
                    int values[10]{};
                    int n = XPLMGetDatavi(r.h, values, 0, 10);
                    if (n > 0 && n <= 10 &&
                        std::all_of(values, values + n, [](int v) { return v == 0 || v == 1; }))
                        e.ramp.mark(i, std::any_of(values, values + n, [](int v) { return v == 1; }));
                }
                continue;
            }
            if (!r.scalar())
                continue;
            double v = r.get();
            if (!std::isfinite(v) || (i == 0 && v != 0 && v != 1))
                continue;
            e.ramp.mark(i, std::abs(v) > .02);
        }
        for (size_t i = 0; i < lights.size(); ++i) {
            if (!lights[i].scalar())
                continue;
            auto v = lights[i].get();
            if (v >= 0 && v <= 1)
                e.cautions.mark(i, v > .01);
        }
        if (!(consent & ExtraSystems::Faults) || !peerRequested)
            return;
        if (t >= nextRead) {
            nextRead = t + .25;
            sample = {};
            for (auto i : bound) {
                auto value = fail[i].get();
                if (value == 0 || value == 6 || (captain && value >= 1 && value <= 5))
                    sample.mark(i, value == 6);
                if (owned.on(i) && value != 6)
                    owned.mark(i, false);
            }
        }
        e.failures = sample;
    }
    bool paused(const Session &s, double time) const {
        return s.active && s.practice() && s.clock.fresh(time) && (s.motion.paused || s.other.paused);
    }
    void apply(Session &s, double time) {
        auto &local = s.motion.extra;
        const auto &peer = s.other.extra;
        if (paused(s, time)) {
            compared = false;
            cb.reset();
            if (monitoring && !(peer.consent & ExtraSystems::Faults))
                restore();
            return;
        }
        if (!s.live(time) || !s.practice()) {
            stop();
            local.consent = 0;
            local.failures = {};
            return;
        }
        if (s.host)
            return;
        const auto shared = consent & peer.consent;
        if ((shared & ExtraSystems::Pulls) && s.profile.ff())
            cb.follow(s, time);
        else
            cb.reset();
        if ((shared & ExtraSystems::Ground) && local.parked && peer.parked && s.motion.ground &&
            s.other.ground && std::hypot(s.other.vel[0], s.other.vel[2]) < .4) {
            for (size_t i = 0; i < 2; ++i) {
                const bool target = peer.ramp.on(i);
                if (!compared || !lastGround.has(i) || !peer.ramp.has(i) || !local.ramp.has(i) ||
                    lastGround.on(i) == target || local.ramp.on(i) == target)
                    continue;
                if (i == 0 && ground[0].writable)
                    ground[0].set(target ? 1 : 0);
                else if (i == 1 && chocks[target])
                    XPLMCommandOnce(chocks[target]);
                else
                    continue;
                s.note(string("CAPT / ") + groundLabels[i] + (target ? " ON" : " OFF"), time);
            }
            lastGround = peer.ramp;
            compared = true;
        } else {
            lastGround = {};
            compared = false;
        }
        if (!(shared & ExtraSystems::Faults)) {
            if (monitoring)
                restore();
            return;
        }
        // Establish a baseline. Pairing or opting in never injects old faults.
        if (monitoring && time >= nextAction) {
            unsigned changes = 0;
            for (auto i : bound)
                if (peer.failures.has(i) && prior.has(i) && prior.on(i) != peer.failures.on(i))
                    ++changes;
            // Do not accept bulk failure injections from a peer.
            if (changes > 8) {
                consent &= uint8_t(~ExtraSystems::Faults);
                local.consent = consent;
                restore();
                s.note("Fault sync stopped / too many changes", time);
                return;
            }
            if (changes)
                nextAction = time + .25;
            for (auto i : bound) {
                if (!peer.failures.has(i) || !prior.has(i) || prior.on(i) == peer.failures.on(i))
                    continue;
                bool target = peer.failures.on(i);
                auto here = fail[i].get();
                if (target && here == 0) {
                    fail[i].set(6);
                    owned.mark(i, fail[i].get() == 6);
                    if (!owned.on(i))
                        continue;
                } else if (!target && owned.on(i) && here == 6) {
                    fail[i].set(0);
                    owned.mark(i, false);
                } else
                    continue;
                nextRead = 0;
                s.note(string(target ? "FAIL / " : "RESET / ") + failureKeys[i], time);
            }
        } else if (monitoring)
            return;
        prior = peer.failures;
        monitoring = true;
    }
};
} // namespace crew
