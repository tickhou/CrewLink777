#include "../src/session.hpp"
#include <iostream>
#include <thread>

using namespace crew;

namespace {
template <class F> void rejects(F action) {
    try {
        action();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Expected rejection");
}
void deliver(FFExchange &to, const Bytes &packet, bool host, double t = 1, bool permitted = true) {
    Reader r{packet};
    unsigned kind = r.u8();
    to.receive(kind, r, host, permitted, t);
    r.end();
}
void frames() {
    FFExchange c, f;
    rejects([&] { c.offer({}, 1); });
    rejects([&] { c.offer(Bytes(FFExchange::maxBytes + 1, 'x'), 1); });
    const Bytes data(FFExchange::chunkBytes + 1, 'Z');
    c.offer(data, 1);
    auto offer = c.next(true, 1);
    check(offer.size() == 41 && c.next(true, 1).empty(), "Metadata only before FO consent");
    rejects([&] { deliver(f, offer + "!", false); });
    rejects([&] { deliver(f, offer, true); });
    auto oversized = offer;
    oversized[8] = 1;
    rejects([&] { deliver(f, oversized, false); });
    deliver(f, offer, false);
    rejects([&] { deliver(f, offer, false); });
    Writer early;
    early.u8(FFExchange::Chunk);
    early.u32(1);
    early.u32(0);
    early.b += data.substr(0, FFExchange::chunkBytes);
    rejects([&] { deliver(f, early.b, false); });
    f.accept(1);
    rejects([&] { deliver(f, early.b, false); });
    auto accept = f.next(false, 1);
    auto bad = accept;
    bad.back() ^= 1;
    rejects([&] { deliver(c, bad, true); });
    check(c.next(true, 1).empty(), "Incorrect consent cannot release the payload");
    deliver(c, accept, true);
    rejects([&] { deliver(c, accept, true); });
    auto first = c.next(true, 1), last = c.next(true, 1);
    rejects([&] { deliver(f, last, false); });
    rejects([&] { deliver(f, first.substr(0, first.size() - 1), false); });
    deliver(f, first, false);
    rejects([&] { deliver(f, first, false); });
    rejects([&] { deliver(f, last + "!", false); });
    rejects([&] { f.received(1); });
    last.back() ^= 1;
    rejects([&] { deliver(f, last, false); });
    check(f.stage == FFExchange::Idle && !f.progress && f.id.empty(), "Bad checksum clears partial state");
    deliver(c, f.next(false, 1), true);
    check(c.stage == FFExchange::Idle);

    c.offer("x", 2);
    deliver(f, c.next(true, 2), false, 2);
    f.accept(2);
    deliver(c, f.next(false, 2), true, 2);
    deliver(f, c.next(true, 2), false, 2);
    check(f.received(2) == "x");
    f.confirmSaved(2);
    deliver(c, f.next(false, 2), true, 2);
    check(c.stage == FFExchange::Saved, "Save before receipt tick not lost");
    c.guard(true, 32);
    f.guard(true, 32);
    check(c.stage == FFExchange::Idle && f.stage == FFExchange::Idle);

    c.offer(data, 40);
    deliver(f, c.next(true, 40), false, 40);
    f.accept(40);
    deliver(c, f.next(false, 40), true, 40);
    auto late = c.next(true, 40);
    f.guard(true, 46);
    deliver(f, late, false, 46);
    check(f.stage == FFExchange::Idle && f.progress == 0, "Timeout consumes late data safely");
    deliver(c, f.next(false, 46), true, 46);
    check(c.stage == FFExchange::Idle);
    c.offer(data, 50);
    deliver(f, c.next(true, 50), false, 50, false);
    check(f.stage == FFExchange::Idle);
    deliver(c, f.next(false, 50), true, 50);
    check(c.stage == FFExchange::Idle);
    c.offer(data, 60);
    deliver(f, c.next(true, 60), false, 60);
    rejects([&] { f.accept(120); });
    f.guard(true, 120);
    check(f.stage == FFExchange::Idle);
}
void crossedCancellations() {
    FFExchange c, f;
    const Bytes same("same data");
    c.offer(same, 1);
    deliver(f, c.next(true, 1), false);
    const auto old = f.serial;
    f.accept(1);
    auto delayedConsent = f.next(false, 1);
    c.cancel();
    c.offer(same, 1);
    c.cancel();
    c.cancel();
    c.offer(same, 1);
    // Only the first proposal reached the FO. Reusing identical bytes must
    // not attach the delayed consent to the new proposal.
    deliver(c, delayedConsent, true);
    auto cancel = c.next(true, 1);
    check(cancel.size() == 5 && uint8_t(cancel.at(0)) == FFExchange::Cancel);
    deliver(f, cancel, false);
    check(f.stage == FFExchange::Idle && f.serial == old, "Earlier offer was cancelled");
    deliver(f, c.next(true, 1), false);
    check(f.serial > old && f.serial == c.serial && f.stage == FFExchange::Offered &&
              c.next(true, 1).empty(),
          "Re-offer needs new consent");
    f.accept(1);
    deliver(c, f.next(false, 1), true);
    auto inFlight = c.next(true, 1);
    f.cancel();
    f.cancel();
    deliver(f, inFlight, false);
    deliver(c, f.next(false, 1), true);
    check(c.stage == FFExchange::Idle && f.stage == FFExchange::Idle, "Duplicate FO cancel is harmless");
    c.offer(same, 1);
    deliver(f, c.next(true, 1), false);
    f.accept(1);
    deliver(c, f.next(false, 1), true);
    deliver(f, c.next(true, 1), false);
    f.confirmSaved(1);
    auto oldSave = f.next(false, 1);
    c.cancel();
    c.offer(same, 1);
    deliver(f, c.next(true, 1), false);
    deliver(f, c.next(true, 1), false);
    deliver(c, oldSave, true);
    check(c.stage == FFExchange::Offered && f.stage == FFExchange::Offered && c.next(true, 1).empty(),
          "A late save acknowledgement cannot satisfy a later proposal");
}
void loopback() {
    Session c, f;
    double t = now();
    auto pin = newCode();
    for (auto s : {&c, &f}) {
        s->motion.lat = 37;
        s->motion.lon = -122;
        s->motion.extra.parked = true;
        s->start(s == &c, "127.0.0.1", pin, {"B77W", "020618", 12},
                 Bytes(s->specs.size() + s->buttons.size(), 1), t,
                 s == &c ? 0 : c.wire.listeningPort());
        s->nav = {"2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp")};
    }
    auto advance = [&](int ticks) {
        for (int i = 0; i < ticks; ++i) {
            t += .034;
            c.tick(t, [] {});
            f.tick(t, [] {});
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    advance(20);
    check(c.exchangeWindow(t) && f.exchangeWindow(t), "Paired, parked, xPilot absent");
    const auto peer = c.peer;
    for (auto different : {Identity{"B772", "020618", 12}, Identity{"B77W", "020613", 12},
                           Identity{"B77W", "020618", 11}}) {
        c.peer = different;
        rejects([&] { c.offerState("x", t); });
    }
    c.peer = peer;
    rejects([&] { f.offerState("x", t); });
    rejects([&] { c.acceptState(t); });
    auto data = randomBytes(FFExchange::maxBytes);
    c.offerState(data, t);
    advance(10);
    check(f.exchange.stage == FFExchange::Offered && f.exchange.total == data.size() &&
              !f.exchange.progress && !c.exchange.progress && f.exchange.id == fingerprint(data),
          "FO receives only the offer");
    rejects([&] { f.receivedState(t); });
    f.acceptState(t);
    advance(700);
    check(c.exchange.stage == FFExchange::Ready && f.exchange.stage == FFExchange::Ready &&
              f.receivedState(t) == data && f.exchange.progress == data.size(),
          "Maximum-size binary round trip with receipt");
    rejects([&] { c.receivedState(t); });
    rejects([&] { c.confirmStateSaved(t); });
    f.confirmStateSaved(t);
    rejects([&] { f.receivedState(t); });
    advance(4);
    check(c.exchange.stage == FFExchange::Saved && f.exchange.stage == FFExchange::Saved,
          "Local confirmation acknowledged");
    c.offerState("old", t);
    advance(4);
    c.cancelState();
    c.offerState("never transmitted", t);
    c.cancelState();
    c.offerState("new", t);
    advance(5);
    check(f.exchange.stage == FFExchange::Offered && f.exchange.id == fingerprint("new"),
          "Repeated cancellation before send preserves the first cancellation");
    f.acceptState(t);
    advance(5);
    check(f.receivedState(t) == "new");
    f.cancelState();
    advance(5);
    check(c.exchange.stage == FFExchange::Idle);
    auto begin = [&] {
        c.offerState(data.substr(0, 128 * 1024), t);
        advance(3);
        f.acceptState(t);
        advance(5);
        check(f.exchange.progress && f.exchange.progress < f.exchange.total);
    };
    auto aborted = [&] {
        advance(5);
        check(c.exchange.stage == FFExchange::Idle && f.exchange.stage == FFExchange::Idle &&
                  c.exchange.id.empty() && f.exchange.id.empty() && !c.exchange.total && !f.exchange.total,
              "Both seats cleared without ending the crew session");
        rejects([&] { f.receivedState(t); });
        check(c.active && f.active);
    };
    begin();
    f.cancelState();
    aborted();
    begin();
    c.cancelState();
    aborted();
    begin();
    c.pilot = {1, "TEST123"};
    aborted();
    c.pilot = {};
    advance(4);
    begin();
    f.motion.extra.parked = false;
    aborted();
    f.motion.extra.parked = true;
    advance(4);
    begin();
    c.motion.ground = false;
    aborted();
    c.motion.ground = true;
    advance(4);
    begin();
    f.motion.paused = true;
    aborted();
    f.motion.paused = false;
    advance(4);
    begin();
    c.stop();
    f.stop();
    check(c.exchange.serial == 0 && f.exchange.serial == 0 && c.exchange.id.empty() && f.exchange.id.empty());
    rejects([&] { f.receivedState(t); });
}
} // namespace

int main() {
    try {
        check(startNetwork(), "Network init");
        frames();
        crossedCancellations();
        loopback();
        stopNetwork();
        std::cout << "FF state consent, packet validation, cancellation and 2 MiB loopback passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Failed: " << e.what() << '\n';
        return 1;
    }
}
