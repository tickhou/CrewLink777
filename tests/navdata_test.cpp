#include "../src/navdata.hpp"
#include <cassert>
#include <iostream>
#include <thread>

using namespace crew;
namespace fs = std::filesystem;
static void put(const fs::path &file, const string &body) {
    fs::create_directories(file.parent_path());
    std::ofstream stream(file, std::ios::binary);
    stream << body;
    assert(stream);
}
template <class F> static void refused(F f) {
    try {
        f();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Expected refusal");
}
static void compare(const Navigation &a, const Navigation &b, bool same = true) {
    Writer w;
    b.encode(w);
    Reader r{w.b};
    a.match(r, same);
    r.end();
}
int main(int argc, char **argv) {
    std::atomic<bool> cancelled{false};
    if (argc == 2) {
        auto n = Navigation::read(fs::u8path(argv[1]), {}, cancelled, true);
        assert(n.xpReady() && !n.ready() && n.ffCycle.empty() && n.database.empty());
        Writer w;
        n.encodeXP(w);
        Reader r{w.b};
        n.matchXP(r);
        r.end();
        std::cout << "Generic XP AIRAC " << n.xpCycle << ", native files and procedures passed\n";
        return 0;
    }
    if (argc == 3) {
        auto start = std::chrono::steady_clock::now();
        auto result = Navigation::read(fs::u8path(argv[1]), fs::u8path(argv[2]), cancelled);
        compare(result, result);
        std::cout << "FF AIRAC " << result.ffCycle << "." << result.revision
                  << ", native AIRAC " << result.xpCycle << " / FF files, XP core and CIFP scanned in "
                  << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
        return 0;
    }
    auto root = fs::temp_directory_path() / ("crew-nav-test-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(root));
    auto plane = root / "aircraft", base = root / "Custom Data";
    auto ff = base / "STSFF" / "nav-data" / "ndbl" / "data";
    auto make = [&] { return Navigation::read(root, plane, cancelled); };
    string info = "AIRAC cycle    : 2501\r\nVersion        : 1\r\n";
    put(ff / "cycle_info.txt", info);
    put(ff / "nav1.db", "left");
    put(ff / "nav2.db", "right");
    string xp = "I\n1200 Version - data cycle 2501, build 1\n";
    for (auto file : {"earth_nav.dat", "earth_fix.dat", "earth_awy.dat"})
        put(base / file, xp);
    put(base / "CIFP" / "KSEA.dat", "arrival\n");
    auto n = make();
    assert(n.ready() && n.ffCycle == "2501" && n.revision == "1");
    n.requirePlan("2501", 12);
    refused([&]{ n.requirePlan("2502", 12); });
    put(base / "CIFP" / "KSEA.dat", "arrival\r\n");
    compare(n, make());
    put(base / "CIFP" / "KSEA.dat", "another arrival\r\n");
    refused([&]{ compare(n, make()); });
    compare(n, make(), false);
    put(base / "CIFP" / "KSEA.dat", "arrival\n");
    put(base / "earth_nav.dat", xp + "fixture\n");
    refused([&]{ compare(n, make()); });
    put(base / "earth_nav.dat", "I\n1200 Version - data cycle 2502, build 1\n");
    refused(make);
    put(base / "earth_nav.dat", xp);
    put(ff / "nav2.db", "other");
    refused([&]{ compare(n, make()); });
    fs::remove(ff / "nav2.db");
    refused(make);
    // A generic plane checks only XP data and does not depend on FF's files.
    const Identity generic{"B742", "G4-0123456789ABCDEF", 12};
    auto xpOnly = Navigation::read(root, {}, cancelled, true);
    assert(xpOnly.readyFor(generic) && !xpOnly.ready() && xpOnly.ffCycle.empty());
    assert(xpOnly.core == n.core && xpOnly.procedures == n.procedures);
    xpOnly.requirePlanFor("2501", generic);
    refused([&]{ xpOnly.requirePlanFor("2502", generic); });
    Writer packet;
    xpOnly.encodeXP(packet);
    Reader peer{packet.b};
    xpOnly.matchXP(peer);
    peer.end();
    packet.b.pop_back();
    refused([&]{ Reader shortPacket{packet.b}; xpOnly.matchXP(shortPacket); });
    put(ff / "nav2.db", "right");
    put(ff / "cycle_info.txt", "AIRAC cycle : 2515\nVersion : 1\n");
    refused(make);
    put(ff / "cycle_info.txt", "AIRAC cycle : 2501\nVersion : 2\n");
    refused([&]{ compare(n, make()); });
    fs::remove_all(ff);
    put(plane / "data" / "fallbackNavdata" / "cycle_info.txt", info);
    put(plane / "data" / "fallbackNavdata" / "navdata.zip", "fallback");
    fs::create_directories(root / "Resources");
    fs::rename(base, root / "Resources" / "default data");
    auto fallback = make();
    refused([&]{ compare(n, fallback); });
    cancelled = true;
    refused(make);
    NavJob worker;
    Navigation result;
    worker.start(root, plane);
    worker.stop();
    while (!worker.finished())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    worker.poll(result);
    assert(!result.ready());
    worker.start(root, plane);
    while (!worker.finished())
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    worker.poll(result);
    compare(fallback, result);
    fs::remove_all(root);
    std::cout << "Navigation pair, revision, CIFP, CRLF, incomplete files, cancellation and fallback passed\n";
}
