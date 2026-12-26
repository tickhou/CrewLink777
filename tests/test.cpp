#include "../src/session.hpp"
#include <iostream>
#include <thread>
#include <cassert>

using namespace crew;
static int checks = 0;
void expect(bool ok, const char *what) {
    ++checks;
    if (!ok)
        throw std::runtime_error(what);
}
template <class F> void rejects(F action) {
    bool refused = false;
    try {
        action();
    } catch (const std::exception &) {
        refused = true;
    }
    expect(refused, "expected rejection");
}
void unit() {
    for (auto ip :
         {"192.168.2.1", "10.123.12.9", "172.31.0.33", "100.64.0.1", "100.127.255.254", "127.0.0.1"})
        address(ip);
    for (auto ip : {"0.0.0.0", "8.8.8.8", "100.128.0.1", "172.32.0.1", "example.net", "", "230.1.1.1"})
        rejects([&] { address(ip); });
    Identity b{"B772", "020613", 11};
    b.compatible({"B772", "020613", 12});
    rejects([&] { b.compatible({"B77W", "020613", 12}); });
    rejects([&] { b.compatible({"B772", "020607", 11}); });
    rejects([] { Identity{"B77W", "020613", 11}.validate(); });
    expect(newCode().size() == 16, "code size");
    Motion a;
    a.lat = 22.32;
    a.lon = 179.99999;
    a.alt = 18;
    a.q = {.5, .5, .5, .5};
    Motion f = a;
    f.lon = -179.99999;
    a.checkDistance(f, true);
    f.lon = -179.99;
    rejects([&] { a.checkDistance(f, false); });
    f = a;
    f.ground = false;
    rejects([&] { a.checkDistance(f, true); });
    Writer out;
    a.write(out);
    Reader r{out.b};
    auto p = Motion::read(r);
    r.end();
    expect(p.q == a.q && p.lat == a.lat, "motion round trip");
    for (size_t i = 0; i < out.b.size(); i++) {
        auto cut = out.b.substr(0, i);
        rejects([&] {
            Reader rr{cut};
            Motion::read(rr);
        });
    }
    rejects([] {
        Writer w;
        w.d(NAN);
    });
    rejects([] {
        Writer w;
        Motion m;
        m.q = {};
        m.write(w);
        Reader rr{w.b};
        Motion::read(rr);
    });
    auto d = fields();
    expect(!d[4].valid(8788) && d[4].valid(3456) && !d[0].valid(1), "radio limits");
    Authority pf;
    rejects([&] { pf.transfer(true, 1); });
    pf.request(1);
    rejects([&] { pf.transfer(true, 15); });
    pf.request(20);
    pf.transfer(true, 21);
    expect(!pf.flying(true), "FO flying");
    rejects([&] { pf.observe(false, 1); });
    pf.transfer(false, 22);
    expect(pf.flying(true), "captain control");
    expect(networkWarning({1, "ABC123"}, {2, "ABC123A"}).find("Pilot + Observer") == 0, "observer suffix");
    expect(networkWarning({1, "ABC123"}, {2, "ABC123"}).find("FO:") == 0, "invalid suffix");
    Timing clock;
    clock.sample(1, 70.1, 0);
    clock.sample(1.2, 70.3, 1);
    expect(clock.fresh(1.25) && !clock.fresh(1.6), "stale input");
    rejects([&] { clock.sample(2.1, 70.31, 1.4); });
    std::cout << checks << " model checks passed\n";
}
struct Seat {
    Session s;
    std::vector<float> values;
    int clicks = 0, down = 0, up = 0, sets = 0;
    Seat() : values(s.specs.size()) {
        values[0] = 121700;
        values[1] = 118125;
        values[2] = 123450;
        values[3] = 132850;
        values[4] = 2000;
        values[5] = 1;
        s.motion.lat = 37;
        s.motion.lon = -122;
        s.set = [this](unsigned i, float v) {
            sets++;
            values.at(i) = v;
        };
        s.press = [this](unsigned, unsigned phase) {
            if (phase == 0)
                clicks++;
            if (phase == 1)
                down++;
            if (phase == 2)
                up++;
        };
    }
    void open(bool captain, string code, int port, Identity identity = {"B772", "020613", 12}) {
        s.start(captain, "127.0.0.1", code, identity, Bytes(s.specs.size() + s.buttons.size(), 1), now(),
                port);
    }
    void tick(double t) {
        s.tick(t, [&] {
            for (unsigned i = 0; i < values.size(); i++)
                s.local(i, values[i], t);
        });
    }
};
void tests() {
    Seat c, f;
    int port = 50100 + int((uint8_t)randomBytes(1)[0]) * 8;
    double t = now();
    auto advance = [&](int n) {
        for (int i = 0; i < n; i++) {
            t += .034;
            c.tick(t);
            f.tick(t);
            if (i < 6 || i % 6 == 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    auto pin = newCode();
    c.open(true, pin, port);
    f.open(false, newCode(), port);
    rejects([&] { advance(20); });
    expect(!c.s.active && !f.s.active, "wrong code");
    f.s.stop();
    c.s.stop();
    c.open(true, pin, ++port);
    f.open(false, pin, port, {"B77W", "020613", 12});
    rejects([&] { advance(20); });
    expect(f.sets == 0 && c.sets == 0, "no writes on mismatch");
    c.s.stop();
    f.s.stop();
    c.open(true, pin, ++port);
    f.open(false, pin, port, {"B772", "020613", 11});
    f.values[0] = 128000;
    advance(20);
    expect(c.s.active && f.s.active && f.values[0] == 121700, "captain initial sync");
    expect(!c.s.allowed(8) && !c.s.allowed(9), "FF lever preference");
    c.values[0] = 129800;
    f.values[0] = 131450;
    f.values[1] = 136000;
    advance(20);
    expect(c.values[0] == 129800 && f.values[0] == 129800 && c.values[1] == 136000, "concurrent editing");
    f.s.control(t);
    advance(5);
    c.s.control(t);
    expect(c.s.handingOver() && c.s.flying(), "stale monitoring seat blocked during handoff");
    advance(5);
    expect(!c.s.handingOver() && !c.s.flying(), "FO acknowledged handoff");
    expect(c.s.pf.fo && f.s.pf.fo && f.s.flying(), "handoff");
    f.s.command(17, 0, t);
    f.s.command(1, 1, t);
    f.s.command(1, 2, t);
    advance(5);
    expect(c.clicks == 1 && c.down == 1 && c.up == 1 && !f.clicks, "no echo");
    f.s.control(t);
    advance(5);
    expect(!f.s.pf.fo && !c.s.pf.fo, "return");
    f.s.control(t);
    advance(5);
    c.s.control(t);
    c.s.control(t);
    advance(5);
    expect(c.s.flying() && !f.s.flying() && c.s.pf.epoch == f.s.pf.epoch, "cancelled grant");
    int before = c.sets + f.sets;
    advance(10000);
    expect(c.sets + f.sets == before, "no drift writes over 10000 ticks");
    f.s.motion.paused = true;
    advance(5);
    expect(!c.s.live(t), "paused");
    f.s.motion.paused = false;
    advance(5);
    f.s.pilot = {1, "CCA345"};
    rejects([&] { advance(5); });
    expect(!f.s.wire.open(), "second visible pilot blocked");
    f.s.pilot = {2, "CCA345A"};
    c.s.pilot = {1, "CCA345"};
    c.open(true, pin, ++port);
    f.open(false, pin, port);
    t = now();
    advance(15);
    expect(c.s.otherPilot.mode == 2 && f.s.otherPilot.mode == 1, "pilot and observer");
    int starts = 0, ends = 0;
    bool capTx = false, foTx = false;
    auto &cap = c.s.radio;
    auto &fo = f.s.radio;
    cap.output = [&](bool on) {
        expect(!on || !foTx, "no captain overlap");
        capTx = on;
        on ? ++starts : ++ends;
    };
    fo.output = [&](bool on) {
        expect(!on || !capTx, "no FO overlap");
        foTx = on;
        on ? ++starts : ++ends;
    };
    fo.button(false, true, true, t);
    expect(!fo.held, "no FO priority");
    fo.button(false, false, true, t);
    expect(!foTx, "FO waits for grant");
    advance(6);
    expect(foTx && !capTx, "FO transmitting");
    cap.button(true, false, true, t);
    expect(!capTx && cap.inhibit, "normal key respects busy");
    cap.button(true, false, false, t);
    cap.button(true, true, true, t);
    expect(!capTx && foTx, "wait for release acknowledgement");
    advance(6);
    expect(capTx && !foTx && fo.inhibit, "captain preempted FO");
    cap.button(true, true, false, t);
    advance(6);
    expect(!capTx && !foTx, "no hot mic on priority release");
    fo.button(false, false, false, t);
    fo.button(false, false, true, t);
    advance(6);
    expect(foTx, "FO can rekey");
    fo.button(false, false, false, t);
    advance(6);
    expect(!foTx && !capTx && starts == ends, "balanced keys");
    cap.button(true, false, true, t);
    fo.button(false, false, true, t);
    advance(6);
    expect(capTx && !foTx && fo.inhibit, "captain wins tie");
    cap.tick(true, true, t + 46);
    expect(!capTx && starts == ends, "45-second guard");
    fo.button(false, false, false, t);
    advance(6);
    cap.button(true, false, true, t);
    expect(capTx, "captain PTT before timeout");
    rejects([&] { c.tick(t + 2); });
    expect(!capTx && starts == ends, "timeout unkeys PTT");
    std::cout << "PTT priority, acknowledgement, tie, re-key, timeout and guard passed\n";
    expect(!c.s.wire.open(), "timeout");
    std::cout << "Loopback, 10000 ticks, collision, handoff, observer guard and timeout passed\n";
}
void peer(bool captain, int port) {
    Seat p;
    p.open(captain, "1234567890123456", port);
    double start = now();
    int step = 0;
    double end = 0;
    p.s.pilot = captain ? Pilot{1, "CPA77"} : Pilot{2, "CPA77A"};
    while (now() - start < 18) {
        auto t = now();
        p.tick(t);
        if (p.s.live(t)) {
            if (captain) {
                if (!step && p.s.pf.requestedUntil > t) {
                    expect(p.clicks == 1 && p.values[0] == 133500, "cross-platform FO radio / command");
                    p.s.control(t);
                    step++;
                }
                if (step == 1 && p.s.radio.remoteKeyed && p.s.pf.fo) {
                    p.s.radio.button(true, true, true, t);
                    step++;
                }
                if (step == 2 && p.s.radio.keyed) {
                    expect(!p.s.radio.remoteKeyed, "priority waits for FO");
                    p.s.takeControl(t);
                    step++;
                }
                if (step == 3 && !p.s.pf.fo) {
                    p.s.command(0, 0, t);
                    step++;
                    end = t + .3;
                }
                if (step == 4 && t > end)
                    break;
            } else {
                if (!step && t - start > .9) {
                    p.values[0] = 133500;
                    p.s.command(1, 0, t);
                    p.s.control(t);
                    step++;
                }
                if (step == 1 && p.s.pf.fo) {
                    p.s.radio.button(false, false, true, t);
                    step++;
                }
                if (step == 2 && p.clicks == 1 && !p.s.pf.fo) {
                    expect(p.s.radio.inhibit && !p.s.radio.keyed && p.s.radio.remoteKeyed,
                           "cross-platform priority / takeover");
                    step = 3;
                    std::this_thread::sleep_for(std::chrono::milliseconds(500));
                    break;
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(6));
    }
    expect(step == (captain ? 4 : 3), "peer test timeout");
    std::cout << (captain ? "CAPT" : "FO") << " peer exchange passed\n";
}
int main(int argc, char **argv) {
    try {
        check(startNetwork(), "network init");
        if (argc == 3)
            peer(string(argv[1]) == "host", std::stoi(argv[2]));
        else {
            unit();
            tests();
        }
        stopNetwork();
    } catch (const std::exception &e) {
        std::cerr << "Failed: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
