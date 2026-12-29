#pragma once
#include "fmc_mirror.hpp"
#include "identity.hpp"
#include <functional>

namespace crew {
// Optional input channel for one CAPT CDU. The authenticated, ordered link
// carries only a fixed key ID and a single-use reference to a recent host
// advertisement. The caller enforces simulator mode and maps IDs locally.
struct SharedFmc {
    using Page = FmcMirror::Page;
    static constexpr unsigned keyCount = 64;
    std::function<bool(unsigned unit, unsigned key, uint32_t raw)> apply;

  private:
    enum Type : uint8_t { Captain, Officer, Stroke };
    enum Outcome : uint8_t { None, Sent, Refused };
    static constexpr double beat = .25, lease = 1.5, grantLife = 1., debounce = .12;
    // Echoed local send times bound age without comparing different clocks.
    struct Receipt {
        uint32_t serial = 0;
        double when = -1;
        bool grant = false;
    };
    std::array<Receipt, 16> sent{};
    struct Pending {
        int key = -1;
        uint32_t grant = 0, serial = 0;
        double queued = -1;
        Bytes digest;
    } request;
    int local = -1, remote = -1;
    uint32_t epoch = 0, serial = 0, peerEpoch = 0, peerSerial = 0;
    double lastPeer = -1, echoed = -1, lastSent = -1, lastClock = -1;
    bool dirty = false, confirmed = false;
    // hostRaw is a local comparison over the complete display including
    // scratchpad. Neither this checksum nor the scratchpad goes on the wire.
    uint32_t hostRaw = 0, grant = 0, ack = 0;
    Bytes visible;
    bool empty = false;
    Outcome reply = None;
    unsigned successes = 0, failures = 0;
    int lastKey = -1;
    double handled = -1;
    bool timedOut = false;

    static bool fresh(double t, double since, double ttl) {
        return since >= 0 && t >= since && t - since < ttl;
    }
    static Bytes digest(const Page *p) {
        if (!p) return {};
        Bytes frame(p->symbols.data(), FmcMirror::visible);
        for (const auto *attr : {&p->colors, &p->sizes, &p->effects})
            frame.append(reinterpret_cast<const char *>(attr->data()), FmcMirror::visible);
        return fingerprint(frame);
    }
    void revoke() {
        for (auto &r : sent) r.grant = false;
        hostRaw = grant = 0;
        visible.clear();
        empty = false;
    }
    void record(bool ok, int key, double t) {
        if (ok) ++successes;
        else ++failures;
        handled = t;
        lastKey = ok ? key : -1;
        request = {};
        revoke();
    }
    void expire(double t) {
        if (!std::isfinite(t) || t < lastClock || (confirmed && !paired(t)) ||
            (pending() && !fresh(t, request.queued, lease))) {
            const bool uncertain = request.serial != 0;
            select(-1);
            timedOut = uncertain;
        }
        lastClock = t;
    }
    void acknowledge(uint32_t id, unsigned key, bool ok, double t) {
        record(ok, int(key), t);
        ack = id;
        reply = ok ? Sent : Refused;
        dirty = true;
    }

  public:
    void reset() {
        // Keep local counters across a pause to invalidate in-flight records.
        const auto oldEpoch = epoch, oldSerial = serial;
        auto callback = std::move(apply);
        *this = {};
        epoch = oldEpoch;
        serial = oldSerial;
        apply = std::move(callback);
    }
    void select(int unit) {
        if (unit < 0 || unit >= 3) unit = -1;
        if (unit == local) return;
        check(++epoch != 0, "FMC authorization exhausted");
        local = unit;
        revoke();
        sent = {};
        request = {};
        confirmed = timedOut = false;
        dirty = true;
        echoed = handled = -1;
        ack = 0;
        reply = None;
        successes = failures = 0;
        lastKey = -1;
    }
    int selected() const { return local; }
    int peer(double t) const { return fresh(t, lastPeer, lease) ? remote : -1; }
    bool paired(double t) const {
        return local >= 0 && local == peer(t) && fresh(t, echoed, lease);
    }
    bool pending() const { return request.key >= 0; }
    // Retain this on draw and recheck it at click time. A new grant can
    // supersede an unchanged visible page when the hidden scratchpad changes.
    uint32_t grantId() const { return grant; }
    unsigned accepted() const { return successes; }
    unsigned rejected() const { return failures; }
    int lastAccepted() const { return lastKey; }
    bool scratchEmpty(double t) const {
        return empty && grant && paired(t) && !pending() && fresh(t, lastPeer, .65);
    }
    bool ready(double t, const Page *page) const {
        return grant && !pending() && paired(t) && fresh(t, lastPeer, .65) &&
               !fresh(t, handled, debounce) && page && same(digest(page), visible);
    }
    string status(double t) const {
        if (timedOut) return "No ACK / check CAPT";
        if (local < 0) return "Off";
        if (!paired(t)) return "Waiting for both seats";
        if (pending()) return "Waiting for CAPT";
        if (fresh(t, handled, 1.4)) return lastKey < 0 ? "Key blocked" : "Sent to CAPT CDU";
        if (visible.empty()) return "Check CAPT page";
        return "CAPT CDU linked";
    }
    bool queue(unsigned key, double t, const Page *page) {
        if (key >= keyCount || !ready(t,page)) return false;
        request = {int(key), grant, 0, t, visible};
        return true;
    }

    // Send after the mirror packet. The initial handshake and ACK go out
    // immediately. A key never goes back on the queue after transmission.
    Bytes next(bool host, double t, const Page *page, uint32_t raw = 0, bool scratchEmpty = false) {
        if (!std::isfinite(t) || t < 0) { reset(); return {}; }
        expire(t);
        if (local < 0 && !dirty) return {};
        if (host) {
            const bool canGrant = paired(t) && page && raw && !fresh(t, handled, debounce);
            if (!canGrant) {
                if (hostRaw) dirty = true;
                revoke();
            } else {
                auto current = digest(page);
                if (hostRaw != raw || empty != scratchEmpty || !same(visible,current)) {
                    const bool first = !hostRaw;
                    revoke();
                    visible = std::move(current);
                    hostRaw = raw;
                    empty = scratchEmpty;
                    if (first) dirty = true;
                }
            }
        }
        bool stroke = !host && pending() && !request.serial;
        if (stroke && (!paired(t) || !fresh(t,request.queued,.25) ||
                       !same(request.digest, digest(page)))) {
            record(false, request.key, t);
            stroke = false;
        }
        if (!stroke && !dirty && fresh(t, lastSent, beat)) return {};
        check(++serial != 0, "FMC sequence exhausted");
        Writer w;
        w.u8(17);
        w.u8(host ? Captain : stroke ? Stroke : Officer);
        w.u8(uint8_t(local + 1));
        w.u32(epoch);
        w.u32(serial);
        w.u32(peerEpoch);
        w.u32(stroke ? request.grant : peerSerial);
        if (host) {
            w.u32(ack);
            w.u8(reply);
            w.u8(!hostRaw ? 0 : empty ? 2 : 1);
            if (hostRaw) w.b += visible;
        } else if (stroke) {
            w.u8(uint8_t(request.key));
            request.serial = serial;
        }
        sent[serial % sent.size()] = {serial, t, host && hostRaw != 0};
        lastSent = t;
        dirty = false;
        return w.b;
    }
    void receive(Reader &r, bool host, double t, const Page *page, uint32_t raw = 0) {
        const auto type = r.u8();
        const int unit = int(r.u8()) - 1;
        const uint32_t epochIn = r.u32(), id = r.u32(), peerView = r.u32(), echo = r.u32();
        check(std::isfinite(t) && t >= 0 && unit <= 2 && epochIn && id &&
              (host ? type == Officer || type == Stroke : type == Captain) &&
              bool(peerView) == bool(echo), "Invalid shared FMC record");
        uint32_t answered = 0;
        unsigned key = 0, outcome = 0, availability = 0;
        Bytes screen;
        if (type == Captain) {
            answered = r.u32();
            outcome = r.u8();
            availability = r.u8();
            check(outcome <= Refused && bool(answered) == bool(outcome) && availability <= 2 &&
                  (!(answered || availability) || (unit >= 0 && echo)));
            if (availability) screen = r.bytes(32);
        }
        if (type == Stroke) {
            key = r.u8();
            check(unit >= 0 && key < keyCount && echo);
        }
        r.end();
        expire(t);
        if (id <= peerSerial || epochIn < peerEpoch) return;
        if (epochIn == peerEpoch && unit != remote) return;
        const bool sameSession = local >= 0 && unit == local && peerView == epoch;
        const auto receipt = sent[echo % sent.size()];
        const bool validEcho = sameSession && receipt.serial == echo && fresh(t, receipt.when, lease);
        const bool previouslyPaired = paired(t);
        // A stroke cannot initiate consent, refresh an expired session or
        // change units. Consume the serial even if a prior grant was revoked.
        if (type == Stroke) {
            if (!previouslyPaired || epochIn != peerEpoch || !sameSession) return;
            peerSerial = id;
            // A valid echo on a key also serves as a heartbeat during a
            // rapid sequence where ordinary FO advertisements are deferred.
            if (validEcho) {
                lastPeer = t;
                echoed = std::max(echoed, receipt.when);
            }
            const bool authorized = validEcho && receipt.grant && fresh(t,receipt.when,grantLife) &&
                                    raw && raw == hostRaw && same(visible,digest(page)) &&
                                    !fresh(t,handled,debounce);
            revoke();
            const bool ok = authorized && apply && apply(unsigned(unit),key,raw);
            if (local == unit && epoch == peerView) acknowledge(id,key,ok,t);
            return;
        }
        if (epochIn != peerEpoch) {
            if (confirmed || pending()) select(-1);
            revoke();
            echoed = -1;
            if (local >= 0) dirty = true;
        }
        peerEpoch = epochIn;
        peerSerial = id;
        remote = unit;
        lastPeer = t;
        if (!validEcho || !sameSession || local < 0) {
            if (!host) revoke();
            return;
        }
        echoed = receipt.when;
        if (!previouslyPaired) dirty = true;
        confirmed = true;
        if (host) return;
        if (pending() && request.serial && answered == request.serial && echo >= answered)
            record(outcome == Sent, request.key, t);
        grant = availability ? id : 0;
        visible = std::move(screen);
        empty = availability == 2;
    }
};
} // namespace crew
