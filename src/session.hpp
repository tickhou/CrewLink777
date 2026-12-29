#pragma once
#include "profiles.hpp"
#include "ff_exchange.hpp"
#include "ff_timers.hpp"
#include "radio.hpp"
#include "voice_check.hpp"
#include "efb_touch.hpp"
#include "ff_live_faults.hpp"
#include "fmc_mirror.hpp"
#include "shared_fmc.hpp"
#include "route.hpp"
#include "navdata.hpp"

namespace crew {
struct Event {
    unsigned id, phase;
    uint32_t prompt = 0;
    uint8_t unit = unknown; // local queue only, never sent on the wire
};
struct Change {
    unsigned id, stamp;
    float value;
};
struct Note {
    double when;
    string message;
};
// Local counters only. Never put key values, prompt hashes or route/user text in a report.
struct BugCounts {
    bool enabled = false;
    unsigned tx = 0, rx = 0, changed = 0, applied = 0, unavailable = 0, rejected = 0;
    std::array<unsigned, 3> blocked{};
    const char *sent = "-", *received = "-", *skipped = "-";
    static const char *group(const string &label) {
        if (label.rfind("CDU ", 0) == 0 && label.size() > 5) {
            int unit = cduExecUnit(label);
            if (unit >= 0)
                return unit == 0 ? "L_EXEC" : unit == 1 ? "R_EXEC" : "C_EXEC";
            return label[4] == 'L' ? "CDU_L" : label[4] == 'R' ? "CDU_R" : "CDU_C";
        }
        if (label.rfind("EFB ", 0) == 0)
            return "EFB";
        if (label.rfind("MCP ", 0) == 0)
            return "MCP";
        if (label.rfind("EFIS", 0) == 0)
            return "EFIS";
        return "PANEL";
    }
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
    BugCounts diagnostics;
    InputLimit limit;
    Link wire;
    Transfer route;
    FFReview snapshot, scenario, savedFmc;
    TimerShare timers;
    FFExchange exchange;
    bool exchangeSlot = false;
    bool timerWindow(double t) const {
        return profile.ff() && live(t) && practice() && motion.ground && other.ground &&
               motion.extra.parked && other.extra.parked;
    }
    bool exchangeWindow(double t) const {
        return timerWindow(t) && me.ff() && me.model == peer.model && me.version == peer.version &&
               me.xp == peer.xp && std::hypot(motion.vel[0], motion.vel[2]) < .4 &&
               std::hypot(other.vel[0], other.vel[2]) < .4;
    }
    void offerState(Bytes payload, double t) {
        check(host && exchangeWindow(t), "CAPT / park offline with matching XP and FF versions");
        exchange.offer(std::move(payload), t);
        note("FF state offered / waiting for FO", t);
    }
    void acceptState(double t) {
        check(!host && exchangeWindow(t), "FO / park offline with matching XP and FF versions");
        exchange.accept(t);
        note("FF state / receiving", t);
    }
    const Bytes &receivedState(double t) const {
        check(!host && exchangeWindow(t), "FF state unavailable");
        return exchange.received(t);
    }
    void confirmStateSaved(double t) {
        check(!host && exchangeWindow(t), "FF state unavailable");
        exchange.confirmSaved(t);
        note("FF state / saved locally", t);
    }
    void cancelState() { exchange.cancel(); }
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
    Navigation nav;
    Bytes earlyHello;
    bool host = false, helloSent = false, helloSeen = false, active = false;
    Timing clock;
    Pilot pilot, otherPilot;
    bool shareCallsign = false;
    Motion motion, other;
    Authority pf;
    Radio radio;
    VoiceCheck voice;
    EfbTouch touch;
    FFLiveFaults liveFaults;
    FmcMirror mirror;
    SharedFmc shared;
    // Host-only observation of the selected full native display. No raw
    // scratchpad data is conveyed by the shared keyboard protocol.
    uint32_t sharedStamp = 0;
    uint32_t remoteEntry = 0; // local expected echo of FO's input, never sent
    bool sharedEmpty = false;
    bool pairedKeys = false;
    double isolatedUntil = -1;
    int isolatedUnit = -1;
    bool sharedFlight(double t) const {
        return mirrorCapable() && live(t) && practice() && !pf.fo && !handingOver() &&
               !motion.extra.tugBusy() && !other.extra.tugBusy() &&
               !((motion.extra.consent | other.extra.consent) & ExtraSystems::Tow);
    }
    bool canStartKeys(double t) const {
        return sharedFlight(t) && exchangeWindow(t) && mirror.selected() >= 0 &&
               mirror.view(t) && shared.selected() < 0;
    }
    static bool onCdu(const string &label, int unit) {
        return unit >= 0 && unit < 3 && label.size() >= 7 && label.compare(0,4,"CDU ") == 0 &&
               label[4] == "LRB"[unit] && label[5] == ' ';
    }
    bool isolated(unsigned id, double t) const {
        if (!profile.ff() || id >= buttons.size()) return false;
        return onCdu(buttons[id].label, shared.selected()) ||
               (t < isolatedUntil && onCdu(buttons[id].label, isolatedUnit));
    }
    void endKeys(double t) {
        if (shared.selected() >= 0) {
            isolatedUnit = shared.selected();
            isolatedUntil = t + .5;
            shared.select(-1);
            note("Shared keys off / check both routes before transfer",t);
        }
        pairedKeys = false;
        remoteEntry = 0;
        sharedStamp = 0;
        sharedEmpty = false;
    }
    void startKeys(double t) {
        check(canStartKeys(t), "Both park offline with CAPT flying and display the same CDU");
        remoteEntry = 0;
        shared.select(mirror.selected());
        isolatedUnit = mirror.selected();
        pairedKeys = false;
        pf.requestedUntil = 0;
        cancelUnsentRequests();
        note("Shared keys / CAPT FMC and flight control",t);
    }
    void guardKeys(double t) {
        if (shared.selected() < 0) {
            if (pairedKeys) {
                isolatedUntil = t + .5;
                remoteEntry = 0;
                sharedStamp = 0;
                sharedEmpty = false;
                note("Shared keys ended / check CAPT CDU and both routes", t);
            }
            pairedKeys = false;
            return;
        }
        if (!sharedFlight(t) || shared.selected() != mirror.selected() ||
            !mirror.wants(unsigned(shared.selected()),t) ||
            (!pairedKeys && !exchangeWindow(t)) || (pairedKeys && !shared.paired(t))) {
            endKeys(t);
            return;
        }
        if (shared.paired(t)) pairedKeys = true;
    }
    bool queueKey(unsigned id, double t) {
        return !host && id < SharedFmc::keyCount && sharedFlight(t) && pairedKeys &&
               shared.selected() == mirror.selected() && shared.paired(t) &&
               shared.queue(id,t,mirror.view(t));
    }
    bool mirrorCapable() const {
        return profile.ff() && me.xp == 12 && peer.xp == 12 && me.model == peer.model && me.version == peer.version;
    }
    bool voiceLive(double t) const {
        return live(t) && (host ? pilot : otherPilot).mode == 1 && (host ? otherPilot : pilot).mode == 2;
    }
    bool touchWindow(double t) const {
        return me.xp == 12 && peer.xp == 12 && exchangeWindow(t) &&
               !motion.extra.tugBusy() && !other.extra.tugBusy() &&
               !((motion.extra.consent | other.extra.consent) & ExtraSystems::Tow);
    }
    void resetObservations() {
        savedFmc = {};
        voice.reset();
        touch.reset();
        liveFaults.reset();
        mirror.reset();
        shared.reset();
        remoteEntry = 0;
        sharedStamp = 0;
        sharedEmpty = pairedKeys = false;
    }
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
    // Expiring permissions are checked locally and against the most recent
    // peer state. Nothing is armed by joining or by prior session settings.
    double actionUntil = 0;
    bool optionReady(double t, uint8_t bit) const {
        return timerWindow(t) && !motion.extra.tugBusy() && !other.extra.tugBusy() &&
               !((motion.extra.consent | other.extra.consent) & ExtraSystems::Tow) &&
               (motion.extra.options & other.extra.options & bit);
    }
    bool guardReady(unsigned index, double t) const {
        if (!optionReady(t, ExtraSystems::Guarded) || index >= specs.size())
            return false;
        const auto &d = specs[index];
        if (d.guard == Datum::Cover)
            return true;
        for (size_t j = 0; j < std::size(ffGuards); ++j)
            if (d.label == ffGuards[j].selector)
                return motion.extra.openGuards & other.extra.openGuards & (1u << j);
        return false;
    }
    bool efbReady(double t, bool action = false) const {
        if (action && (t >= actionUntil || !optionReady(t, ExtraSystems::Actions)))
            return false;
        return profile.ff() && live(t) && practice() && motion.ground && other.ground &&
               motion.extra.parked && other.extra.parked && !motion.extra.tugBusy() && !other.extra.tugBusy() &&
               (motion.extra.consent & other.extra.consent & ExtraSystems::Efb);
    }
    bool allowed(unsigned id) const { return id < common.size() && common[id]; }
    unsigned key(unsigned id) const { return unsigned(specs.size()) + id; }
    void note(string s, double t) {
        history.push_front({t, std::move(s)});
        if (history.size() > 6)
            history.pop_back();
    }
    void stop() {
        rotaryBlockedUntil = {};
        isolatedUntil = -1;
        isolatedUnit = -1;
        exchange.reset();
        exchangeSlot = false;
        radio.reset();
        resetObservations();
        if (release)
            release();
        wire.stop();
        nav = {};
        actionUntil = 0;
        earlyHello.clear();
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
               int port = Port, uint16_t localSocks = 0) {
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
        wire.start(host, ip, code, t, port, localSocks);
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
        check(shared.selected() < 0,
              "End shared FMC keys on both seats and check both routes before transfer");
        check(!motion.extra.tugBusy() && !other.extra.tugBusy() &&
              !((motion.extra.consent | other.extra.consent) & ExtraSystems::Tow),
              "CAPT keeps control during pushback");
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
    void cancelUnsentRequests() {
        // A pause or stale link can arrive between the button and the next
        // send tick. Only clear the FO countdown if this request never left.
        if (requestFO)
            pf.requestedUntil = 0;
        requestFO = requestReturn = false;
    }
    std::array<double, 4> rotaryBlockedUntil{};
    bool rotaryReady(int dial, double t) const {
        return t >= rotaryBlockedUntil[dial] && motion.deck.canTurn(dial, other.deck);
    }
    void mcpTransition(unsigned id, unsigned phase, double t) {
        if (!profile.ff() || phase == 2)
            return;
        const auto &label = buttons[id].label;
        if (label == "MCP HdgTrk")
            rotaryBlockedUntil[0] = t + .25;
        if (label == "MCP IasMach" || label == "MCP SPD INTV")
            rotaryBlockedUntil[2] = t + .25;
        if (label == "MCP VsFpa" || label == "MCP Vs")
            rotaryBlockedUntil[3] = t + .25;
    }
    void command(unsigned i, unsigned phase, double t, uint32_t prompt = 0) {
        if (!live(t) || (!allowed(key(i)) && !partialButton(i)) || phase > 2)
            return;
        if (phase != 2 && isolated(i,t)) return;
        if (buttons.at(i).efbNav && phase != 2 && !efbReady(t, buttons[i].efbAction))
            return;
        if (buttons.at(i).groundHold && phase != 2 &&
            (phase != 1 || !flying() || handingOver() || !motion.ground || !other.ground))
            return;
        uint8_t unit = unknown;
        mcpTransition(i, phase, t);
        if (profile.ff() && isRotary(i) && phase != 2) {
            const int dial = int((i - rotaryStart) / 2);
            if (!rotaryReady(dial, t))
                return;
            unit = motion.deck.turnMode(dial);
        }
        check(events.size() < 64, "Too many simultaneous inputs");
        events.push_back({i, phase, prompt, unit});
    }
    void local(unsigned i, float value, double t) {
        if (!helloSeen || !allowed(i) || i >= specs.size() || motion.paused || other.paused)
            return;
        auto &reg = regs[i];
        const auto &d = specs[i];
        if (!d.valid(value))
            return;
        if (d.guard && (!guardReady(i, t) || !reg.initialized)) {
            // Establish a fresh local baseline when permission or cover
            // state changes. Never copy a preexisting guarded position.
            reg.initialized = guardReady(i, t);
            reg.observed = value;
            reg.quietUntil = 0;
            return;
        }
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
        if (me.ff())
            nav.encode(w);
        else if (me.checkXPNav())
            nav.encodeXP(w);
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
        motion.write(w, profile.engineCount());
        voice.mine.write(w);
        if (profile.ff()) {
            if (!touchWindow(t)) touch.reset();
            touch.outgoing(t).write(w);
            liveFaults.write(w, t, live(t) && practice());
        }
        edits.erase(std::remove_if(edits.begin(), edits.end(), [&](const Change &e) {
            return specs[e.id].guard && !guardReady(e.id, t);
        }), edits.end());
        w.u16(uint16_t(edits.size()));
        for (auto e : edits) {
            // Profile validation caps value slots at 256. Reserve the saved
            // byte per edit for full instrument and load snapshots.
            check(e.id < 256, "Invalid control slot");
            w.u8(uint8_t(e.id));
            w.u32(e.stamp);
            w.f(e.value);
        }
        // A handover invalidates pending ground holds but never a release.
        events.erase(std::remove_if(events.begin(), events.end(),
                                    [&](const Event &e) {
                                        if (e.phase != 2 && isolated(e.id,t)) return true;
                                        if (profile.ff() && isRotary(e.id) && e.phase != 2) {
                                            int dial = int((e.id - rotaryStart) / 2);
                                            return motion.deck.turnMode(dial) != e.unit || !rotaryReady(dial, t);
                                        }
                                        if (buttons[e.id].efbNav && e.phase != 2)
                                            return !efbReady(t, buttons[e.id].efbAction);
                                        return buttons[e.id].groundHold && e.phase != 2 &&
                                               (!flying() || handingOver() || !motion.ground ||
                                                !other.ground);
                                    }),
                     events.end());
        w.u16(uint16_t(events.size()));
        for (auto e : events) {
            // v14 reserves the high two bits for press/hold/release. Profiles
            // have fewer than 3900 commands. Keep room for full snapshots.
            check(e.id < 3900 && e.phase <= 2, "Invalid command phase");
            w.u16(uint16_t(e.id | (e.phase << 14)));
            w.u32(e.prompt);
        }
        wire.sendPacket(w.b);
        if (diagnostics.enabled) {
            diagnostics.changed += unsigned(edits.size());
            for (const auto &e : events)
                if (e.phase != 2) {
                    ++diagnostics.tx;
                    diagnostics.sent = BugCounts::group(buttons[e.id].label);
                }
        }
        events.clear();
        edits.clear();
        requestFO = requestReturn = false;
        lastSent = t;
        if (active) {
            bool busy = snapshot.pending || scenario.pending || savedFmc.pending || countdownPending;
            if (profile.ff() && practice() && live(t)) {
                auto sendReview = [&](FFReview &review, FFCheck::Kind kind) {
                    if (review.pending && t - review.sent < 1)
                        wire.sendPacket(review.local.encode(kind));
                    review.pending = false;
                };
                sendReview(snapshot, FFCheck::Snapshot);
                sendReview(scenario, FFCheck::Scenario);
                if (exchangeWindow(t))
                    sendReview(savedFmc, FFCheck::SavedFmc);
                if (host && timerWindow(t)) {
                    auto chunk = timers.next(t);
                    if (!chunk.empty()) {
                        busy = true;
                        wire.sendPacket(chunk);
                    }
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
            if (mirrorCapable() && live(t)) {
                auto display = mirror.next(host, t);
                if (!display.empty()) {
                    wire.sendPacket(display);
                    wipe(display);
                }
                guardKeys(t);
                auto keyboard = shared.next(host,t,mirror.view(t),sharedStamp,sharedEmpty);
                guardKeys(t);
                if (!keyboard.empty()) {
                    wire.sendPacket(keyboard);
                    wipe(keyboard);
                }
            }
            auto extra = route.next(host);
            if (!extra.empty())
                wire.sendPacket(extra);
            else if (!busy) {
                auto packet = exchange.next(host, t);
                if (!packet.empty()) {
                    wire.sendPacket(packet);
                    wipe(packet);
                }
            }
        }
    }
    void receive(Reader &r, double t) {
        unsigned kind = r.u8();
        if (kind == 1 && !helloSeen) {
            peer = {r.str(), r.str(), int(r.u8())};
            me.compatible(peer);
            if (me.ff())
                nav.match(r, me.xp == peer.xp);
            else if (me.checkXPNav())
                nav.matchXP(r);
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
                for (size_t i = 0; i < specs.size(); ++i)
                    if (specs[i].guard == Datum::Protected && (!i || !common[i - 1]))
                        common[i] = 0;
                for (size_t i = 0; i < specs.size(); ++i)
                    if (common[i] && ffLatch(specs[i].label))
                        for (size_t j = 0; j < buttons.size(); ++j)
                            if (buttons[j].button == "1-sim/ckpt/" + specs[i].label + "/anim")
                                partial[j] = 0;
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
        if (active && profile.ff() && kind >= FFExchange::Offer && kind <= FFExchange::Cancel) {
            check(exchangeSlot, "FF state rate exceeded");
            exchangeSlot = false;
            auto previous = exchange.stage;
            exchange.receive(kind, r, host, exchangeWindow(t), t);
            if (previous != exchange.stage) {
                if (exchange.stage == FFExchange::Offered)
                    note("CAPT offers an FF state / review before receiving", t);
                if (exchange.stage == FFExchange::Ready)
                    note(host ? "FO received FF state / pending save" : "FF state received / review before saving", t);
                if (exchange.stage == FFExchange::Saved)
                    note("FO saved FF state", t);
                if (exchange.stage == FFExchange::Idle)
                    note("FF state transfer cancelled", t);
            }
            return;
        }
        if (active && mirrorCapable() && kind == 17) {
            limit.consume(t, 0, 0);
            guardKeys(t);
            shared.receive(r,host,t,mirror.view(t),sharedStamp);
            if (!live(t)) shared.reset();
            guardKeys(t);
            return;
        }
        if (active && mirrorCapable() && kind == 16) {
            limit.consume(t, 0, 0);
            mirror.receive(r, host, t);
            if (!live(t)) mirror.reset();
            return;
        }
        if (active && profile.ff() && kind == FFCheck::SavedFmc) {
            if (!exchangeWindow(t)) {
                FFCheck::read(r, FFCheck::SavedFmc);
                return;
            }
            savedFmc.accept(r, FFCheck::SavedFmc, t);
            note(savedFmc.result(FFCheck::SavedFmc, t), t);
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
            timers.accept(r, t, timerWindow(t));
            if (timers.plan.active() && (!exchangeWindow(t) || me.xp != 12))
                timers = {};
            if (timers.ready(t))
                note(timers.plan.active() ? "FF exercise / " + timers.plan.label() :
                                             "FF timers received / review before saving", t);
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
            if (kind == 3 && route.plan.ready())
                nav.requirePlanFor(route.plan.cycle, me);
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
        auto m = Motion::read(r, profile.engineCount());
        auto v = VoiceCheck::State::read(r);
        EfbFrame ef{};
        if (profile.ff()) {
            ef = EfbFrame::read(r);
            liveFaults.read(r, t);
        }
        for (const auto &move : m.deck.moves)
            check(!move.stamp ||
                      (move.stamp % 2 == unsigned(!host) && (!move.automatic || (!host && profile.ff()))),
                  "Invalid selector owner");
        auto n = r.u16();
        check(n <= 256);
        std::vector<Change> updates;
        for (unsigned j = 0; j < n; j++) {
            auto id = r.u8(), stamp = r.u32();
            auto v = r.f(-1e6, 1e6);
            check(id < specs.size() && allowed(id) && specs[id].valid(v) && stamp > 1 &&
                  stamp < 0x7fffffffu && (stamp % 2) == unsigned(!host));
            updates.push_back({id, stamp, v});
        }
        n = r.u16();
        check(n <= 64);
        std::vector<Event> inputs;
        for (unsigned j = 0; j < n; j++) {
            const unsigned packed = r.u16(), id = packed & 0x3fff, phase = packed >> 14;
            check(id < buttons.size() && (allowed(key(id)) || partialButton(id)) && phase <= 2);
            auto prompt = r.u32();
            int slot = cduSlot(buttons[id].label);
            check(!prompt || (profile.ff() && phase != 2 &&
                              (cduExecUnit(buttons[id].label) >= 0 ||
                               (slot >= 0 && (prompt <= 5 || (slot >= 24 && (prompt & 0x80000000u)))))),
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
            const auto &before = other.extra, &after = m.extra;
            const string seat = host ? "FO / " : "CAPT / ";
            if (before.bridge.stage != after.bridge.stage && after.bridge.stage != BridgeState::Missing)
                note(seat + "Bridge " + after.bridge.label(), t);
            if (before.bp.has(TugState::Attached) != after.bp.has(TugState::Attached))
                note(seat + (after.bp.has(TugState::Attached) ? "Tug attached" : "Tug separated"), t);
            auto changed = [&](const auto &prior, const auto &current, auto names) {
                auto d = prior.compare(current);
                if (d.different)
                    note(seat + names[d.first] + (current.on(d.first) ? " ON" : " OFF"), t);
            };
            if (motion.ground && m.ground)
                changed(before.ramp, after.ramp, groundLabels);
            if (!profile.ff()) {
                changed(before.cautions, after.cautions, cautionNames);
                changed(before.damage, after.damage, damageNames);
                changed(before.breakers, after.breakers, breakerNames);
            }
            for (int i = 0; i < 4; i++)
                if (other.dials[i] != m.dials[i] &&
                    (!profile.ff() || (m.deck.available(i) && m.deck.commonUnits(i, other.deck) &&
                                       m.deck.targetValid(i, m.dials[i])))) {
                    char dial[80];
                    snprintf(dial, sizeof dial, "%s  /  %s %g%s", host ? "FO panel" : "CAPT panel",
                             m.deck.targetLabel(i), double(m.dials[i]), i == 3 && m.deck.fpa() ? " deg" : "");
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
        exchangeSlot = true;
        exchange.guard(exchangeWindow(t), t);
        if (!active) {
            active = true;
            note("Paired / CAPT has control", t);
            if (me.xp != peer.xp)
                note("Mixed XP versions / experimental", t);
        }
        voice.receive(v, voiceLive(t), t);
        if (touchWindow(t)) touch.receive(ef, t);
        else touch.reset();
        if (profile.ff()) {
            auto msg = liveFaults.update((host ? motion : other).extra, (host ? other : motion).extra,
                                         t, live(t));
            if (!msg.empty()) note(msg, t);
        }
        if (host) {
            check(epoch >= acknowledged && epoch <= pf.epoch, "Invalid authority");
            if (handingOver() && epoch == pf.epoch)
                note("FO has control", t);
            acknowledged = epoch;
            if (epoch == pf.epoch)
                check(bool(fo) == pf.fo, "Conflicting control owner");
            if (epoch == pf.epoch && live(t)) {
                if (request == 1 && !pf.fo && shared.selected() < 0) {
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
            if (specs[e.id].guard && !guardReady(e.id, t))
                continue;
            auto &reg = regs[e.id];
            bool first = !reg.revision && !specs[e.id].guard;
            if (reg.receive(e.stamp, e.value, t)) {
                set(e.id, e.value);
                if (diagnostics.enabled)
                    ++diagnostics.applied;
                if (!first) {
                    note(who + valueLabel(specs[e.id], e.value), t);
                }
            }
        }
        // A mode key and a rotary command may arrive in either order within one frame.
        for (auto e : inputs)
            mcpTransition(e.id, e.phase, t);
        for (auto e : inputs) {
            if (profile.ff() && isRotary(e.id) && e.phase != 2) {
                int dial = int((e.id - rotaryStart) / 2);
                if (!rotaryReady(dial, t)) {
                    if (diagnostics.enabled)
                        ++diagnostics.rejected;
                    note("CHECK MCP / rotary blocked", t);
                    continue;
                }
            }
            if (buttons[e.id].efbNav && e.phase != 2 && !efbReady(t, buttons[e.id].efbAction))
                continue;
            if (buttons[e.id].groundHold && e.phase != 2 &&
                (e.phase != 1 || flying() || !live(t) || epoch != pf.epoch || !motion.ground || !m.ground))
                continue;
            if (e.phase != 2 && isolated(e.id,t)) continue;
            if (profile.ff() && e.phase != 2 && allowPrompt && !allowPrompt(e.id, e.prompt)) {
                if (diagnostics.enabled) {
                    ++diagnostics.rejected;
                    diagnostics.skipped = BugCounts::group(buttons[e.id].label);
                    int unit = cduExecUnit(buttons[e.id].label);
                    if (unit >= 0)
                        ++diagnostics.blocked[size_t(unit)];
                }
                note(cduExecUnit(buttons[e.id].label) >= 0 ? "CHECK CDU / EXEC blocked"
                                                          : "CHECK CDU / different key labels", t);
                continue;
            }
            if (partialButton(e.id) && availability[key(e.id)] == 2) {
                if (e.phase != 2) {
                    if (diagnostics.enabled) {
                        ++diagnostics.unavailable;
                        diagnostics.skipped = BugCounts::group(buttons[e.id].label);
                    }
                    note(who + buttons[e.id].label + " / NO COMMAND", t);
                }
                continue;
            }
            press(e.id, e.phase);
            if (diagnostics.enabled && e.phase != 2) {
                ++diagnostics.rx;
                diagnostics.received = BugCounts::group(buttons[e.id].label);
            }
            if (e.phase != 2)
                note(who + buttons[e.id].label, t);
        }
    }
    template <class Sample> void tick(double t, Sample sample) {
        tick(t, sample, [] {});
    }
    template <class Sample, class OnHello> void tick(double t, Sample sample, OnHello onHello) {
        if (!wire.open())
            return;
        try {
            exchange.guard(exchangeWindow(t), t);
            radio.tick(host, live(t), t);
            if (!live(t) && active) {
                resetObservations();
                check(events.empty() && edits.empty(), "Control queue suspended. Local control");
                cancelUnsentRequests();
            }
            if (active) {
                check(t - clock.last < 1.4, "Link timeout. Local control");
                if (!clock.fresh(t) && release)
                    release();
            }
            // Keep authentication moving during disk I/O. Only one bounded
            // hello may arrive before local navigation data is ready.
            const bool scanning = !nav.readyFor(me);
            auto deliver = [&](Reader &r) {
                const bool waiting = !helloSeen;
                receive(r, t);
                if (waiting && helloSeen)
                    onHello();
            };
            if (!scanning && !earlyHello.empty()) {
                Reader r{earlyHello};
                deliver(r);
                earlyHello.clear();
            }
            wire.poll(t, [&](Reader &r) {
                if (!scanning)
                    return deliver(r);
                check(earlyHello.empty() && r.u8() == 1, "Unexpected data during navigation check");
                earlyHello = r.b.substr(r.pos - 1); // Skip the wire sequence number.
                r.pos = r.b.size();
            });
            if (active && !live(t)) {
                cancelUnsentRequests();
                resetObservations();
            }
            if (!wire.paired())
                return;
            if (readyTime < 0)
                readyTime = t;
            if (!active)
                check(t - readyTime < ((me.ff() || me.checkXPNav()) ? 120 : 8), "Preflight timeout");
            if (scanning)
                return;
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
                guardKeys(t);
                sample();
                if (!exchangeWindow(t))
                    savedFmc = {};
                exchange.guard(exchangeWindow(t), t);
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
