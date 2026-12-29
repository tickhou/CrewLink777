#include "../src/ff_live_faults.hpp"
#include <cassert>
#include <deque>
#include <iostream>
#include <thread>

using namespace crew;
namespace fs = std::filesystem;

template <class F> static void rejects(F fn) {
    try {
        fn();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Expected FF monitor rejection");
}

static void indicators() {
    FFLiveFaults monitor;
    ExtraSystems c, f;
    c.damage.mark(0, false);
    f.damage.mark(0, false);
    c.cautions.mark(1, false);
    f.cautions.mark(1, false);
    c.breakers.mark(121, false);
    f.breakers.mark(121, false);
    c.breakers.mark(0, true); // unavailable at the other seat
    assert(monitor.update(c, f, 0).empty());
    assert(monitor.common == 3 && monitor.activeCAPT == 1 && !monitor.activeFO && !monitor.events);
    c.cautions.mark(1, true);
    assert(monitor.update(c, f, .1).empty());
    c.cautions.mark(1, false);
    assert(monitor.update(c, f, .2).empty()); // short pulse
    assert(monitor.update(c, f, .5).empty());
    c.damage.mark(0, true);
    assert(monitor.update(c, f, 1).empty());
    auto note = monitor.update(c, f, 1.3);
    assert(note.find("CAPT") != string::npos && note.find(damageNames[0]) != string::npos);
    assert(monitor.events == 1 && !monitor.different);
    assert(monitor.update(c, f, 2).empty());
    assert(!monitor.update(c, f, 2.9).empty());
    assert(monitor.different == 1 && monitor.first.find("CAPT") != string::npos);
    assert(monitor.update(c, f, 3).empty());
    f.damage.mark(0, true);
    assert(monitor.update(c, f, 3.1).empty());
    assert(monitor.update(c, f, 3.4).find("matched") != string::npos);
    assert(!monitor.different && monitor.first.empty() && monitor.events == 3);
    f.breakers.mark(121, true);
    monitor.update(c, f, 4);
    assert(monitor.update(c, f, 4.3).find("FO / FF CB") != string::npos);
    c.breakers.mark(121, true);
    monitor.update(c, f, 4.4);
    assert(monitor.update(c, f, 4.7).empty()); // catch-up is not a second pull
    assert(monitor.events == 4 && !monitor.different);
    c.cautions.mark(1, true);
    f.cautions.mark(1, true);
    monitor.update(c, f, 5);
    assert(monitor.update(c, f, 5.3).find("Both / FF lamp") != string::npos);
    f.cautions = {};
    assert(monitor.update(c, f, 5.4).empty());
    assert(monitor.update(c, f, 7.4).empty());
    assert(!monitor.different && monitor.common == 2);
    f.cautions.mark(1, false);
    assert(monitor.update(c, f, 7.5).empty());
    assert(!monitor.update(c, f, 9.1).empty()); // pre-existing mismatch, not a new edge
    assert(monitor.different == 1);
    assert(monitor.update(c, f, 9.2, false).empty());
    assert(!monitor.events && !monitor.common && monitor.last.empty());
    assert(monitor.update(c, f, 9.3).empty());
    assert(!monitor.events && !monitor.different);
    assert(c.breakers.on(121) && f.breakers.on(121)); // read-only, no actuation
    std::cout << "FF lamp, damage and breaker edges, missing refs and sustained differences OK\n";
}

struct Temp {
    fs::path root = fs::temp_directory_path() / ("crewlive-" + newCode());
    Temp() { check(fs::create_directory(root)); }
    ~Temp() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

struct Seat {
    Identity plane{"B77W", "020618", 12};
    FFLiveFaults faults;
    FFLiveFaultWatch watch;
    fs::path root, file;
    explicit Seat(const fs::path &base) : root(base) {
        file = root / "data" / "states" / "xp12" / "777-300ER" / "CLCHECK" / "failures.state.ini";
        fs::create_directories(file.parent_path());
    }
    void save(const Bytes &bytes, int stamp) const {
        std::ofstream stream(file, std::ios::binary);
        stream.write(bytes.data(), std::streamsize(bytes.size()));
        stream.close();
        check(stream.good());
        fs::last_write_time(file, fs::file_time_type::clock::now() + std::chrono::seconds(stamp));
    }
    string poll(double t, bool enable = true) {
        return watch.poll(root, plane, t, enable, faults);
    }
    void scan(double t) {
        poll(t);
        for (int i = 0; i < 2000 && watch.busy(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            poll(t);
        }
        assert(!watch.busy());
    }
    Bytes packet(double t) {
        Writer w;
        faults.write(w, t);
        assert(!w.b.empty() && w.b.size() <= 64 && w.b.find("secret") == string::npos);
        return w.b;
    }
    void accept(const Bytes &bytes, double t) {
        Reader r{bytes};
        faults.read(r, t);
        r.end();
    }
    Bytes send(Seat &to, double t) {
        auto data = packet(t);
        to.accept(data, t);
        return data;
    }
};

static Bytes sample(int n, bool active, bool reversed = false) {
    Bytes raw = "; private save\n\n[failList]\n";
    for (int i = 1; i <= n; ++i) {
        auto index = reversed ? n - i + 1 : i;
        raw += "[failList/" + std::to_string(i) + "]\ninfo>str=secret" + std::to_string(index) +
               "\nstate>num=" + (active && index == 1 ? "6" : "0") + ".000000\n";
    }
    return raw;
}

static void exchange(Seat &cap, Seat &fo, double t) {
    for (int i = 0; i < 50; ++i) {
        cap.send(fo, t + i * .03);
        fo.send(cap, t + i * .03);
    }
}

static void savedFlags(const Bytes &a, const Bytes &b, size_t count) {
    Temp temp;
    Seat c(temp.root / "captain"), f(temp.root / "officer");
    c.save(a, -120);
    f.save(b, -120);
    assert(c.packet(0).size() == 1 && !c.faults.watching());
    c.scan(1);
    c.scan(2);
    c.save(a, 1);
    c.scan(3);
    c.scan(4);
    assert(c.faults.watching() && !c.faults.peerWatching());
    for (int i = 0; i < 3; ++i) {
        assert(c.send(f, 4).size() == 1); // no consent on other seat
        assert(f.send(c, 4).size() == 1);
    }
    f.scan(5);
    f.scan(6);
    assert(f.send(c, 6).size() == 1);
    assert(c.send(f, 6).size() == 1);
    assert(f.send(c, 6).size() == 1);
    assert(c.send(f, 6).size() == 1);
    assert(c.faults.peerWatching() && f.faults.peerWatching());
    assert(!f.faults.savedFresh(6)); // existing file predates consent
    auto header = c.send(f, 6.1);
    assert(header.size() == 64);
    assert(!f.faults.savedFresh(6.1));
    rejects([&] { f.accept(header, 6.1); });
    rejects([&] { f.accept(header.substr(0, header.size() - 1), 6.1); });
    auto next = c.packet(6.2);
    auto bad = next;
    bad[7] = 4; // continuation offset must be aligned
    rejects([&] { f.accept(bad, 6.2); });
    bad = next;
    bad[1] ^= 1;
    rejects([&] { f.accept(bad, 6.2); });
    f.accept(next, 6.2);
    f.save(b, 1);
    f.scan(7);
    f.scan(8);
    exchange(c, f, 8);
    assert(c.faults.savedDifferent(10) && f.faults.savedDifferent(10));
    assert(c.faults.saved(10).find("1 saved diff") != string::npos);
    assert(!c.poll(10).empty() && c.poll(10).empty());
    assert(c.packet(10).size() == 1 && f.packet(10).size() == 1);
    f.save(a, 2);
    f.scan(11);
    f.send(c, 11);
    assert(!c.faults.savedFresh(11)); // pending save invalidated the old comparison
    f.scan(12);
    exchange(c, f, 12);
    assert(c.faults.savedFresh(14) && !c.faults.savedDifferent(14));
    assert(f.faults.saved(14).find(std::to_string(count) + " saved rows match") != string::npos);
    assert(FFCheck::readSaved(c.file) == a && FFCheck::readSaved(f.file) == a);
    assert(!c.faults.savedFresh(104) && !f.faults.savedFresh(104));
    f.save("bad file", 3);
    f.scan(105);
    f.scan(106);
    assert(f.faults.saved(106).find("Check FF") != string::npos);
    assert(f.send(c, 106).size() == 1);
    f.poll(107); // cancel while the asynchronous worker may still be running
    f.poll(107, false);
    assert(!f.faults.watching() && !f.faults.peerWatching());
    assert(f.send(c, 107).size() == 1 && !c.faults.peerWatching());
    c.watch.reset(c.faults);
    assert(!c.faults.watching());
    assert(c.packet(108).size() == 1);
    rejects([&] { c.accept(Bytes(1, char(255)), 108); });
    std::cout << count << " saved FF rows / mutual consent, stale save, chunk validation and re-save OK\n";
}

static void delayedRestart() {
    Temp temp;
    Seat c(temp.root / "c"), f(temp.root / "f");
    for (auto seat : {&c, &f}) {
        seat->scan(1);
        seat->save(sample(1225, false), 1);
        seat->scan(2);
        seat->scan(3);
    }
    std::deque<Bytes> left, right;
    auto deliver = [](std::deque<Bytes> &q, Seat &to, double t, size_t lag) {
        if (q.size() >= lag) {
            to.accept(q.front(), t);
            q.pop_front();
        }
    };
    bool restarted = false;
    double t = 4;
    for (int i = 0; i < 220; ++i, t += .033) {
        deliver(left, c, t, 4);
        deliver(right, f, t, 9);
        auto data = c.packet(t);
        right.push_back(data);
        left.push_back(f.packet(t));
        if (!restarted && data.size() > 1) {
            // Toggle off/on before even transmitting the disabled frame.
            // The old report remains in flight while the new one is prepared.
            f.poll(t, false);
            f.scan(t);
            f.save(sample(1225, true), 2);
            f.scan(t += 1);
            f.scan(t += 1);
            assert(!f.faults.savedFresh(t) && !f.faults.peerWatching());
            restarted = true;
        }
    }
    assert(restarted && f.faults.savedDifferent(t) && c.faults.savedDifferent(t));
    assert(f.faults.saved(t).find("1 saved diff") != string::npos);
    assert(c.faults.saved(t) == f.faults.saved(t));
    // Disable before the next watch poll, for instance when joining VATSIM.
    f.save(sample(1225, false), 3);
    f.scan(t += 1);
    f.scan(t += 1);
    Writer stopped;
    f.faults.write(stopped, t, false);
    assert(stopped.b == Bytes(1, 0) && !f.faults.watching() && !f.faults.savedFresh(t));
    c.accept(stopped.b, t);
    assert(!c.faults.peerWatching() && !c.faults.savedFresh(t));
    std::cout << "Delayed FF watch frames and opt-in restart during transfer OK\n";
}

int main(int argc, char **argv) {
    indicators();
    savedFlags(sample(2048, false), sample(2048, true, true), 2048);
    delayedRestart();
    // Optional read-only path to an original FF save. Only temporary, isolated
    // copies get a simulated change to the first failure flag.
    if (argc > 1) {
        const auto path = fs::u8path(argv[1]) / "failures.state.ini";
        auto original = FFCheck::readSaved(path);
        auto changed = original;
        auto i = changed.find("\nstate>num=0.000000");
        check(i != string::npos);
        changed.at(i + string("\nstate>num=").size()) = '6';
        savedFlags(original, changed, FFCheck::parseSnapshot(original).states.size());
        assert(FFCheck::readSaved(path) == original);
    }
}
