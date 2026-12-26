#pragma once
#include "profiles.hpp"
#include "ff_timers.hpp"
#include "radio.hpp"
#include "route.hpp"

namespace crew {
struct Event {
    unsigned id, phase;
    uint32_t prompt = 0;
};
struct Change {
    unsigned id, stamp;
    float value;
};
struct Note {
    double when;
    string message;
};
inline string valueLabel(const Datum &d, float v) {
    if (d.label == "GEAR")
        return v ? "GEAR DOWN" : "GEAR UP";
    char buf[48];
    if (d.label.find("COM") == 0)
        snprintf(buf, sizeof buf, "%s %.3f", d.label.c_str(), v / 1000.);
    else if (d.label == "SQUAWK")
        snprintf(buf, sizeof buf, "SQUAWK %04d", int(v));
    else
        snprintf(buf, sizeof buf, "%s %g", d.label.c_str(), double(v));
    return buf;
}
// Keep main-thread work bounded even when a paired peer misbehaves.
struct InputLimit {
    double last = -1, changes = 384, buttons = 128, frames = 48;
    void consume(double t, unsigned values, unsigned actions) {
        double dt = last < 0 ? 0 : std::clamp(t - last, 0., 1.);
        last = t;
        changes = std::min(384., changes + dt * 480) - values;
        buttons = std::min(128., buttons + dt * 180) - actions;
        frames = std::min(48., frames + dt * 60) - 1;
        check(changes >= 0 && buttons >= 0 && frames >= 0, "Input rate exceeded. Local control");
    }
};
struct Session {
    InputLimit limit;
    Link wire;
    Transfer route;
    FFReview snapshot, scenario;
    TimerShare timers;
    bool timerWindow(double t) const {
        return profile.ff() && live(t) && practice() && motion.ground && other.ground &&
               motion.extra.parked && other.extra.parked;
    }
    double activateAt = -100;
    bool countdownPending = false;
    bool scenarioMatches(double t) const {
        return live(t) && practice() && profile.ff() && scenario.fresh(t) &&
               scenario.local.id == scenario.peer.id;
    }
    void countdown(double t) {
        check(host && scenarioMatches(t) && activateAt + 8 < t,
              "Compare saved FF scenarios on both seats first");
        activateAt = t + 5;
        countdownPending = true;
    }
    string drillCue(double t) const {
        if (!scenarioMatches(t) || activateAt + 2 < t)
            return {};
        if (t >= activateAt)
            return "FF EFB / ACTIVATE now";
        return "FF EFB / ACTIVATE in " + std::to_string(int(std::ceil(activateAt - t)));
    }
    Identity me, peer;
    bool host = false, helloSent = false, helloSeen = false, active = false;
    Timing clock;
    Pilot pilot, otherPilot;
    bool shareCallsign = false;
    Motion motion, other;
    Authority pf;
    Radio radio;
    double lastSent = -1, readyTime = -1;
    Identity profile{"B772", "020000", 12};
    std::vector<Datum> specs = fields();
    std::vector<Action> buttons = actions();
    void selectProfile(const Identity &id) {
        check(!wire.open(), "Disconnect before changing aircraft");
        id.validate();
        auto nextFields = aircraftFields(id);
        auto nextButtons = aircraftActions(id);
        check(nextFields.size() <= 256 && nextFields.size() + nextButtons.size() < 3900,
              "Aircraft profile exceeds protocol limits");
        profile = id;
        specs = std::move(nextFields);
        buttons = std::move(nextButtons);
    }
    std::vector<Register> regs;
    Bytes availability, common, partial;
    bool partialButton(unsigned id) const { return id < partial.size() && partial[id]; }
    std::deque<Note> history;
    std::vector<Event> events;
    std::vector<Change> edits;
    bool requestFO = false, requestReturn = false;
    std::function<void(unsigned, float)> set;
    std::function<void(unsigned, unsigned)> press;
    std::function<bool(unsigned, uint32_t)> allowPrompt;
    std::function<void()> release;
    uint32_t acknowledged = 0;
    // Never follow frames from the monitoring seat before it acknowledges the grant.
    bool handingOver() const { return host && pf.fo && acknowledged != pf.epoch; }
    bool flying() const { return pf.flying(host) || handingOver(); }
    bool practice() const { return pilot.mode <= 0 && otherPilot.mode <= 0; }
    string pttStatus() const { return (practice() ? "DRY / " : "") + radio.label(host); }
    bool live(double t) const { return active && clock.fresh(t) && !motion.paused && !other.paused; }
    bool allowed(unsigned id) const { return id < common.size() && common[id]; }
    unsigned key(unsigned id) const { return unsigned(specs.size()) + id; }
    void note(string s, double t) {
        history.push_front({t, std::move(s)});
        if (history.size() > 6)
            history.pop_back();
    }
    void stop() {
        radio.reset();
        if (release)
            release();
        wire.stop();
        route = {};
        snapshot = {};
        scenario = {};
        timers = {};
        activateAt = -100;
        countdownPending = false;
        active = helloSent = helloSeen = requestFO = requestReturn = false;
        clock = {};
        limit = {};
        pf = {};
        acknowledged = 0;
        peer = {};
        otherPilot = {};
        history.clear();
        other = {};
        events.clear();
        edits.clear();
        common.clear();
        partial.clear();
        regs.clear();
        lastSent = readyTime = -1;
    }
    void start(bool captain, const string &ip, const string &code, Identity identity, Bytes caps, double t,
               int port = Port) {
        stop();
        identity.validate();
        if (profile.ff())
            check(identity.ff(), "Select the matching aircraft profile");
        else
            profile.compatible(identity);
        me = identity;
        check(caps.size() == specs.size() + buttons.size(), "Profile size mismatch");
        availability = std::move(caps);
        regs.resize(specs.size());
        host = captain;
        history.clear();
        wire.start(host, ip, code, t, port);
    }
    void takeControl(double t) {
        check(host && active, "Captain only");
        if (!pf.fo)
            return;
        pf.transfer(false, t);
        note("CAPT has control", t);
    }
    void control(double t) {
        if (host && pf.fo) {
            takeControl(t);
            return;
        }
        check(live(t), "Check pause or link quality");
        if (host) {
            pf.transfer(!pf.fo, t);
            note(pf.fo ? "Waiting for FO confirmation" : "CAPT has control", t);
        } else if (pf.fo) {
            requestReturn = true;
        } else {
            pf.request(t);
            requestFO = true;
        }
    }
    void command(unsigned i, unsigned phase, double t, uint32_t prompt = 0) {
        if (!live(t) || (!allowed(key(i)) && !partialButton(i)) || phase > 2)
            return;
        if (buttons.at(i).groundHold && phase != 2 &&
            (phase != 1 || !flying() || handingOver() || !motion.ground || !other.ground))
            return;
        check(events.size() < 64, "Too many simultaneous inputs");
        events.push_back({i, phase, prompt});
    }
    void local(unsigned i, float value, double t) {
        if (!helloSeen || !allowed(i) || i >= specs.size() || motion.paused || other.paused)
            return;
        auto &reg = regs[i];
        const auto &d = specs[i];
        if (!d.valid(value))
            return;
        if (!reg.initialized && host && !reg.revision) {
            reg = {3, value, 0, true};
            edits.push_back({i, 3, value});
        } else if (!live(t)) {
            if (!host && reg.revision == 0)
                return;
            reg.observed = value;
            reg.initialized = true;
        } else if (reg.edit(host, value, t, d)) {
            edits.push_back({i, reg.revision, value});
        }
        check(edits.size() <= 256, "Control backlog");
    }
    void hello() {
        Writer w;
        w.u8(1);
        w.str(me.model);
        w.str(me.version);
        w.u8(uint8_t(me.xp));
        w.b += mappingId(specs, buttons);
        w.u16(uint16_t(availability.size()));
        w.b += availability;
        wire.sendPacket(w.b);
        helloSent = true;
    }
    void frame(double t) {
        Writer w;
        w.u8(2);
        w.d(t);
        w.d(std::max(0., clock.remoteTime));
        w.u32(pf.epoch);
        w.u8(pf.fo);
        w.u8(requestFO ? 1 : requestReturn ? 2 : 0);
        radio.frame(host).write(w);
        // The peer needs only the role for duplicate-aircraft protection.
        // Crew PTT checks the local login even when sharing a callsign is off.
        Pilot{pilot.mode, shareCallsign && pilot.mode > 0 ? pilot.call : string{}}.encode(w);
        motion.write(w);
        w.u16(uint16_t(edits.size()));
        for (auto e : edits) {
            w.u16(uint16_t(e.id));
            w.u32(e.stamp);
            w.f(e.value);
        }
        // A handover invalidates pending ground holds but never a release.
        events.erase(std::remove_if(events.begin(), events.end(),
                                    [&](const Event &e) {
                                        return buttons[e.id].groundHold && e.phase != 2 &&
                                               (!flying() || handingOver() || !motion.ground ||
                                                !other.ground);
                                    }),
                     events.end());
        w.u16(uint16_t(events.size()));
        for (auto e : events) {
            w.u16(uint16_t(e.id));
            w.u8(uint8_t(e.phase));
            w.u32(e.prompt);
        }
        wire.sendPacket(w.b);
        events.clear();
        edits.clear();
        requestFO = requestReturn = false;
        lastSent = t;
        if (active) {
            if (profile.ff() && practice() && live(t)) {
                auto sendReview = [&](FFReview &review, FFCheck::Kind kind) {
                    if (review.pending && t - review.sent < 1)
                        wire.sendPacket(review.local.encode(kind));
                    review.pending = false;
                };
                sendReview(snapshot, FFCheck::Snapshot);
                sendReview(scenario, FFCheck::Scenario);
                if (host && timerWindow(t)) {
                    auto chunk = timers.next(t);
                    if (!chunk.empty())
                        wire.sendPacket(chunk);
                }
                if (countdownPending && host && scenarioMatches(t) && activateAt > t + 4.5) {
                    Writer cue;
                    cue.u8(7);
                    cue.b += scenario.local.id;
                    cue.f(float(activateAt - t));
                    wire.sendPacket(cue.b);
                }
                countdownPending = false;
            }
            auto extra = route.next(host);
            if (!extra.empty())
                wire.sendPacket(extra);
        }
    }
    void receive(Reader &r, double t) {
        unsigned kind = r.u8();
        if (kind == 1 && !helloSeen) {
            peer = {r.str(), r.str(), int(r.u8())};
            me.compatible(peer);
            check(r.bytes(32) == mappingId(specs, buttons), "Different cockpit control maps");
            check(r.u16() == availability.size(), "Different plugin builds");
            common = r.bytes(availability.size());
            r.end();
            // 1 is executable. 2 can observe the local push animation only.
            // Do not count asymmetric bindings as fully shared controls.
            partial.assign(buttons.size(), 0);
            for (size_t i = 0; i < common.size(); ++i) {
                auto remote = uint8_t(common[i]), local = uint8_t(availability[i]);
                bool button =
                    profile.ff() && i >= specs.size() && !buttons.at(i - specs.size()).button.empty();
                check(remote <= 1 || (button && remote == 2), "Invalid control mask");
                if (button && remote && local && (remote == 2 || local == 2))
                    partial[i - specs.size()] = 1;
                common[i] = (remote == 1 && local == 1);
            }
            if (profile.ff()) {
                // Prefer the actual FF lever when both builds export it.
                if (common[6])
                    common[8] = 0;
                if (common[7])
                    common[9] = 0;
                preferFFControls(specs, buttons, common);
                // Two aliases may watch a single physical push. Prefer the
                // common command, then a unique observed source per animation.
                std::unordered_map<string, unsigned> seen;
                for (unsigned i = 0; i < buttons.size(); ++i)
                    if (allowed(key(i)) && !buttons[i].button.empty())
                        seen.emplace(buttons[i].button, i);
                for (unsigned i = unsigned(buttons.size()); i > 0; --i)
                    if (partial[i - 1] && !seen.emplace(buttons[i - 1].button, i - 1).second)
                        partial[i - 1] = 0;
            }
            helloSeen = true;
            return;
        }
        if (active && profile.ff() && (kind == FFCheck::Snapshot || kind == FFCheck::Scenario)) {
            auto type = FFCheck::Kind(kind);
            auto &review = type == FFCheck::Snapshot ? snapshot : scenario;
            if (!practice() || !live(t)) {
                FFCheck::read(r, type);
                return;
            }
            review.accept(r, type, t);
            note("FF / " + review.result(type, t), t);
            return;
        }
        if (active && profile.ff() && !host && kind == 8) {
            if (timerWindow(t)) {
                timers.accept(r, t);
                if (timers.ready(t))
                    note("FF timers received / review before saving", t);
            }
            return;
        }
        if (active && profile.ff() && !host && kind == 7) {
            auto match = r.bytes(32);
            auto delay = r.f(4.4f, 5.1f);
            r.end();
            if (scenarioMatches(t) && match == scenario.local.id && activateAt + 8 < t)
                activateAt = t + delay - std::min(.5, clock.rtt * .5 + clock.lag);
            return;
        }
        if (active && (kind == 3 || kind == 4)) {
            route.receive(kind, r, host, t);
            if (!route.notice.empty())
                note(route.notice, t);
            return;
        }
        check(helloSeen && kind == 2);
        double sent = r.d(0, 1e12), echo = r.d(0, 1e12);
        unsigned epoch = r.u32(), fo = r.u8(), request = r.u8();
        check(fo < 2 && request < 3 && (host || request == 0));
        auto speech = RadioFrame::read(r);
        auto p = Pilot::read(r);
        auto m = Motion::read(r);
        for (const auto &move : m.deck.moves)
            check(!move.stamp ||
                      (move.stamp % 2 == unsigned(!host) && (!move.automatic || (!host && profile.ff()))),
                  "Invalid selector owner");
        auto n = r.u16();
        check(n <= 256);
        std::vector<Change> updates;
        for (unsigned j = 0; j < n; j++) {
            auto id = r.u16(), stamp = r.u32();
            auto v = r.f(-1e6, 1e6);
            check(id < specs.size() && allowed(id) && specs[id].valid(v) && stamp > 1 &&
                  stamp < 0x7fffffffu && (stamp % 2) == unsigned(!host));
            updates.push_back({id, stamp, v});
        }
        n = r.u16();
        check(n <= 64);
        std::vector<Event> inputs;
        for (unsigned j = 0; j < n; j++) {
            auto id = r.u16(), phase = r.u8();
            check(id < buttons.size() && (allowed(key(id)) || partialButton(id)) && phase <= 2);
            auto prompt = r.u32();
            int slot = cduSlot(buttons[id].label);
            check(!prompt || (profile.ff() && phase != 2 && slot >= 0 &&
                              (prompt <= 5 || (slot >= 24 && (prompt & 0x80000000u)))),
                  "Invalid uplink key");
            inputs.push_back({id, phase, prompt});
        }
        r.end();
        check((host ? p : pilot).mode != 1, "FO must disconnect xPilot Pilot mode");
        limit.consume(t, unsigned(updates.size()), unsigned(inputs.size()));
        motion.checkDistance(m, !active);
        if (!active)
            check(!motion.paused && !m.paused, "Unpause before pairing");
        if (motion.paused || m.paused)
            check(inputs.empty() && updates.empty(), "Input while paused. Re-pair while parked");
        clock.sample(t, sent, echo);
        if (active && clock.fresh(t)) {
            const char *labels[] = {"HDG", "ALT", "SPD", "V/S"};
            for (int i = 0; i < 4; i++)
                if (other.dials[i] != m.dials[i]) {
                    char dial[80];
                    snprintf(dial, sizeof dial, "%s  /  %s %g", host ? "FO panel" : "CAPT panel", labels[i],
                             double(m.dials[i]));
                    if (!history.empty() && history.front().message.find(" panel  /  ") != string::npos &&
                        t - history.front().when < .25)
                        history.pop_front();
                    note(dial, t);
                }
        }
        other = m;
        if (p.mode != otherPilot.mode || p.call != otherPilot.call)
            radio.cancel(host);
        otherPilot = p;
        if (!active) {
            active = true;
            note("Paired / CAPT has control", t);
            if (me.xp != peer.xp)
                note("Mixed XP versions / experimental", t);
        }
        if (host) {
            check(epoch >= acknowledged && epoch <= pf.epoch, "Invalid authority");
            if (handingOver() && epoch == pf.epoch)
                note("FO has control", t);
            acknowledged = epoch;
            if (epoch == pf.epoch)
                check(bool(fo) == pf.fo, "Conflicting control owner");
            if (epoch == pf.epoch && live(t)) {
                if (request == 1 && !pf.fo) {
                    pf.request(t);
                    note("FO requests control", t);
                }
                if (request == 2 && pf.fo) {
                    pf.transfer(false, t);
                    note("CAPT has control", t);
                }
            }
        } else {
            if (epoch != pf.epoch)
                note(fo ? "FO has control" : "CAPT has control", t);
            // A grant can be cancelled by an immediate captain takeover
            // before the next transmit tick. Both changes then share a frame.
            if (!fo && !pf.fo && epoch == pf.epoch + 2 && pf.requestedUntil > 0) {
                pf.epoch = epoch;
                pf.requestedUntil = 0;
            } else {
                pf.observe(fo, epoch);
            }
        }
        if (!clock.fresh(t)) {
            check(inputs.empty() && updates.empty(), "Late input. Re-pair while parked");
            return;
        }
        radio.receive(host, speech, live(t));
        auto who = host ? "FO  /  " : "CAPT  /  ";
        for (auto e : updates) {
            auto &reg = regs[e.id];
            bool first = !reg.revision;
            if (reg.receive(e.stamp, e.value, t)) {
                set(e.id, e.value);
                if (!first) {
                    note(who + valueLabel(specs[e.id], e.value), t);
                }
            }
        }
        for (auto e : inputs) {
            if (buttons[e.id].groundHold && e.phase != 2 &&
                (e.phase != 1 || flying() || !live(t) || epoch != pf.epoch || !motion.ground || !m.ground))
                continue;
            if (profile.ff() && e.phase != 2 && allowPrompt && !allowPrompt(e.id, e.prompt)) {
                note("CHECK CDU / different key labels", t);
                continue;
            }
            if (partialButton(e.id) && availability[key(e.id)] == 2) {
                if (e.phase != 2) {
                    note(who + buttons[e.id].label + " / NO COMMAND", t);
                }
                continue;
            }
            press(e.id, e.phase);
            if (e.phase != 2)
                note(who + buttons[e.id].label, t);
        }
    }
    template <class Sample> void tick(double t, Sample sample) {
        if (!wire.open())
            return;
        try {
            radio.tick(host, live(t), t);
            if (!live(t) && active) {
                check(events.empty() && edits.empty(), "Control queue suspended. Local control");
                requestFO = requestReturn = false;
            }
            if (active) {
                check(t - clock.last < 1.4, "Link timeout. Local control");
                if (!clock.fresh(t) && release)
                    release();
            }
            wire.poll(t, [&](Reader &r) { receive(r, t); });
            if (!wire.paired())
                return;
            if (readyTime < 0)
                readyTime = t;
            if (!active)
                check(t - readyTime < 8, "Preflight timeout");
            if (!helloSent)
                hello();
            if (helloSeen) {
                check((host ? otherPilot : pilot).mode != 1, "FO must disconnect xPilot Pilot mode");
                if (!timerWindow(t))
                    timers = {};
                if (!live(t) || !practice()) {
                    activateAt = -100;
                    countdownPending = false;
                    snapshot.pending = scenario.pending = false;
                    if (!practice()) {
                        snapshot = {};
                        scenario = {};
                    }
                }
                sample();
                if (t - lastSent >= 1. / 30. - .0001)
                    frame(t);
            }
            wire.flush();
        } catch (...) {
            stop();
            throw;
        }
    }
};
} // namespace crew
