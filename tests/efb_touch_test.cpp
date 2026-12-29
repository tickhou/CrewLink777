#include "../src/efb_touch.hpp"
#include <cassert>
#include <iostream>

using namespace crew;
using Row = EfbTouch::Row;

template <class Action> static void rejects(Action run) {
    bool rejected = false;
    try {
        run();
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    assert(rejected);
}
static EfbFrame decode(const Bytes &bytes) {
    Reader r{bytes};
    auto frame = EfbFrame::read(r);
    r.end();
    return frame;
}
static EfbFrame transfer(const EfbFrame &frame) {
    Writer w;
    frame.write(w);
    assert(w.b.size() <= EfbFrame::maxBytes);
    return decode(w.b);
}
static void codec() {
    EfbFrame dual;
    dual.epoch = INT32_MAX;
    dual.peer = 1;
    dual.connected = 3;
    dual.gestures[0] = {1, 0, 10000, 10000, 0, 1};
    dual.gestures[1] = {999, 10000, 0, 0, 10000, 1200};
    dual.seen = {999, 1};
    Writer w;
    dual.write(w);
    assert(w.b.size() == 37 && w.b.size() <= EfbFrame::maxBytes);
    auto copy = decode(w.b);
    assert(copy.epoch == INT32_MAX && copy.connected == 3 && copy.seen == dual.seen);
    assert(copy.gestures[0].y == 10000 && copy.gestures[1].ms == 1200);
    for (size_t n = 0; n < w.b.size(); ++n)
        rejects([&] { decode(w.b.substr(0, n)); });
    rejects([&] { decode(w.b + "x"); });
    // Manually alter exact scalar fields so each case also exercises decode.
    auto damaged = [&](size_t offset, auto value) {
        auto bytes = w.b;
        std::memcpy(bytes.data() + offset, &value, sizeof value);
        rejects([&] { decode(bytes); });
    };
    damaged(0, UINT32_MAX);
    damaged(4, UINT32_MAX);
    damaged(4, uint32_t(0)); // Gestures require a paired peer.
    damaged(8, uint8_t(4));
    damaged(8, uint8_t(1)); // Right device absent.
    for (size_t side : {9, 23}) {
        damaged(side, uint16_t(1000));
        for (size_t field : {2, 4, 6, 8})
            damaged(side + field, uint16_t(10001));
        damaged(side + 10, uint16_t(0));
        damaged(side + 10, uint16_t(3001));
        damaged(side + 12, uint16_t(1000));
    }
    dual.gestures[0].bends=dual.gestures[1].bends=2;
    dual.gestures[0].via={0,4900,6800,10000};
    dual.gestures[1].ms=3000;
    w.b.clear();
    dual.write(w);
    assert(w.b.size()==EfbFrame::maxBytes && w.b.size()==45);
    auto path=decode(w.b).gestures[0];
    assert(path.bends==2 && !path.via[0] && path.via[3]==10000);
    assert(std::abs(path.via[1]-4900)<=20 && std::abs(path.via[2]-6800)<=20);
    for(size_t n=0;n<w.b.size();++n) rejects([&]{ decode(w.b.substr(0,n)); });
    damaged(19,uint16_t(4096*3+1));
    damaged(19,uint16_t(4096));
    damaged(19,uint16_t(4096+3001));
    dual.gestures[0].via[3]=10001;
    rejects([&]{ Writer out; dual.write(out); });
    for (auto peer : {0u, 1u}) {
        Writer forged;
        forged.u32(5);
        forged.u32(peer);
        forged.u8(peer ? 0 : 1);
        forged.u16(0);
        forged.u16(2); // Impossible acknowledgement without peer or local device.
        forged.u16(0);
        forged.u16(0);
        rejects([&] { decode(forged.b); });
    }
    EfbGesture invalid{1, 0, 0, 0, 0, 0};
    rejects([&] { Writer out; invalid.write(out); });
    Writer disabled;
    EfbFrame{}.write(disabled);
    assert(disabled.b.size() == 4 && !decode(disabled.b).epoch);
}

// Simulated local browser commands go through the dataref's 12 integers.
// Each station only sees the other station's serialized protocol frames.
static Row request(const EfbTouch &station, unsigned i, int action, double t) {
    auto row = station.get(i, t);
    row[5] = action;
    if (action == 2) {
        row[6] = 0;
        row[7] = 10000;
        row[8] = 7100;
        row[9] = 150;
        row[10] = 1200;
    }
    return row;
}
static void heartbeat(EfbTouch &station, unsigned i, int id, double t) {
    auto v = request(station, i, 1, t);
    v[4] = id;
    assert(station.set(i, v, t));
}
struct Pair {
    EfbTouch capt, fo;
    void exchange(double t) {
        auto a = transfer(capt.outgoing(t)), b = transfer(fo.outgoing(t));
        capt.receive(b, t);
        fo.receive(a, t);
    }
    Pair() {
        capt.arm(1027, 0);
        fo.arm(65535, 0);
        assert(capt.enabled(0) && fo.enabled(0) && capt.epoch <= INT32_MAX && fo.epoch <= INT32_MAX);
        for (unsigned i : {0, 1}) {
            heartbeat(capt, i, 101 + i, 0);
            heartbeat(fo, i, 201 + i, 0);
        }
        exchange(0);
        assert(!capt.get(0, 0)[3] && !capt.set(0, request(capt, 0, 2, 0), 0));
        exchange(.01);
        assert(capt.get(0, .01)[3] == int(fo.epoch) && fo.get(1, .01)[3] == int(capt.epoch));
    }
};
static void localValidation() {
    EfbTouch empty;
    rejects([&] { empty.arm(1026, 0); });
    rejects([&] { empty.arm(65536, 0); });
    assert(empty.get(0, 1) == Row{} && !empty.set(0, {}, 1));
    Pair pair;
    auto &a = pair.capt;
    auto good = request(a, 0, 2, .1);
    assert(!a.set(2, good, .1) && a.get(2, .1) == Row{});
    auto invalid = [&](int index, int value) {
        auto row = good;
        row[index] = value;
        assert(!a.set(0, row, .1));
    };
    for (int i : {0, 1, 2, 3, 4, 5, 10})
        invalid(i, 0);
    invalid(4, 555);
    invalid(5, 9);
    invalid(10, 3001);
    for (int i = 6; i <= 9; ++i) {
        invalid(i, -1);
        invalid(i, 10001);
    }
    auto other = request(a, 0, 1, .1);
    other[4] = 777;
    assert(!a.set(0, other, .1) && !a.set(0, other, 1.199));
    assert(a.set(0, other, 1.2) && a.get(0, 1.2)[4] == 777);
    assert(!a.set(0, good, 1.2));
    assert(a.set(0, request(a, 0, 4, 1.21), 1.21));
    assert(!a.get(0, 1.21)[4] && !a.set(0, request(a, 0, 2, 1.21), 1.21));
    assert(a.enabled(59.999) && !a.enabled(60) && a.get(0, 60) == Row{});
    assert(!a.outgoing(60).epoch && !a.port && !a.peer);
    pair.fo.receive({}, 60);
    assert(!pair.fo.epoch && !pair.fo.side[1].client);
}

static void twoDevices() {
    Pair pair;
    auto &a = pair.capt, &b = pair.fo;
    assert(a.set(0, request(a, 0, 2, .1), .1));
    assert(!a.set(0, request(a, 0, 2, .28), .28)); // Already queued.
    auto tap = request(b, 1, 2, .28);
    tap[8] = tap[6];
    tap[9] = tap[7];
    tap[10] = 1;
    assert(b.set(1, tap, .28));
    auto fromA = transfer(a.outgoing(.29)), fromB = transfer(b.outgoing(.29));
    b.receive(fromA, .29);
    a.receive(fromB, .29);
    auto left = b.get(0, .29), right = a.get(1, .29);
    assert(left[5] == 1 && !left[6] && left[7] == 10000 && left[8] == 7100 && left[9] == 150);
    assert(left[10] == 1200 && right[5] == 1 && right[8] == right[6] && right[10] == 1);
    assert(!b.get(1, .29)[5] && !a.get(0, .29)[5]);
    assert(!b.set(0, request(b, 0, 2, .3), .3)); // Don't echo a remote dispatch.
    auto ack = request(b, 0, 3, .31);
    ack[11] = 2;
    assert(!b.set(0, ack, .31));
    ack[11] = left[5];
    assert(b.set(0, ack, .32) && !b.set(0, ack, .33));
    assert(!b.get(0, .33)[5]);
    pair.exchange(.34);
    assert(a.get(0, .34)[11] == 1 && !b.get(1, .34)[11]);
    b.receive(fromA, .55);
    assert(!b.get(0, .55)[5] && !b.outgoing(.55).gestures[0].serial);
    assert(!a.get(1, .95)[5]); // Unacknowledged inbound gesture expired.
    auto late = request(a, 1, 3, .95);
    late[11] = 1;
    assert(!a.set(1, late, .95));
    auto badAck = fromB;
    badAck.seen[0] = 2;
    a.receive(transfer(badAck), .96);
    assert(a.get(0, .96)[11] == 1); // Cannot acknowledge an unsent gesture.
}

static void lossAndRearm() {
    Pair pair;
    auto &a = pair.capt, &b = pair.fo;
    assert(a.set(0, request(a, 0, 2, .1), .1));
    assert(!a.outgoing(.36).gestures[0].serial); // Delayed frame is never replayed.
    assert(a.set(0, request(a, 0, 2, .4), .4));
    auto restored = transfer(b.outgoing(.4));
    auto missing = restored;
    missing.connected &= ~1u;
    a.receive(transfer(missing), .41);
    assert(!a.get(0, .41)[3]);
    a.receive(restored, .42);
    assert(!a.outgoing(.43).gestures[0].serial); // A queued touch cannot cross a reconnect.
    assert(b.set(0, request(b, 0, 2, .6), .6));
    a.receive(transfer(b.outgoing(.61)), .61);
    auto dispatched = request(a, 0, 3, .62);
    dispatched[11] = 1;
    assert(a.set(0, dispatched, .62));
    a.receive(missing, .63);
    auto silent = transfer(a.outgoing(.64));
    assert(!silent.seen[0] && !silent.gestures[0].serial);
    a.receive(restored, .65);
    auto oldEpoch = request(a, 0, 2, .65);
    b.arm(18390, .66);
    if (b.epoch == uint32_t(oldEpoch[3]))
        b.epoch = b.epoch == 1 ? 3 : 1;
    heartbeat(b, 0, 209, .66);
    pair.exchange(.67);
    pair.exchange(.68);
    assert(!a.set(0, oldEpoch, .80) && !a.get(0, .80)[5] && !a.get(0, .80)[11]);
    assert(!a.outgoing(.80).seen[0]);
    auto current = a;
    assert(current.set(0, request(current, 0, 2, .80), .80)); // Only the peer epoch was stale.
    assert(b.set(0, request(b, 0, 2, .9), .9));
    pair.exchange(.91);
    assert(a.get(0, .91)[5] == 1); // New browser epoch starts a fresh sequence.
    b.reset();
    pair.exchange(.92);
    assert(!a.get(0, .92)[3] && !a.get(0, .92)[5]);
}

static void contentionAndRate() {
    Pair pair;
    auto &a = pair.capt, &b = pair.fo;
    assert(a.set(0, request(a, 0, 2, .1), .1) && b.set(0, request(b, 0, 2, .1), .1));
    pair.exchange(.1);
    assert(!a.get(0, .1)[5] && !b.get(0, .1)[5]); // Simultaneous local control wins.
    assert(!a.set(0, request(a, 0, 2, .25), .25));
    assert(!a.set(0, request(a, 0, 2, .27), .27));
    pair.exchange(.28);
    assert(!b.get(0, .28)[5]); // Repetition cannot revive a suppressed collision.
    assert(a.set(0, request(a, 0, 2, .36), .36));
    pair.exchange(.37);
    assert(b.get(0, .37)[5] == 2);
    assert(a.set(0, request(a, 0, 2, .62), .62));
    pair.exchange(.63);
    assert(b.get(0, .63)[5] == 2); // An undispatched action cannot be overwritten.
    assert(a.set(0, request(a, 0, 2, 1.04), 1.04));
    pair.exchange(1.05);
    assert(b.get(0, 1.05)[5] == 4);
    a.side[1].sent = 998;
    assert(a.set(1, request(a, 1, 2, .98), .98));
    assert(transfer(a.outgoing(.99)).gestures[1].serial == 999);
    assert(!a.set(1, request(a, 1, 2, 1.16), 1.16));
}

static void curvedDelivery() {
    Pair pair;
    auto &a=pair.capt, &b=pair.fo;
    for(auto *s:{&a,&b}) {
        assert(s->set(0,request(*s,0,4,.02),.02));
        auto heartbeat=request(*s,0,5,.03);
        heartbeat[4]=900;
        assert(s->set(0,heartbeat,.03));
        assert(s->get(0,.03)[11]==1000000);
    }
    auto gesture=request(a,0,2,.05);
    gesture[6]=EfbGesture::pack(10000,0); gesture[7]=EfbGesture::pack(0,10000);
    gesture[8]=EfbGesture::pack(5000,6000); gesture[9]=EfbGesture::pack(2000,9000);
    gesture[10]=2*4096+2876;
    gesture[11]=1;
    for(auto i:{6,7,8,9,10,11}) {
        auto bad=gesture;
        bad[i]=EfbGesture::base*EfbGesture::base;
        assert(!a.set(0,bad,.05));
    }
    auto bad=gesture; bad[10]=4096+1;
    assert(!a.set(0,bad,.05)); // Nonzero padding.
    assert(a.set(0,gesture,.05));
    assert(a.get(0,.05)[11]==1001000);
    auto lost=transfer(a.outgoing(.06));
    assert(lost.gestures[0].bends==2);
    pair.exchange(.15);
    auto read=b.get(0,.15);
    assert(read[5]==1 && read[6]==gesture[6] && read[7]==gesture[7] && read[10]==gesture[10]);
    assert(std::abs(read[8]/10001-5000)<=20 && std::abs(read[9]%10001-9000)<=20);
    auto ack=request(b,0,3,.16); ack[11]=1;
    assert(b.set(0,ack,.16));
    b.receive(lost,.18);
    assert(!b.get(0,.18)[5]); // Repeat without first ACK must never dispatch twice.
    pair.exchange(.19);
    assert(a.get(0,.19)[11]==1001001 && !a.outgoing(.20).gestures[0].serial);
    assert(!a.set(0,gesture,.34)); // Duplicate HTTP PATCH after the age gate.
    gesture[11]=2;
    assert(a.set(0,gesture,.35));
    auto delayed=transfer(a.outgoing(.36));
    assert(b.set(0,request(b,0,4,.36),.36));
    b.receive(delayed,.37);
    auto reconnect=request(b,0,5,.38); reconnect[4]=998;
    assert(b.set(0,reconnect,.38));
    b.receive(delayed,.39);
    assert(!b.get(0,.39)[5]);
    assert(!a.outgoing(.61).gestures[0].serial);
}
int main() {
    curvedDelivery();
    codec();
    localValidation();
    twoDevices();
    lossAndRearm();
    contentionAndRate();
    std::cout << "EFB two-device gestures, acknowledgement, reconnect, contention and limits passed\n";
}
