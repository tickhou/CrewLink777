#pragma once
#include "engine_link.hpp"
#include "ff_fault_follow.hpp"
// Included by sim.hpp after the XPLM dataref adapter.
namespace crew {
struct BreakerSync {
    struct Channel {
        Ref position, status;
        XPLMCommandRef pull = nullptr, push = nullptr;
        bool available() const { return position.scalar() && (pull || (status.scalar() && status.writable)); }
    };
    std::array<Channel, Breakers::count> channels{};
    Breakers previous, mirrored;
    bool resetting = false;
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
            if (on && off && off != on) {
                c.pull = on;
                c.push = off;
            }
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
        previous = mirrored = {};
        resetting = false;
        pending = Breakers::count;
        cooldown = checkAt = 0;
        result.clear();
    }
    // Only a locally confirmed, previously mirrored pull can be reset.
    // Recheck both positions on the FO click. A spontaneous trip is local.
    size_t resetCandidate(const Session &s, double t) const {
        const auto &a = s.motion.extra, &b = s.other.extra;
        if ((s.host && !(a.options & b.options & ExtraSystems::ReverseCB)) ||
            !s.profile.ff() || !s.practice() || !s.live(t) || !a.parked || !b.parked ||
            !s.motion.ground || !s.other.ground || a.tugBusy() || b.tugBusy() ||
            !(a.consent & b.consent & ExtraSystems::Pulls) || pending != Breakers::count || t < cooldown)
            return Breakers::count;
        for (size_t i = 0; i < channels.size(); ++i)
            if (mirrored.on(i) && a.breakers.has(i) && a.breakers.on(i) &&
                b.breakers.has(i) && !b.breakers.on(i))
                return i;
        return Breakers::count;
    }
    void confirmReset(Session &s, size_t i, double t) {
        check(i < Breakers::count && resetCandidate(s, t) == i, "Recheck this breaker on both seats");
        auto &c = channels[i];
        check(c.available() && c.position.get() == 1 && (!c.status.scalar() || c.status.get() == 1),
              "Reset locally in FF");
        mirrored.mark(i, false);
        if (c.push)
            XPLMCommandOnce(c.push);
        else
            c.status.set(0);
        resetting = true;
        pending = i;
        checkAt = t + .8;
        cooldown = t + 1;
        result = string("Checking reset / ") + breakerNames[i];
        s.note(result, t);
    }
    // Rising edge only. No automatic resets, toggles or retries.
    void follow(Session &s, double t) {
        auto &here = s.motion.extra;
        auto &peer = s.other.extra;
        for (size_t i = 0; i < channels.size(); ++i)
            if (mirrored.on(i) && (!here.breakers.has(i) || !here.breakers.on(i) || !peer.breakers.has(i)))
                mirrored.mark(i, false);
        if (pending < Breakers::count) {
            if (here.breakers.has(pending) && here.breakers.on(pending) != resetting) {
                mirrored.mark(pending, !resetting);
                result = string(resetting ? "FF CB reset / " : "FF CB moved / ") + breakerNames[pending];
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
            if (previous.has(i) && !previous.on(i) && value && !peer.followsCB(i)) {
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
        resetting = false;
        pending = changed;
        checkAt = t + .8;
        cooldown = t + 1;
    }
};
struct Training {
    EngineLink engines;
    FFFaultFollow follow;
    BreakerSync cb;
    DoorSync doors;
    std::array<Ref, std::size(ffGuards)> covers{};
    static_assert(std::size(ffGuards) == 13);
    uint8_t consent = 0, options = 0;
    uint16_t webPort = 0;
    std::array<Ref, Ramp::count> ground{};
    std::array<Ref, Cautions::count> lights{};
    std::array<Ref, Failures::count> fail{};
    std::array<Ref, Damage::count> damage{};
    std::array<Ref, Overhead::count> overhead{};
    std::vector<size_t> bound;
    Ref parking;
    std::array<XPLMCommandRef, 2> chocks{};
    Failures sample, owned, prior;
    Ramp lastGround;
    struct Display {
        double previous = 0, applied = 0, filtered = 0;
        bool owned = false, smooth = false;
    };
    std::array<Display, std::size(serviceMeshes)> graphics{};
    double drawnAt = 0;
    unsigned displayed = 0;
    // Restore the underlying local values before reading native feedback.
    // If FF or another plugin already changed the mesh, leave it alone.
    void unpaint(bool reset = false) {
        displayed = 0;
        for (size_t j = 0; j < graphics.size(); ++j) {
            auto &g = graphics[j];
            auto &r = ground[serviceMeshes[j]];
            if (g.owned && std::abs(r.get() - g.applied) < .00001)
                r.set(g.previous);
            g.owned = false;
            if (reset)
                g.smooth = false;
        }
        if (reset)
            drawnAt = 0;
    }
    void animate(const Session &s, double time) {
        const auto &local = s.motion.extra, &cap = s.other.extra;
        if (s.host || !s.profile.ff() || !s.practice() || !s.live(time) || !local.parked || !cap.parked ||
            !s.motion.ground || !s.other.ground || local.tugBusy() || cap.tugBusy() ||
            !(consent & cap.consent & ExtraSystems::Visual) ||
            ((consent | cap.consent) & ExtraSystems::Tow)) {
            unpaint(true);
            return;
        }
        unpaint();
        const double dt = time - drawnAt;
        drawnAt = time;
        for (size_t j = 0; j < graphics.size(); ++j) {
            const auto i = serviceMeshes[j];
            auto &r = ground[i];
            auto &g = graphics[j];
            auto source = cap.positions.at(i);
            if (source > 100 || !(local.positions.meshes & (1u << j)) || !r.scalar() || !r.writable) {
                g.smooth = false;
                continue;
            }
            auto v = r.get();
            if (!(v >= 0 && v <= 1)) {
                g.smooth = false;
                continue;
            }
            const double target = source * .01;
            if (!g.smooth || dt <= 0 || dt > .2)
                g.filtered = v;
            g.smooth = true;
            g.filtered += (target - g.filtered) * (1 - std::exp(-std::clamp(dt, .001, .1) / .045));
            if (std::abs(g.filtered - target) < .005)
                g.filtered = target;
            if (std::abs(v - g.filtered) < .00001)
                continue;
            g.previous = v;
            r.set(g.filtered);
            g.applied = r.get();
            g.owned = std::isfinite(g.applied) && std::abs(g.applied - g.filtered) < .00001;
            displayed += g.owned;
        }
    }
    double nextRead = 0, nextAction = 0, engineGuardUntil = -1;
    bool monitoring = false, compared = false;
    void bind(const Identity &plane) {
        engines.bind(plane);
        doors.bind(plane);
        if (plane.ff()) {
            cb.bind();
            for (size_t i = 0; i < covers.size(); ++i)
                covers[i] = Ref(string("1-sim/ckpt/") + ffGuards[i].cover + "/stat");
        }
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
        if (plane.ff()) {
            for (size_t i = 0; i < damage.size(); ++i)
                damage[i] = Ref(string("1-sim/anim/") + damageNames[i]);
            for (size_t i = 0; i < overhead.size(); ++i)
                overhead[i] = Ref(string("1-sim/ckpt/lamps/") + overheadNames[i]);
        }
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
        engines.stop();
        follow = {};
        unpaint(true);
        if (consent || monitoring)
            restore();
        consent = options = 0;
        webPort = 0;
        doors.reset();
        cb.reset();
        lastGround = {};
        compared = false;
        nextAction = 0;
    }
    void toggleDamage(Session &s, double t) {
        using E = ExtraSystems;
        if (!(options & E::DamageFollow)) {
            check(EngineLink::canArm(s,t), "Park matching FF XP12 aircraft offline with tow off");
            if (!s.host) bindFailures();
            bool available = false;
            for (size_t i = 0; i < FFFaultFollow::count; ++i) {
                const auto &r = FFFaultFollow::rules[i];
                if (FFFaultFollow::state(s.motion.extra.damage, r) >= 0 &&
                    FFFaultFollow::state(s.other.extra.damage, r) >= 0 &&
                    (s.host || fail[FFFaultFollow::key(i)].writable)) available = true;
            }
            check(available, "No shared FF sensor damage interface");
        }
        follow = {};
        options ^= E::DamageFollow;
        s.motion.extra.options = options;
    }
    void applyDamage(Session &s, double t) {
        using E = ExtraSystems;
        auto &local = s.motion.extra;
        const auto &peer = s.other.extra;
        if (!(options & E::DamageFollow)) return;
        const bool mutual = local.options & peer.options & E::DamageFollow;
        // Both seats must first see mutual consent while still parked.
        if (!s.live(t) || !s.practice() || !EngineLink::matches(s) ||
            local.tugBusy() || peer.tugBusy() || ((consent | peer.consent) & E::Tow) ||
            (!follow.paired && !s.exchangeWindow(t)) || (follow.paired && !mutual)) {
            toggleDamage(s,t);
            return;
        }
        if (!mutual) return;
        follow.paired = true;
        if (s.host) return;
        const auto count = follow.writes + follow.skipped;
        follow.sample(peer.damage,local.damage,s.clock.last,[&](size_t i) {
            // No ownership transfer from general XP training. Leave scheduled,
            // failed, locally repaired or unsupported channels alone.
            auto &r = fail[i];
            if (!r.writable || !(r.type & xplmType_Int) || owned.on(i) || r.get() != 0)
                return false;
            r.set(6);
            const bool applied = r.get() == 6;
            nextRead = 0;
            return applied;
        });
        if (count != follow.writes + follow.skipped)
            s.note(follow.message,t);
    }
    void option(Session &s, uint8_t bit, double time) {
        using E = ExtraSystems;
        check(bit == E::Guarded || bit == E::Actions || bit == E::ReverseCB || bit == E::Doors);
        if (!(options & bit)) {
            check(s.timerWindow(time) && !s.motion.extra.tugBusy() && !s.other.extra.tugBusy() &&
                      !((consent | s.other.extra.consent) & E::Tow), "Both park offline and finish towing");
            if (bit == E::Actions) {
                check(s.efbReady(time), "Both enable EFB navigation first");
                s.actionUntil = time + 60;
            } else if (bit == E::ReverseCB) {
                const auto &capt = s.host ? s.motion.extra : s.other.extra;
                const auto &fo = s.host ? s.other.extra : s.motion.extra;
                check((consent & E::Pulls) && capt.pairedPulls(fo), "No CAPT pull interface or CB link off");
            } else if (bit == E::Doors)
                check(DoorSync::safe(s, time), "XP12 door commands require parked aircraft and engines off");
        } else if (bit == E::Actions)
            s.actionUntil = 0;
        if (bit == E::ReverseCB)
            cb.reset();
        if (bit == E::Doors)
            doors.reset();
        options ^= bit;
        s.motion.extra.options = options;
    }
    void toggle(Session &s, uint8_t feature, double time) {
        check(feature == ExtraSystems::Ground || feature == ExtraSystems::Faults ||
              feature == ExtraSystems::Pulls || feature == ExtraSystems::Align ||
              feature == ExtraSystems::Efb || feature == ExtraSystems::Tow || feature == ExtraSystems::Visual);
        if (!(consent & feature)) {
            check(s.live(time) && s.practice(), "Training requires both xPilot clients offline");
            check(s.motion.extra.parked && s.other.extra.parked, "Both park with parking brakes first");
            if (feature == ExtraSystems::Visual) {
                auto &fo = s.host ? s.other.extra : s.motion.extra;
                auto &cap = s.host ? s.motion.extra : s.other.extra;
                check(s.profile.ff() && fo.availableMeshes(cap), "No writable FO service graphics");
                check(!fo.tugBusy() && !cap.tugBusy(), "Finish the push first");
            }
            if (feature == ExtraSystems::Tow)
                check(Pushback::eligible(s), "CAPT control, matching BP, both ramps clear and tugs idle");
            if (feature == ExtraSystems::Align || feature == ExtraSystems::Efb)
                check(s.profile.ff(), "FF777 required");
            if (feature == ExtraSystems::Pulls) {
                auto &fo = s.host ? s.other.extra : s.motion.extra;
                auto &cap = s.host ? s.motion.extra : s.other.extra;
                check(s.profile.ff() && (fo.pairedPulls(cap) || cap.pairedPulls(fo)),
                      "FF CB positions are comparison only");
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
        if (feature == ExtraSystems::Visual || feature == ExtraSystems::Tow)
            unpaint(true);
        consent ^= feature;
        if (feature == ExtraSystems::Efb) {
            options &= ~ExtraSystems::Actions;
            s.actionUntil = 0;
        }
        if (feature == ExtraSystems::Pulls)
            options &= ~ExtraSystems::ReverseCB;
        s.motion.extra.consent = consent;
        s.motion.extra.options = options;
    }
    void read(Motion &m, double t, bool captain, bool peerRequested) {
        auto &e = m.extra;
        engines.read(e.engines,t,m.ground,captain);
        e.parked = m.ground && std::hypot(m.vel[0], m.vel[2]) < .4 && parking.scalar() && parking.get() > .95;
        e.consent = consent;
        e.options = options;
        e.webPort = captain ? webPort : 0;
        cb.read(e);
        doors.read(e);
        for (size_t i = 0; i < covers.size(); ++i)
            if (covers[i].scalar() && covers[i].get() == 1)
                e.openGuards |= uint16_t(1u << i);
        if (consent & ExtraSystems::Pulls) {
            e.mirroredCB = cb.mirrored.active;
            if (cb.pending < Breakers::count)
                e.mirroredCB[cb.pending / 32] |= 1u << (cb.pending % 32);
        }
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
            e.positions.set(i, v);
            // FF's hose meshes are hidden below .9. The spray uses
            // the opposite convention (1 = hidden). Never write to them.
            if ((i >= 18 && i <= 21) || (i >= 29 && i <= 34)) {
                if (v >= 0 && v <= 1)
                    e.ramp.mark(i, v >= .9);
            } else if (i == 26) {
                if (v == 0 || v == 1)
                    e.ramp.mark(i, v == 0);
            } else
                e.ramp.mark(i, std::abs(v) > .02);
        }
        for (size_t j = 0; j < graphics.size(); ++j) {
            auto &r = ground[serviceMeshes[j]];
            if (r.writable && (r.type & (xplmType_Float | xplmType_Double)))
                e.positions.meshes |= 1u << j;
        }
        for (size_t i = 0; i < damage.size(); ++i) {
            auto v = damage[i].get();
            // Sensor damage requires binary endpoints, never a partial animation.
            if (damage[i].scalar() && (i < 5 ? (v == 0 || v == 1) : (v >= 0 && v <= 4)))
                e.damage.mark(i, v > .5);
        }
        for (size_t i = 0; i < overhead.size(); ++i) {
            auto v = overhead[i].get();
            if (overhead[i].scalar() && v >= 0 && v <= 1)
                e.overhead.mark(i, v > .01);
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
        if (!s.timerWindow(time) || local.tugBusy() || peer.tugBusy() ||
            ((consent | peer.consent) & ExtraSystems::Tow)) {
            options &= ExtraSystems::ReverseCB | ExtraSystems::DamageFollow;
            doors.reset();
        }
        if (time >= s.actionUntil || !s.efbReady(time))
            options &= ~ExtraSystems::Actions;
        if (!(options & ExtraSystems::Actions))
            s.actionUntil = 0;
        local.options = options;
        // The general failure sampler runs at 4 Hz. Let it see a fresh
        // baseline after the dedicated link closes, even if an XP event
        // arrived just before either pilot withdrew consent.
        if (engines.armed || peer.engines.armed) engineGuardUntil=time+.6;
        engines.apply(s,time);
        applyDamage(s,time);
        if (paused(s, time)) {
            compared = false;
            cb.reset();
            if (monitoring && !(peer.consent & ExtraSystems::Faults))
                restore();
            return;
        }
        if (!s.live(time) || !s.practice()) {
            stop();
            local.consent = local.options = 0;
            local.webPort = 0;
            local.failures = {};
            return;
        }
        const auto shared = consent & peer.consent;
        if ((shared & ExtraSystems::Pulls) && s.profile.ff() &&
            (!s.host || (options & peer.options & ExtraSystems::ReverseCB)))
            cb.follow(s, time);
        else
            cb.reset();
        if (s.host)
            return;
        doors.follow(s, time);
        if ((shared & ExtraSystems::Ground) && !local.tugBusy() && !peer.tugBusy() &&
            !(shared & ExtraSystems::Tow) && local.parked && peer.parked && s.motion.ground &&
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
                if ((!engines.handles(i,time<engineGuardUntil) || owned.on(i)) && peer.failures.has(i) && prior.has(i) && prior.on(i) != peer.failures.on(i))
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
                if ((engines.handles(i,time<engineGuardUntil) && !owned.on(i)) || !peer.failures.has(i) || !prior.has(i) || prior.on(i) == peer.failures.on(i))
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
