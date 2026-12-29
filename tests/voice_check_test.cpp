#include "../src/voice_check.hpp"
#include <cassert>
#include <iostream>

using namespace crew;
using State = VoiceCheck::State;

// All radio indications are synthetic. No xPilot client or audio device is used.
static State radio(bool key, unsigned tx = 1, uint32_t frequency = 121700) {
    State s;
    s.observe(State::Key, key);
    s.observe(State::Listen1, 1);
    s.observe(State::Listen2, 0);
    s.observe(State::Power1, 1);
    s.observe(State::Power2, 1);
    s.tx = uint8_t(tx);
    s.freq = frequency;
    return s;
}

static State decode(const Bytes &bytes) {
    Reader r{bytes};
    auto v = State::read(r);
    r.end();
    return v;
}
static State transfer(const State &s) {
    Writer w;
    s.write(w);
    assert(w.b.size() == 15);
    return decode(w.b);
}
static void rejects(const Bytes &bytes) {
    bool rejected = false;
    try {
        decode(bytes);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    assert(rejected);
}

static void codec() {
    State unknown;
    assert(unknown.selector() == "--" && unknown.label(State::Rx1) == "--");
    for (double invalid : {-1., .5, 2., double(NAN), double(INFINITY)})
        unknown.observe(State::Rx1, invalid);
    assert(!unknown.has(State::Rx1));
    unknown.observe(State::Rx1, 1);
    assert(unknown.label(State::Rx1) == "ON");
    unknown.observe(State::Rx1, 0);
    assert(unknown.has(State::Rx1) && unknown.label(State::Rx1) == "off");
    assert(transfer(radio(false, 1, 118000)).selector() == "COM1  118.000");
    assert(transfer(radio(false, 2, 136995)).selector() == "COM2  136.995");
    assert(transfer(radio(false, 2, 0)).selector() == "COM2  --");
    State all{127, 127, 2, 136995, UINT32_MAX, UINT32_MAX};
    auto copy = transfer(all);
    assert(copy.known == 127 && copy.on == 127 && copy.turn == UINT32_MAX && copy.heard == UINT32_MAX);

    Writer packet;
    all.write(packet);
    for (size_t i = 0; i < packet.b.size(); ++i)
        rejects(packet.b.substr(0, i));
    rejects(packet.b + "x");
    // Build malformed peer bytes directly rather than relying on an encoder
    // accepting these states.
    auto invalid = [](unsigned known, unsigned on, unsigned tx, uint32_t freq) {
        Writer wire;
        wire.u8(uint8_t(known));
        wire.u8(uint8_t(on));
        wire.u8(uint8_t(tx));
        wire.u32(freq);
        wire.u32(1);
        wire.u32(0);
        rejects(wire.b);
    };
    invalid(128, 0, 1, 121700);
    invalid(State::Listen2, State::Rx2, 2, 121700);
    invalid(0, 0, 3, 121700);
    invalid(0, 0, 0, 118000);
    for (uint32_t freq : {117999u, 136996u, UINT32_MAX})
        invalid(0, 0, 1, freq);
}

static void twoSeats() {
    VoiceCheck captain, officer;
    auto exchange = [&](double t) {
        auto left = transfer(captain.mine), right = transfer(officer.mine);
        captain.receive(right, true, t);
        officer.receive(left, true, t);
    };
    captain.observe(radio(false), false, true, 0);
    officer.observe(radio(false), false, true, 0);
    exchange(0);
    assert(!captain.canConfirm(0) && !officer.canConfirm(0));
    assert(captain.status().find("actually heard") != string::npos);

    auto rx = radio(false);
    rx.observe(State::Rx1, 1);
    rx.observe(State::Rx2, 1);
    officer.observe(rx, false, true, .1);
    exchange(.1);
    assert(!officer.canConfirm(.1) && !officer.mine.heard); // RX is not proof of a particular speaker.
    captain.observe(radio(true), true, true, 1);
    exchange(1);
    captain.observe(radio(true), true, true, 2);
    exchange(2);
    assert(captain.mine.turn == 1 && officer.other.turn == 1);
    officer.confirm(2);
    assert(!officer.mine.heard && !officer.canConfirm(2)); // Still transmitting.

    // A missing indicator is not evidence of key release.
    captain.observe({}, true, true, 2.1);
    exchange(2.1);
    assert(!officer.canConfirm(2.1));
    officer.confirm(2.1);
    assert(!officer.mine.heard);
    captain.observe(radio(false), false, true, 2.2);
    exchange(2.2);
    assert(officer.canConfirm(2.2) && !officer.mine.heard);
    officer.confirm(2.3);
    exchange(2.3);
    assert(captain.other.heard == captain.mine.turn && !officer.canConfirm(2.3));
    officer.observe(radio(false), false, true, 2.4);
    exchange(2.4);
    assert(officer.mine.heard == 1 && !captain.mine.heard);

    officer.observe(radio(true, 2), true, true, 3);
    exchange(3);
    officer.observe(radio(false, 2), false, true, 4);
    exchange(4);
    assert(captain.canConfirm(4) && !officer.canConfirm(4));
    captain.confirm(4.1);
    exchange(4.1);
    assert(officer.other.heard == 1 && captain.other.heard == 1);
    captain.observe(radio(true), true, true, 5);
    exchange(5);
    captain.observe(radio(false), false, true, 6);
    exchange(6);
    assert(captain.mine.turn == 2 && officer.canConfirm(24.99));
    assert(!officer.canConfirm(25));
    officer.confirm(25);
    assert(officer.mine.heard == 1);
    // A missed press cannot be reconstructed from just its release.
    auto late = radio(false);
    late.turn = 3;
    officer.receive(transfer(late), true, 26);
    assert(!officer.canConfirm(26));
    captain.mine.turn = UINT32_MAX;
    captain.observe(radio(true), true, true, 27);
    assert(captain.mine.turn == 1);
    captain.observe(radio(true), true, false, 28);
    officer.receive(transfer(late), false, 28);
    for (auto *station : {&captain, &officer})
        assert(!station->mine.known && !station->other.turn && !station->mine.heard &&
               !station->heardUntil && !station->mismatch);
}

static void diagnostics() {
    VoiceCheck seat;
    assert(seat.status().find("unavailable") != string::npos);
    seat.receive(transfer(radio(false, 2, 123450)), true, 0);
    seat.observe(radio(false), false, true, 0);
    assert(seat.status().find("frequencies") != string::npos);
    seat.observe(radio(false, 0, 0), false, true, .1);
    assert(seat.status().find("selectors") != string::npos);
    auto unpowered = radio(false, 2, 123450);
    unpowered.observe(State::Power2, 0);
    seat.observe(unpowered, false, true, .2);
    assert(seat.status().find("power") != string::npos);
    seat.observe(radio(true), false, true, 1);
    seat.observe(radio(true), false, true, 1.349);
    assert(!seat.mismatch);
    seat.observe(radio(true), false, true, 1.351);
    assert(seat.mismatch && seat.status().find("direct xPilot PTT") != string::npos);
    seat.observe(radio(true), true, true, 1.4);
    assert(!seat.mismatch);
    seat.observe(radio(false), true, true, 2);
    seat.observe(radio(false), true, true, 2.4);
    assert(seat.mismatch);
    seat.observe({}, true, true, 2.5);
    assert(!seat.mismatch && seat.mismatchSince < 0 && seat.status().find("unavailable") != string::npos);
}

static void invalidReceipts() {
    VoiceCheck sender;
    auto receipt = radio(false);
    receipt.heard = 1;
    sender.observe(radio(false), false, true, 0);
    sender.receive(transfer(receipt), true, .1);
    assert(!sender.other.heard); // Future turn.
    sender.observe(radio(true), true, true, .2);
    sender.receive(transfer(receipt), true, .3);
    assert(sender.mine.turn == 1 && !sender.other.heard); // Still transmitting.
    sender.observe({}, true, true, .32);
    sender.receive(transfer(receipt), true, .35);
    assert(!sender.other.heard); // No local release indication yet.
    sender.observe(radio(false), false, true, .4);
    sender.receive(transfer(receipt), true, .5);
    assert(sender.other.heard == 1);
    sender.observe(radio(true), true, true, 1);
    sender.observe(radio(false), false, true, 1.1);
    sender.receive(transfer(receipt), true, 1.2);
    assert(sender.mine.turn == 2 && !sender.other.heard); // Earlier transmission.
    receipt.heard = 2;
    sender.receive(transfer(receipt), true, 1.3);
    assert(sender.other.heard == 2);
}

int main() {
    codec();
    twoSeats();
    diagnostics();
    invalidReceipts();
    std::cout << "Voice feedback, manual acknowledgement, expiry, missing data and malformed frames passed\n";
}
