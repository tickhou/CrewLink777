#include "../src/session.hpp"
#include "../src/invite.hpp"
#include "../src/tailscale.hpp"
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
Route exampleRoute() {
    string flight =
        "I\n1100 Version\nCYCLE 2501\nADEP KJFK\nDEPRWY RW31L\nADES EGLL\nNUMENR 62\n1 KJFK ADEP 10 40 -73\n";
    for (int i = 0; i < 60; i++)
        flight +=
            "28 P" + std::to_string(i) + " DRCT 35000 52.000000 -" + std::to_string(61 - i) + ".000000\n";
    flight += "1 EGLL ADES 80 51 0\n";
    return Route::parse(flight);
}
void routeTests() {
    auto plan = exampleRoute();
    expect(plan.text.size() > 2048 && plan.legs == 62 && plan.id.size() == 10, "multi-record FMS route");
    auto dos = plan.text;
    for (size_t i = dos.size(); i > 0; i--)
        if (dos[i - 1] == '\n')
            dos.insert(i - 1, 1, '\r');
    expect(Route::parse(dos).digest == plan.digest, "Windows FMS newlines");
    rejects([&] { Route::parse(plan.text.substr(0, plan.text.size() - 20)); });
    rejects([&] { Route::parse(plan.text + string(1, 0)); });
    rejects([&] { Route::parse(plan.text + "x\n"); });
    rejects([&] { Route::parse(string(Route::maxBytes + 1, 'I')); });
    auto bad = plan.text;
    bad.replace(bad.find("EGLL"), 4, "../.");
    rejects([&] { Route::parse(bad); });
    bad = plan.text;
    bad.replace(bad.find("52.000000"), 9, "98.000000");
    rejects([&] { Route::parse(bad); });
    auto directory = fs::path(".build") / ("routes-" + newCode());
    check(fs::create_directory(directory));
    auto file = directory / (plan.id + ".fms");
    Transfer offer, received;
    offer.offer(plan, 1);
    while (offer.sending) {
        auto record = offer.next(true);
        Reader r{record};
        received.receive(r.u8(), r, false, 2);
        expect(!fs::exists(file), "no file creation on receive");
    }
    expect(received.plan.digest == plan.digest && !received.confirmed, "ready for explicit FO save");
    received.accept(directory);
    auto ack = received.next(false);
    Reader reply{ack};
    offer.receive(reply.u8(), reply, true, 3);
    expect(offer.confirmed && Route::read(file).text == plan.text, "confirmed shared CO ROUTE");
    received.accept(directory);
    rejects([&] { Route::latest(directory); });
    auto src = directory / "dispatch.fms";
    std::ofstream(src, std::ios::binary) << dos;
    expect(Route::latest(directory).id == plan.id, "preview original SimBrief export");
    std::ofstream(file, std::ios::binary) << "unrelated";
    rejects([&] { received.accept(directory); });
    expect(fs::file_size(file) == 9, "existing file preserved");
    fs::remove(file);
    fs::remove(src);
    fs::remove(directory);
    offer.offer(plan, 7);
    auto part = offer.next(true);
    rejects([&] {
        Reader r{part};
        received.receive(r.u8(), r, true, 8);
    });
    rejects([&] {
        Reader r{part};
        received.receive(r.u8(), r, false, 3);
    });
    std::cout << "FMS route parsing, opt-in save, authority, digest and collision tests passed\n";
}
void profilesTest() {
    auto id = [](string variant, int xp) {
        return Identity{variant.substr(0, 4), variant + "-0123456789ABCDEF", xp};
    };
    const auto stock = id("B738", 12);
    rejects([&] { stock.compatible(id("B738", 11)); });
    rejects([&] { stock.compatible(Identity{"B738", "B738-0123456789ABCDE0", 12}); });
    rejects([&] { id("C172G", 12).compatible(id("C172S", 12)); });
    rejects([&] { id("A333", 11).validate(); });
    rejects([&] { id("ZZZZ", 12).validate(); });
    rejects([&] { Identity{"C172", "C172G-ZZZZZZZZZZZZZZZZ", 12}.validate(); });
    rejects([&] { Identity{"B738", "020613", 12}.validate(); });
    rejects([&] { parseInvite("CL777-6 100.64.1.5 " + newCode()); });
    auto dir = fs::temp_directory_path() / ("crewlink-model-" + newCode());
    auto folder = dir / "Aircraft" / "Laminar Research" / "Boeing 737-800";
    fs::create_directories(folder);
    auto file = folder / "b738.acf";
    std::ofstream(file, std::ios::binary) << "I\n1200 Version\n" << string(20000, 'a') << "\n";
    auto original = identifyOther(file, "B738", "Alex Unruh", 12);
    std::ofstream(file, std::ios::binary) << "I\r\n1200 Version\r\n" << string(20000, 'a') << "\r\n";
    original.compatible(identifyOther(file, "B738", "Alex Unruh", 12));
    std::ofstream(file, std::ios::app) << "changed";
    rejects([&] { original.compatible(identifyOther(file, "B738", "Alex Unruh", 12)); });
    rejects([&] { identifyOther(file, "B738", "other", 12); });
    rejects([&] { identifyOther(folder / "b738_AI.acf", "B738", "Alex Unruh", 12); });
    rejects([&] { identifyOther(folder.parent_path() / "Zibo" / "b738.acf", "B738", "Alex Unruh", 12); });
    fs::remove(file);
    for (auto current = folder; current != dir; current = current.parent_path())
        fs::remove(current);
    fs::remove(dir);

    for (int xp : {11, 12}) {
        for (string name : {"C172S", "C172G", "BE58", "B738", "A333", "A321", "SR22", "RV10"}) {
            if (xp == 11 && (name == "A333" || name == "SR22" || name == "RV10"))
                continue;
            auto current = id(name, xp);
            Session local;
            local.selectProfile(current);
            expect(local.profile.glass() == (name == "C172G"), "panel variant");
            bool single = current.model == "C172" || name == "SR22" || name == "RV10";
            expect(local.profile.engineCount() == (single ? 1 : 2), "engine count");
            std::set<string> paths;
            for (const auto &d : local.specs)
                check(paths.insert(d.path).second && d.path.find("1-sim/") == string::npos &&
                          !d.valid(d.hi + 10.f),
                      "bad shared state mapping");
            for (const auto &a : local.buttons)
                check(paths.insert(a.path).second && a.button.empty() && a.path.rfind("1-sim/", 0) != 0 &&
                          a.path.find("ptt") == string::npos && a.path.find("sim/operation/") == string::npos,
                      "bad shared command mapping");
            expect(paths.size() == local.specs.size() + local.buttons.size() && local.buttons.size() >= 30,
                   "distinct aircraft mappings");
            expect(local.specs[4].label == "SQUAWK" &&
                       bool(paths.count("sim/cockpit2/controls/gear_handle_down")) ==
                           !single,
                   "radio slots and fixed landing gear");
            auto originalId = mappingId(local.specs, local.buttons);
            std::swap(local.buttons[0], local.buttons[1]);
            expect(mappingId(local.specs, local.buttons) != originalId, "ordered schema");
            std::swap(local.buttons[0], local.buttons[1]);
            local.me = current;
            local.availability = Bytes(paths.size(), 1);
            Writer w;
            w.u8(1);
            w.str(current.model);
            w.str(current.version);
            w.u8(uint8_t(xp));
            if (name == "SR22" || name == "RV10") {
                expect(paths.count("sim/GPS/g1000n1_softkey1") && paths.count("sim/GPS/g1000n3_softkey12"),
                       "stock G1000 softkeys");
                expect(bool(paths.count("sim/GPS/g1000n3_range_up")) == (name == "RV10"),
                       "no unsupported SR22 MFD range");
                expect(!paths.count("sim/GPS/g1000n3_pan_push") &&
                           bool(paths.count("sim/GPS/g1000n1_pan_push")) == (name == "RV10"),
                       "stock pan click follows the installed cockpit");
                expect(!paths.count("sim/GPS/g1000n1_com_ff") && !paths.count("sim/GPS/g1000n1_popup"),
                       "no radio replay or remote popups");
                local.nav = {"", "", "2501", {}, fingerprint("xp"), fingerprint("cifp")};
                local.nav.encodeXP(w);
            }
            w.b += originalId;
            w.u16(uint16_t(paths.size()));
            w.b += local.availability;
            w.b.back() = 0;
            Reader r{w.b};
            local.receive(r, 1.);
            expect(local.allowed(8) && local.allowed(9) && !local.allowed(unsigned(paths.size() - 1)),
                   "FF-specific fallback never applied to other aircraft");
            local.stop();
            expect(local.history.empty() && local.common.empty(), "disconnect clears activity");
        }
    }
    std::cout
        << "Aircraft profiles, pairing, mapping order, private file IDs and fallback isolation passed\n";
}

void unit() {
    for (auto text :
         {"", "[failList/2]\ninfo>str=FAKE\nstate>num=1", "[failList/1]\ninfo>str=x\nstate>num=1.5",
          "[failList/1]\ninfo>str=x\nstate>num=2\nstate>num=0", "[failList/1]\ninfo>str=X\nstate>num=9999",
          "[failList/1]\ninfo>str=FAKE"})
        rejects([&] { FFCheck::parseSnapshot(text); });
    auto sample = FFCheck::parseSnapshot(
        "; 2000\r\n[failList/1]\r\ninfo>str=Sample flag\r\nstate>num=6.0000\r\ntime>num=61.1\r\n");
    auto saved = sample.encode(FFCheck::Snapshot);
    expect(saved.find("Sample") == string::npos && saved.find("61.1") == string::npos && saved.size() == 36,
           "Only FF failure list fingerprint and state bytes on the wire");
    for (auto mode : {FFCheck::Snapshot, FFCheck::Scenario}) {
        auto shortRecord = saved.substr(1, saved.size() - 2);
        rejects([&] {
            Reader r{shortRecord};
            FFCheck::read(r, mode);
        });
    }
    FFReview review;
    auto remote = saved.substr(1);
    Reader incoming{remote};
    review.share(sample, 10);
    review.accept(incoming, FFCheck::Snapshot, 10);
    expect(review.fresh(11) && !review.fresh(101), "FF comparison freshness");
    auto album = std::filesystem::absolute(".build") / ("ff-test-" + newCode());
    auto collection = album / "data" / "scenarios";
    auto slot = album / "data" / "states" / "xp12" / "777-300ER" / "CLCHECK";
    std::filesystem::create_directories(slot);
    std::filesystem::create_directories(collection);
    std::ofstream(slot / "failures.state.ini") << "[failList/1]\ninfo>str=Sample flag\nstate>num=6";
    auto stored = FFCheck::snapshot(album, {"B77W", "020613", 12});
    expect(stored.id == sample.id && stored.states == sample.states, "Fresh FF named slot");
    std::filesystem::last_write_time(slot / "failures.state.ini",
                                     std::filesystem::file_time_type::clock::now() - std::chrono::minutes(7));
    rejects([&] { FFCheck::snapshot(album, {"B77W", "020613", 12}); });
    std::ofstream(collection / "savedScenarios.txt", std::ios::binary) << "\r\r\n \t\r\n";
    std::ofstream(collection / "createdFailureScenarios.txt") << "; time\n\n";
    rejects([&] { FFCheck::scenarios(album); });
    std::ofstream(collection / "createdFailureScenarios.txt") << "; time\nTest event\n";
    auto stamp = FFCheck::scenarios(album);
    std::ofstream(collection / "createdFailureScenarios.txt") << "; other time\nTest event\n";
    expect(FFCheck::scenarios(album).id == stamp.id, "Scenario comparison ignores local timestamps");
    Identity savedPlane{"B77W", "020613", 12};
    Bytes list;
    auto row = [](int i) {
        return "class>num=1.000000\r\ninfo>str=Unit " + std::to_string(i) +
               "\r\nstate>num=0.000000\r\ntime>num=" + std::to_string(100 + i) + ".012345\r\n";
    };
    for (int i = 1; i <= 1225; i++)
        list += "[failList/" + std::to_string(i) + "]\r\n" + row(i) + "\r\n";
    auto put = [&](string file, Bytes b) {
        std::ofstream stream(slot / file, std::ios::binary);
        stream << b;
    };
    put("failures.state.ini", list);
    put("mcp.state.ini", "[mcp/fail]\r\n" + row(30));
    put("afds.state.ini", "version=0\r\n");
    put("engines.state.ini", "mock\r\n");
    put("private.txt", "local marker");
    auto sampleTimers = FFTimers::read(album, savedPlane);
    expect(sampleTimers.times.size() == 1225 && sampleTimers.times[29] == 130012345,
           "Native timer precision");
    auto native = sampleTimers;
    for (auto &v : native.times)
        v += 123456;
    expect(sampleTimers.within(native.layout, native.times, 5000000) == 1225 &&
               sampleTimers.within(native.layout, native.times, 0) == 0,
           "Post-load saved timer comparison");
    TimerShare outTimers, inTimers;
    outTimers.offer(native, 10);
    int chunks = 0;
    while (true) {
        auto packet = outTimers.next(10);
        if (packet.empty())
            break;
        expect(packet.size() < 4000 && packet.find("Unit") == string::npos &&
                   packet.find("local marker") == string::npos,
               "Timer payload fields");
        Reader r{packet};
        expect(r.u8() == 8, "Timer message type");
        inTimers.accept(r, 10);
        if (++chunks < 4)
            expect(!inTimers.ready(10), "No partial timer imports");
    }
    expect(chunks == 4 && inTimers.ready(12) && !inTimers.ready(101) && inTimers.times == native.times,
           "Complete ordered time transfer");
    rejects([&] { FFTimers::decimal("42.12x000"); });
    rejects([&] { FFTimers::decimal("1.000000"); });
    rejects([&] {
        FFTimers::parse(
            "[failList/1]\nclass>num=1.000000\ninfo>str=Active\nstate>num=1.000000\ntime>num=300.000000\n");
    });
    rejects([&] { FFTimers::makeCopy(album, savedPlane, "bad", native.times); });
    auto output = slot.parent_path() / "CLTIMERS";
    expect(!std::filesystem::exists(output), "No invalid situation output");
    put("unexpected.bin", "no");
    rejects([&] { FFTimers::makeCopy(album, savedPlane, inTimers.layout, inTimers.times); });
    std::filesystem::remove(slot / "unexpected.bin");
    FFTimers::makeCopy(album, savedPlane, inTimers.layout, inTimers.times);
    expect(FFCheck::readSaved(slot / "failures.state.ini") == list, "Original FF save preserved");
    expect(FFTimers::parse(FFCheck::readSaved(output / "failures.state.ini")).times == native.times,
           "Copied timer list");
    expect(FFCheck::readSaved(output / "mcp.state.ini").find("130.135801") != string::npos,
           "Subsystem alias updated");
    expect(FFCheck::readSaved(output / "private.txt") == "local marker", "Local data preserved");
    rejects([&] { FFTimers::makeCopy(album, savedPlane, inTimers.layout, inTimers.times); });
    expect(FFCheck::readSaved(output / "mcp.state.ini").find("130.135801") != string::npos, "No overwrite");
    Deck xdeck, ydeck;
    xdeck.dials = ydeck.dials = 15;
    xdeck.windows[0] = ydeck.windows[0] = 1;
    expect(AutoAlign::compatible(1, xdeck, ydeck) && !AutoAlign::compatible(0, xdeck, ydeck) &&
               !AutoAlign::compatible(3, xdeck, ydeck) && !AutoAlign::compatible(2, xdeck, ydeck),
           "Unknown units fail closed");
    xdeck.windows[3] = ydeck.windows[3] = 0;
    expect(AutoAlign::compatible(0, xdeck, ydeck), "Known heading");
    xdeck.modes[0] = 1;
    ydeck.modes[0] = 0;
    expect(!AutoAlign::compatible(1, xdeck, ydeck), "Mismatched servo state");
    AutoAlign latch;
    expect(
        !latch.propose(1, 12000, 10000, false, true, 1) && !latch.propose(1, 12000, 10000, false, true, 2) &&
            latch.propose(1, 12000, 10000, false, true, 3) && !latch.propose(1, 12000, 10000, false, true, 8),
        "One bounded auto correction");
    expect(!latch.propose(1, 12000, 12000, false, true, 9) &&
               !latch.propose(1, 22000, 12000, false, true, 10) &&
               !latch.propose(1, 22000, 12000, false, true, 15),
           "No large auto changes");
    std::cout << "1225 timer round trip, subsystem aliases, copy isolation and MCP limits passed\n";
    std::filesystem::remove_all(album);
    std::cout << "FF named snapshots, stale and incomplete records, scenario fingerprints passed\n";
    profilesTest();
    routeTests();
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
    expect(newCode().size() == 32, "code size");
    auto code = newCode();
    rejects([&] { parseInvite("CL777-15 100.64.1.2 " + code); });
    auto parsed = parseInvite(invitation("100.64.1.2", code) + "\n");
    expect(parsed.first == "100.64.1.2" && parsed.second == code, "clipboard invite");
    rejects([&] { parseInvite("CL777-16 1.2.3.4 " + code); });
    rejects([&] { parseInvite("CL777-16 100.64.1.5 " + code + " unexpected"); });
    rejects([&] { parseInvite("CL777-12 10.0.0.2 " + code); });
    rejects([&] { parseInvite("CL777-11 10.0.0.2 " + code); });
    rejects([&] { parseInvite("CL777-9 10.0.0.2 " + code); });
    rejects([&] { parseInvite("CL777-8 10.0.0.2 " + code); });
    rejects([&] { parseInvite("CL777-7 10.0.0.2 " + code); });
    rejects([&] { parseInvite("CL777-2 10.0.0.2 " + code); });
    rejects([&] { parseInvite("CL777-16 10.0.0.2 1234567890123456"); });
    rejects([&] { parseInvite("CL777-16 10.0.0.2 " + string(32, 'G')); });
    RecordStream tx, rx, wrong;
    tx.init(code, "test/forward");
    rx.init(code, "test/forward");
    wrong.init(code, "test/return");
    string plain = "test control record";
    auto first = tx.seal(plain), second = tx.seal(plain);
    expect(first != second && first.find(plain) == string::npos, "record encryption");
    expect(rx.open(first) == plain && rx.open(second) == plain, "ordered encrypted records");
    rejects([&] { rx.open(second); });
    rejects([&] { wrong.open(first); });
    rx.init(code, "test/forward");
    rejects([&] { rx.open(second); });
    for (unsigned i = 0; i < first.size(); i++) {
        auto changed = first;
        changed[i] ^= 1;
        rx.init(code, "test/forward");
        rejects([&] { rx.open(changed); });
    }
    rx.reset();
    rejects([&] { rx.open(first); });
    rejects([&] { tx.seal(string(4081, 'X')); });
    InputLimit budget;
    budget.consume(0, 132, 64);
    budget.consume(0, 0, 64);
    rejects([&] { budget.consume(0, 0, 1); });
    budget = {};
    for (int i = 0; i < 48; i++)
        budget.consume(7, 0, 0);
    rejects([&] { budget.consume(7, 0, 0); });
    budget = {};
    budget.consume(1, 256, 1);
    rejects([&] { budget.consume(1, 256, 1); });
    Motion a;
    a.load.valid = a.load.parked = a.load.stationMode = true;
    a.load.layout = 0x46a9;
    a.load.empty = 150000;
    a.load.payload = 40000;
    a.load.cg = .23f;
    a.load.mac = 24;
    a.load.stations = {10000, 30000};
    a.load.tanks = {20000, 27000, 20000};
    expect(a.load.consistent(257000, 67000), "valid load sheet");
    expect(!a.load.consistent(257000, 0), "wrong fuel sum");
    expect(!a.load.consistent(287000, 67000), "wrong gross weight");
    a.deck.moves[1] = {4, 35000, false};
    a.deck.moves[2] = {6, .78f, true};
    a.columns.mask = 63;
    a.columns.value = {12, 15, 12, 10, 14, 10};
    a.systems.available = 3;
    a.systems.lamps = 2;
    a.systems.n1 = {66, 67};

    a.extra.parked = true;
    a.extra.consent = 3;
    a.extra.ramp.mark(0, true);
    a.extra.ramp.mark(1, false);
    a.extra.cautions.mark(4, true);
    a.extra.positions.set(5, .48);
    a.extra.positions.set(45, .91);
    a.extra.positions.set(22, std::numeric_limits<double>::quiet_NaN());
    a.extra.damage.mark(21, true);
    a.extra.overhead.mark(29, true);
    a.extra.bp = {uint8_t(TugState::Present | TugState::Running), 2, 75412};
    a.extra.failures.mark(0, true);
    a.extra.failures.mark(31, false);
    a.extra.failures.mark(Failures::count - 1, true);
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
    expect(p.columns.value == a.columns.value && p.deck.moves[1].target == 35000 && p.deck.moves[2].mach,
           "3D controls roundtrip");
    expect(p.systems.lamps == 2 && p.systems.n1[0] == 66, "systems roundtrip");
    {
        Motion multi = a;
        multi.thrust = {.1f, .2f, .3f, .4f};
        for (int engines = 1; engines <= 4; ++engines) {
            Writer packet;
            multi.write(packet, engines);
            expect(packet.b.size() == out.b.size() + 4 * size_t(std::max(0, engines - 2)), "throttle slots");
            Reader wire{packet.b};
            auto received = Motion::read(wire, engines);
            wire.end();
            for (int i = 0; i < engines; ++i)
                expect(received.thrust[i] == multi.thrust[i], "per-engine throttle");
            if (engines == 4)
                rejects([&] { Reader wrong{packet.b}; Motion::read(wrong, 2); wrong.end(); });
        }
        rejects([&] { Writer invalid; multi.write(invalid, 0); });
        rejects([&] { Reader invalid{out.b}; Motion::read(invalid, 5); });
        multi.thrust[3] = 1.51f;
        rejects([&] { Writer bad; multi.write(bad, 4); Reader wire{bad.b}; Motion::read(wire, 4); });
    }
    expect(p.load.parked && p.load.tanks == a.load.tanks && p.load.stations == a.load.stations &&
               p.load.cg == a.load.cg && p.load.layout == a.load.layout,
           "load transport");
    rejects([] {
        Writer w;
        Load l;
        l.valid = true;
        l.empty = 155000;
        l.tanks[2] = -5;
        l.write(w);
        Reader reader{w.b};
        Load::read(reader);
    });
    expect(p.extra.parked && p.extra.consent == 3 && p.extra.ramp.has(1) && !p.extra.ramp.on(1) &&
               p.extra.cautions.on(4) && p.extra.failures.has(31) &&
               p.extra.failures.on(Failures::count - 1) && p.extra.diff(a.extra).empty(),
           "Ramp and failure state round trip");
    expect(p.extra.bp.tug == 2 && p.extra.bp.library == 75412 && p.extra.tugBusy() &&
               p.extra.overhead.on(29) && p.extra.damage.on(21) &&
               p.extra.positions.at(45) == 91 && p.extra.positions.at(5) == 48 &&
               p.extra.positions.at(22) == RampPositions::missing, "service state round trip");
    p.extra.failures.mark(31, true);
    expect(p.extra.diff(a.extra).find("FAIL /") == 0, "Failure mismatch");
    p.extra.cautions.mark(4, false);
    expect(p.extra.diff(a.extra) == cautionNames[4], "FF warning mismatch");
    p.extra.cautions.mark(4, true);
    p.extra.consent = 0;
    Writer minimal;
    p.extra.write(minimal);
    expect(minimal.b.size() == 209 + FmcLive::wireSize + EngineFrame::bytes, "No failure switch or XP gauges when disabled");
    for (int kind : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}) {
        auto bad = minimal.b;
        if (!kind)
            bad[49] = char(0x80); // unknown BP flag
        if (kind == 1)
            bad[5] = 8;
        if (kind == 2)
            bad[12] = char(0x80);
        if (kind == 3)
            bad[50] = char(4); // no custom tug names
        if (kind == 4)
            bad[59] = char(101); // animation outside range
        if (kind == 5)
            bad[58] = char(0x80); // unsupported mesh
        if (kind == 6)
            bad[175] = char(32); // invalid option
        if (kind == 7)
            bad[177] = char(0x80); // invalid cover mask
        if (kind == 8)
            bad[178] = 1; // reserved port
        if (kind == 9)
            bad[191] = char(128); // invalid door mask
        if (kind == 10)
            bad[207] = char(128); // invalid mirrored CB
        rejects([&] {
            Reader test{bad};
            ExtraSystems x;
            x.read(test);
        });
    }
    // Account for every maximum-size fixed field, full change queue and
    // 64 simultaneous CDU guards including the framing sequence number.
    expect(out.b.size() + SystemReadings::wireBytes - 1 + 15 + EfbFrame::maxBytes + FFLiveFaults::maxBytes
               + 2 * 5 + 8 + 32 + 16 + 13 + 14 + 256 * 9 + 64 * 6 <= 4080,
           "Maximum frame fits record");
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
    rejects([] {
        Writer w;
        Motion m;
        m.columns.mask = 1;
        m.columns.value[0] = 200;
        m.write(w);
        Reader r{w.b};
        Motion::read(r);
    });
    rejects([] {
        Writer w;
        Motion m;
        m.deck.moves[1] = {2, 95000, false};
        m.write(w);
        Reader r{w.b};
        Motion::read(r);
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
    for (int i = 0; i < 5; i++) {
        int axis = i == 4 ? 2 : i;
        bool mach = i == 4;
        float start[] = {359, 10000, 250, -1200, .76f};
        float end[] = {2, 13500, 221, 200, .82f};
        float step[] = {1, 100, 1, 100, .01f};
        Rotary sender, receiver;
        double time = 1;
        sender.observe(axis, false, start[i], 0, true, true, mach, time);
        sender.observe(axis, false, end[i], 22, true, true, mach, time + .03);
        auto turn = sender.publish(time + .04);
        expect(turn.stamp == 2 && turn.target == end[i], "mouse produced a target");
        receiver.accept(axis, turn, true, true, mach, time + .04);
        float v = start[i];
        for (int n = 0; n < 55; n++) {
            time += .051;
            int pulses = receiver.drive(axis, v, true, mach, time);
            expect(std::abs(pulses) <= 4, "pulse bound");
            v += pulses * step[i];
            if (!axis)
                v = std::fmod(v + 360.f, 360.f);
        }
        expect(!receiver.pending && receiver.problem.empty() && std::abs(v - end[i]) <= tolerance(axis, mach),
               "knob convergence");
        receiver.accept(axis, turn, true, true, mach, time);
        expect(!receiver.pending, "old target ignored");
    }
    Rotary stream;
    for (unsigned i = 1; i <= 9; i++) {
        double time = 1. + .033 * i;
        stream.accept(1, {2 * i, 10000.f + 100 * i, false}, true, true, false, time);
        int pulses = stream.drive(1, 10000, true, false, time);
        if (i == 2)
            expect(pulses == 1, "continuous motion can start while new targets arrive");
        if (i > 2)
            expect(!pulses, "no bursts without movement");
    }
    expect(!stream.problem.empty(), "stalled streaming selector detected");
    Systems sys, peer;
    sys.cdu[2] = {1, 234, 567};
    peer.cdu[2] = {1, 234, 567};
    expect(sys.compare(peer).empty(), "matching CDU");
    peer.cdu[2].title = 42;
    expect(sys.compare(peer) == "CDU C PAGE", "center CDU divergence");
    peer.cdu[2].power = unknown;
    expect(sys.compare(peer).empty(), "missing CDU data");
    auto legs = [](string wp, string eta) {
        string text(14 * 24, ' ');
        text.replace(0, 14, "ACT RTE 1 LEGS");
        text.replace(2 * 24, 5, "AGNES");
        text.replace(4 * 24, wp.size(), wp);
        text.replace(2 * 24 + 15, eta.size(), eta);
        CduCheck screen{1, 123, 456};
        screen.readPrompts(text.c_str(), 14, 24);
        Writer wire;
        screen.write(wire);
        expect(wire.b.find("AGNES") == string::npos && wire.b.size() == 18, "CDU checks only");
        Reader read{wire.b};
        return CduCheck::read(read);
    };
    auto earlier = legs("GULP1", "1213Z"), later = legs("GULP1", "1218Z"), other = legs("GULP2", "1213Z");
    expect(earlier.fixes && earlier.compare(later).empty(), "ignore changing predictions on LEGS");
    expect(earlier.compare(other) == "LEGS FIXES", "same page but different visible waypoint");
    other.readPrompts("", 0, 0);
    expect(!other.fixes && earlier.compare(other).empty(), "unknown screen suppresses waypoint comparison");
    Rotary r1;
    r1.observe(1, true, 30000, 0, true, true, false, 1);
    r1.observe(1, true, 31000, 0, true, true, false, 1.05);
    expect(!r1.publish(1.06).stamp, "automatic changes cannot drive a knob");
    r1.accept(1, {2, 32000, false}, true, true, false, 2);
    expect(r1.drive(1, 31000, true, false, 2.05) == 1, "first step");
    expect(!r1.drive(1, 31000, true, false, 2.4) && !r1.pending && !r1.problem.empty(),
           "stalled selector stops");
    r1.accept(2, {4, .78f, true}, true, true, false, 3);
    expect(!r1.pending, "Mach KIAS conflict");
    Rotary speed;
    speed.observe(2, true, 250, 0, true, true, false, 1);
    speed.observe(2, true, 251, 1, true, true, false, 1.02);
    expect(speed.publish(1.03).stamp != 0, "IAS movement");
    speed.observe(2, true, .78f, 1, true, true, true, 1.04);
    expect(!speed.publish(1.05).stamp, "IAS to Mach conversion cannot create or replay a command");
    Deck left, right;
    left.dials = right.dials = 15;
    left.windows = right.windows = {1, 1, 1, 1, 1};
    left.modes[9] = right.modes[9] = 0;
    for (int i : {0, 3})
        expect(left.canTurn(i, right) && !left.commonUnits(i, right), "TRK/FPA native detents only");
    ModeMonitor alternate;
    for (double t : {1., 3.})
        alternate.update(left, right, {10, 5000, 250, -900}, {95, 5000, 250, 500}, t);
    expect(alternate.warning.empty(), "No comparison of hidden HDG or V/S in TRK/FPA");
    right.modes[9] = 1;
    expect(!left.canTurn(2, right), "IAS vs Mach detent blocked");
    right.modes[9] = 0;
    right.windows[1] = 0;
    right.windows[2] = 0;
    expect(!left.canTurn(2, right) && !left.canTurn(3, right), "Closed SPD and VS blocked");
    left.windows[3] = right.windows[3] = unknown;
    expect(!left.canTurn(0, right) && left.canTurn(1, right), "Unknown track mode only blocks HDG");
    right.windows[0] = 0;
    expect(!left.canTurn(1, right), "Unpowered MCP blocked");
    ModeMonitor monitor;
    Deck a1, b1;
    a1.lamps[0] = 0;
    b1.lamps[0] = 1;
    monitor.update(a1, b1, {}, {}, 1);
    monitor.update(a1, b1, {}, {}, 1.1);
    expect(monitor.warning.empty(), "ignore transient lamp mismatch");
    monitor.update(a1, b1, {}, {}, 2.4);
    expect(monitor.warning.find("LNAV") != string::npos, "persistent lamp mismatch");
    a1.lamps[0] = 1;
    monitor.update(a1, b1, {}, {}, 2.5);
    expect(monitor.warning.empty(), "mismatch resolved");
    a1.modes[3] = 1;
    b1.modes[3] = 2;
    monitor.update(a1, b1, {}, {}, 3);
    monitor.update(a1, b1, {}, {}, 5);
    expect(monitor.warning.find("LATERAL") != string::npos, "mode disagreement");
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
        s.motion.deck.windows = {1, 1, 1, 0, 0}; // powered MCP, HDG and V/S, both windows open
        s.motion.deck.modes[9] = 0;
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
        s.nav = { "2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp") };
    }
    void tick(double t) {
        s.tick(t, [&] {
            for (unsigned i = 0; i < values.size(); i++)
                s.local(i, values[i], t);
        });
    }
};
void inFlightRecordTests() {
    Session fo;
    fo.active = true;
    fo.motion.extra.parked = fo.other.extra.parked = true;
    TimerShare sender;
    FFTimers list;
    list.layout = fingerprint("interrupted timers");
    list.times.assign(961, FFTimers::low);
    sender.offer(list, 10);
    auto receive = [&](const Bytes &packet, double t) {
        fo.clock.last = t;
        Reader r{packet};
        fo.receive(r, t);
        r.end(); // same whole-record check as Link::poll
    };
    receive(sender.next(10), 10);
    expect(fo.timers.times.size() == 320 && !fo.timers.ready(10), "partial timer receipt");
    fo.motion.paused = true;
    auto cancelled = sender.next(10.1);
    receive(cancelled, 10.1);
    expect(fo.timers.times.empty() && !fo.timers.ready(10.1), "cancel queued timer on pause");
    rejects([&] { receive(cancelled.substr(0, cancelled.size() - 1), 10.1); });
    rejects([&] { receive(cancelled + "!", 10.1); });
    auto bad = cancelled;
    bad.replace(bad.size() - sizeof(uint64_t), sizeof(uint64_t), sizeof(uint64_t), '\0');
    rejects([&] { receive(bad, 10.1); });
    fo.motion.paused = false;
    receive(sender.next(10.2), 10.2);
    receive(sender.next(10.3), 10.3);
    expect(fo.timers.times.empty() && !fo.timers.ready(10.3), "discard orphaned continuations");
    sender.offer(list, 14);
    receive(sender.next(14), 14);
    receive(sender.next(14.1), 17.1);
    expect(fo.timers.times.empty() && !fo.timers.ready(17.1), "expired transfer stays cancelled");
}
void rapidTuningTests() {
    const auto specs = fields();
    for (unsigned i = 0; i < 4; ++i) {
        const auto &d = specs[i];
        Register reg;
        expect(reg.receive(3, 125100, 10), "new COM target");
        expect(!reg.edit(false, 121700, 10.01, d) && !reg.edit(false, 121700, 10.02, d) &&
                   reg.observed == 125100 && reg.quietUntil > 10.02,
               "stale readback cannot confirm or echo");
        expect(!reg.edit(false, 125100, 10.03, d) && reg.revision == 3, "no echo on confirmation");
        expect(reg.edit(false, 133500, 10.04, d) && reg.revision == 4, "immediate COM retune");
        expect(!reg.edit(false, 133500, 10.05, d), "one edit per retune");
        expect(reg.receive(5, 125100, 11) && !reg.edit(false, 133500, 11.35, d),
               "late rejected write is not a local retune");
    }
    Register gear;
    expect(gear.receive(3, 1, 10) && !gear.edit(false, 1, 10.01, specs[5]) &&
               !gear.edit(false, 0, 10.02, specs[5]) && gear.quietUntil > 10.02,
           "gear keeps its animation guard");
    std::cout << "COM1/2 active and standby rapid retune, stale feedback and no echo passed\n";
}
void liveCrewTests() {
    for (const auto &aircraft : {"B772", "B77W"}) {
        Seat left, right;
        auto &c = left.s, &f = right.s;
        auto secret = newCode();
        left.open(true, secret, 0, {aircraft, "020618", 12});
        right.open(false, secret, c.wire.listeningPort(), {aircraft, "020618", 12});
        double t = now();
        auto advance = [&](int count) {
            for (int i=0; i<count; ++i) {
                t += .034;
                left.tick(t);
                right.tick(t);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        };
        c.motion.extra.parked = f.motion.extra.parked = true;
        c.motion.extra.damage.mark(0, false);
        f.motion.extra.damage.mark(0, true);
        c.motion.extra.fmc.xp = {3, 1, 21, 22};
        f.motion.extra.fmc.xp = {3, 1, 21, 23};
        c.motion.deck.afds.observe(AFDS::Servo2, 1);
        f.motion.deck.afds.observe(AFDS::Servo2, 0);
        advance(80);
        expect(c.touchWindow(t) && f.touchWindow(t), "parked XP12 pair");
        expect(c.liveFaults.different == 1 && f.liveFaults.different == 1 &&
               !c.motion.extra.damage.on(0), "FF alert does not inject failure");
        expect(c.motion.extra.fmc.xpStatus(c.other.extra.fmc).find("altitudes differ") != string::npos &&
               f.motion.deck.afds.differs(AFDS::Servo2, f.other.deck.afds), "FMS and FD path through TCP");
        c.touch.arm(18703,t);
        f.touch.arm(20003,t);
        auto device = [&](Session &seat,int id,int action) {
            auto v = seat.touch.get(1,t);
            v[4] = id;
            v[5] = action;
            v[6] = 2500; v[7] = 2500; v[8] = 4500; v[9] = 9000; v[10] = 40;
            v[11] = seat.touch.side[1].incoming.serial;
            return seat.touch.set(1,v,t);
        };
        expect(device(c,5,1) && device(f,6,1), "both EFB clients registered");
        advance(6);
        expect(device(f,6,2), "FO touch queued after both arms");
        advance(4);
        expect(c.touch.get(1,t)[5] == 1 && c.touch.get(1,t)[8] == 4500 && !c.touch.get(0,t)[5] &&
               device(c,5,3), "CAPT sees only right EFB drag");
        advance(4);
        expect(f.touch.get(1,t)[11] == 1 && !c.touch.get(1,t)[5] && !f.touch.get(1,t)[5],
               "gesture acknowledgement with no echo");
        f.motion.extra.consent |= ExtraSystems::Tow;
        advance(4);
        expect(!c.touch.enabled(t) && !f.touch.enabled(t), "tow cancels both devices");
        f.motion.extra.consent = 0;
        c.pilot={1,""}; f.pilot={2,""};
        advance(6);
        expect(c.voiceLive(t) && f.voiceLive(t) && !c.touchWindow(t), "xPilot seat roles");
        VoiceCheck::State key;
        key.observe(VoiceCheck::State::Key,1);
        f.voice.observe(key,true,true,t);
        advance(4);
        expect(!c.voice.canConfirm(t), "wait for FO release");
        key.observe(VoiceCheck::State::Key,0);
        f.voice.observe(key,false,true,t);
        advance(4);
        expect(c.voice.canConfirm(t), "manual acknowledgement offered");
        c.voice.confirm(t);
        advance(4);
        expect(f.voice.other.heard == 1 && !c.radio.keyed && !f.radio.keyed, "confirmation without transmit");
        c.motion.paused=true;
        advance(4);
        expect(!c.voice.mine.heard && !f.voice.other.heard && !c.liveFaults.common && !f.liveFaults.common,
               "pause clears cached checks");
        std::cout << aircraft << " XP12 crew TCP: fault indication, FMS, AFDS, FO EFB drag, ACK, tow and PTT passed\n";
    }
}
void tests() {
    liveCrewTests();
    rapidTuningTests();
    inFlightRecordTests();
    for (bool slowHost : {false, true}) {
        Seat left, right;
        auto key = newCode();
        left.open(true, key, 0);
        right.open(false, key, left.s.wire.listeningPort());
        auto &slower = slowHost ? left.s : right.s;
        auto nav = slower.nav;
        slower.nav = {};
        double tick = now();
        for (int i = 0; i < 60; ++i) {
            if (i == 30) {
                expect(!slower.earlyHello.empty() && !left.s.active && !right.s.active &&
                           !left.sets && !right.sets, "no early control while checking navigation");
                tick += 12;
                slower.nav = nav;
            }
            tick += .034;
            left.tick(tick);
            right.tick(tick);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        expect(left.s.active && right.s.active, "deferred preflight succeeds in either order");
    }
    Seat c, f;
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
    c.open(true, pin, 0);
    f.open(false, pin, c.s.wire.listeningPort());
    f.s.nav.database[1] ^= 1;
    rejects([&] { advance(20); });
    expect(!c.s.active && !f.s.active && !c.sets && !f.sets, "same AIRAC with altered FF files refused");
    c.s.stop();
    f.s.stop();
    c.open(true, pin, 0);
    f.open(false, newCode(), c.s.wire.listeningPort());
    rejects([&] { advance(20); });
    expect(!c.s.active && !f.s.active, "wrong code");
    f.s.stop();
    c.s.stop();
    c.open(true, pin, 0);
    f.open(false, pin, c.s.wire.listeningPort(), {"B77W", "020613", 12});
    rejects([&] { advance(20); });
    expect(f.sets == 0 && c.sets == 0, "no writes on mismatch");
    c.s.stop();
    f.s.stop();
    c.open(true, pin, 0, {"B772", "020618", 12});
    f.open(false, pin, c.s.wire.listeningPort(), {"B772", "020607", 11});
    string reason;
    try {
        advance(20);
    } catch (const std::runtime_error &e) {
        reason = e.what();
    }
    expect(reason == "Match FF / local 2.6.7 / peer 2.6.18" ||
               reason == "Match FF / local 2.6.18 / peer 2.6.7",
           "show both FF versions when preflight refuses pairing");
    expect(!c.s.active && !f.s.active && !f.sets && !c.sets, "no writes on different FF versions");
    c.s.stop();
    f.s.stop();
    std::swap(f.s.buttons[0], f.s.buttons[1]);
    c.open(true, pin, 0);
    f.open(false, pin, c.s.wire.listeningPort());
    rejects([&] { advance(20); });
    expect(f.sets == 0 && c.sets == 0, "same-sized different mappings rejected before writes");
    c.s.stop();
    f.s.stop();
    std::swap(f.s.buttons[0], f.s.buttons[1]);
    c.open(true, pin, 0);
    f.open(false, pin, c.s.wire.listeningPort(), {"B772", "020613", 11});
    f.values[0] = 128000;
    advance(20);
    expect(c.s.active && f.s.active && f.values[0] == 121700, "captain initial sync");
    expect(!c.s.allowed(8) && !c.s.allowed(9), "FF lever preference");
    c.s.motion.extra.parked = f.s.motion.extra.parked = true;
    advance(5);
    FFTimers countdowns;
    countdowns.layout = fingerprint("paired timers");
    countdowns.times.assign(1225, FFTimers::low);
    c.s.timers.offer(countdowns, t);
    advance(2);
    expect(!f.s.timers.times.empty() && !f.s.timers.ready(t), "timer transfer in progress");
    f.s.motion.paused = true;
    advance(5);
    expect(c.s.active && f.s.active && !f.s.timers.total && !c.s.timers.total,
           "pause midway through transfer kept both seats paired");
    f.s.motion.paused = false;
    advance(5);
    expect(c.s.live(t) && f.s.live(t) && !f.s.timers.ready(t), "resume without stale timers");
    c.s.timers.offer(countdowns, t);
    advance(10);
    expect(f.s.timers.ready(t) && f.s.timers.times == countdowns.times, "fresh offer after pause");
    c.s.motion.extra.parked = f.s.motion.extra.parked = false;
    advance(5);
    std::cout << "Interrupted FF timer transfer, delayed chunks and fresh paired resend passed\n";
    c.values[0] = 129800;
    f.values[0] = 131450;
    f.values[1] = 136000;
    advance(20);
    expect(c.values[0] == 129800 && f.values[0] == 129800 && c.values[1] == 136000, "concurrent editing");
    rejects([&] { f.s.takeControl(t); });
    rejects([&] { c.s.control(t); });
    expect(c.s.flying() && !f.s.flying(), "no unauthorized FO takeover");
    f.s.control(t);
    expect(f.s.requestFO && f.s.pf.requestedUntil > t, "FO request queued locally");
    f.s.motion.paused = true;
    advance(4);
    f.s.motion.paused = false;
    advance(4);
    expect(c.s.live(t) && f.s.live(t) && !f.s.requestFO && !f.s.pf.requestedUntil &&
               !c.s.pf.requestedUntil && c.s.flying(),
           "cancelled unsent request allows immediate re-request after pause");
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
    f.s.command(rotaryCommand(2, true), 0, t);
    f.s.motion.deck.modes[9] = 1;
    advance(3);
    expect(c.clicks == 1, "queued IAS detent cannot turn Mach");
    f.s.motion.deck.modes[9] = 0;
    advance(3);
    f.s.command(rotaryCommand(3, true), 0, t);
    t += .034;
    f.tick(t);
    c.s.motion.deck.windows[2] = 0;
    c.tick(t);
    advance(3);
    expect(c.clicks == 1, "V/S window closed while the peer detent was in transit");
    c.s.motion.deck.windows[2] = 1;
    advance(3);
    f.s.command(rotaryCommand(3, true), 0, t);
    advance(3);
    expect(c.clicks == 2, "fresh V/S input accepted after reopening");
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
    f.s.command(2, 0, t);
    expect(f.s.events.empty(), "no commands while paused");
    f.s.motion.paused = false;
    advance(5);
    f.s.pilot = {1, "CCA345"};
    rejects([&] { advance(5); });
    expect(!f.s.wire.open(), "second visible pilot blocked");
    f.s.pilot = {2, "CCA345A"};
    c.s.pilot = {1, "CCA345"};
    c.open(true, pin, 0);
    f.open(false, pin, c.s.wire.listeningPort());
    t = now();
    advance(15);
    expect(c.s.otherPilot.mode == 2 && f.s.otherPilot.mode == 1, "pilot and observer");
    expect(c.s.otherPilot.call.empty() && f.s.otherPilot.call.empty(), "callsign private by default");
    f.s.shareCallsign = true;
    advance(5);
    expect(c.s.otherPilot.call == "CCA345A" && f.s.otherPilot.call.empty(), "callsign opt-in one direction");
    f.s.shareCallsign = false;
    advance(5);
    expect(c.s.otherPilot.call.empty(), "callsign hidden again");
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
    cap.button(true, false, true, t);
    advance(5);
    expect(fo.remoteKeyed, "FO knows Captain is transmitting");
    fo.button(false, false, true, t);
    cap.button(true, false, false, t);
    advance(6);
    expect(fo.inhibit && !foTx && !capTx && starts == ends,
           "busy FO press must not transmit after Captain releases between frames");
    fo.button(false, false, false, t);
    fo.button(false, false, true, t);
    expect(!foTx, "FO waits for grant");
    advance(6);
    expect(foTx && !capTx, "FO transmitting");
    cap.button(true, false, true, t);
    expect(!capTx && cap.inhibit, "normal key respects busy");
    cap.button(true, false, false, t);
    cap.button(true, true, true, t);
    expect(!capTx && foTx, "wait for release acknowledgement");
    cap.button(true, true, false, t);
    cap.button(true, false, true, t);
    advance(6);
    expect(cap.inhibit && !capTx && !foTx && starts == ends,
           "ordinary Captain key must not queue behind a pending remote release");
    cap.button(true, false, false, t);
    fo.button(false, false, false, t);
    fo.button(false, false, true, t);
    advance(6);
    expect(foTx && !capTx, "FO re-key after cancelled priority");
    cap.button(true, true, true, t);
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
void peer(bool captain, int port, bool localTail = false) {
    Seat p;
    if (localTail) {
        // Test both binaries through one real local userspace daemon. The
        // orchestration process supplies only its own address and a fresh code.
        TailEndpoint endpoint;
        string code;
        endpoint.enabled = true;
        check(bool(std::cin >> endpoint.ip >> endpoint.socks >> code) && endpoint.ready() && validCode(code));
        auto path = endpoint.route(captain, parseInvite(invitation(endpoint.ip, code)).first);
        p.s.start(captain, path.socketIP, code, {"B772", "020613", 12},
                  Bytes(p.s.specs.size() + p.s.buttons.size(), 1), now(), Port, path.localSocks);
        p.s.nav = { "2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp") };
        wipe(code);
    } else
        p.open(captain, "1234567890123456ABCDEF0123456789", port);
    if (captain)
        std::cout << "Host listening" << std::endl;
    double start = now();
    int step = 0;
    double end = 0;
    // Offline first. Both terminals opt in and the FO selects PROG once.
    // End the linked keyboard session before the legacy mock radio / handoff test.
    p.s.motion.ground = p.s.motion.extra.parked = true;
    bool armed=false, sent=false, done=false;
    unsigned accepted=0;
    string results(14*24,' ');
    results.replace(0,9,"PERF INIT");
    p.s.shared.apply = [&](unsigned unit,unsigned key,uint32_t raw) {
        expect(captain && unit==0 && key==13 && !accepted && raw==CduCheck::checksum(results.data(),336),
               "only CAPT receives the FO key");
        ++accepted;
        results.replace(0,9,"PROGRESS ");
        results.replace(2*24,9,"ETA 1523Z");
        return true;
    };
    results.replace(13*24,7,"PRIVATE");
    if (!captain) {
        p.s.motion.columns.mask = 63;
        p.s.motion.columns.value = {11, -32, 11, 11, -32, 11};
        p.s.motion.deck.moves[1] = {2, 35000, false};
        p.s.motion.dials[1] = 35000;
        p.s.motion.deck.lamps[0] = 1;
    }
    while (now() - start < 18) {
        auto t = now();
        p.tick(t);
        if (p.s.live(t)) {
            p.s.mirror.select(0);
            if (captain) {
                p.s.mirror.capture(0,t,results.data());
                p.s.sharedStamp = CduCheck::checksum(results.data(),336);
            }
            if (!done) {
                if (!armed && p.s.canStartKeys(t)) {
                    p.s.startKeys(t);
                    armed = true;
                }
                if (!captain && armed && !sent && p.s.queueKey(13,t)) sent=true;
                auto screen = p.s.mirror.view(t);
                if (!captain && sent && p.s.shared.accepted()==1 && screen &&
                    string(screen->symbols.data()+48,9)=="ETA 1523Z") {
                    p.s.endKeys(t);
                    done=true;
                }
                if (captain && accepted==1 && p.s.shared.selected()<0) done=true;
                if (!done) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(6));
                    continue;
                }
                std::cout << (captain ? "CAPT applied one PROG" : "FO received new page and acknowledgment")
                          << std::endl;
                p.s.pilot = captain ? Pilot{1, "CPA77"} : Pilot{2, "CPA77A"};
            }
            if (captain) {
                if (!p.s.route.plan.ready())
                    p.s.route.offer(exampleRoute(), t);
                if (!step && p.s.pf.requestedUntil > t) {
                    expect(p.s.other.columns.value[4] == -32 && p.s.other.columns.mask == 63,
                           "FO yoke across transport");
                    expect(p.s.other.deck.moves[1].target == 35000 && p.s.other.deck.lamps[0] == 1,
                           "FO MCP across transport");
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
                if (!step && t - start > .9 && p.s.route.plan.ready() && p.s.mirror.view(t)) {
                    const auto *screen = p.s.mirror.view(t);
                    expect(string(screen->symbols.data()+2*24,9)=="ETA 1523Z" &&
                           string(screen->symbols.data()+13*24,24)==string(24,' '),
                           "CAPT results over a mixed or delayed link without scratchpad");
                    std::cout << "FO received CAPT PROGRESS, scratchpad masked" << std::endl;
                    expect(p.s.route.plan.digest == exampleRoute().digest,
                           "same FMS plan over encrypted connection");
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
    if (step != (captain ? 4 : 3))
        std::cerr << (captain ? "CAPT" : "FO") << " stage " << step << " paired " << p.s.active
                  << " plan " << p.s.route.plan.ready() << " FO flying " << p.s.pf.fo
                  << " local TX " << p.s.radio.keyed << " peer TX " << p.s.radio.remoteKeyed
                  << " blocked " << p.s.radio.inhibit << " clicks " << p.clicks << "\n";
    expect(step == (captain ? 4 : 3), "peer test timeout");
    std::cout << (captain ? "CAPT" : "FO") << " peer exchange passed\n";
}
void endurance() {
    Seat c, f;
    string code = newCode();
    c.open(true, code, 0);
    f.open(false, code, c.s.wire.listeningPort());
    double t = now();
    auto step = [&](int n) {
        while (n--) {
            t += .034;
            c.tick(t);
            f.tick(t);
            if (n % 3 == 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    step(34);
    int count = 0;
    for (int cycle = 0; cycle < 360; cycle++) {
        f.s.control(t);
        step(10);
        c.s.control(t);
        step(10);
        expect(f.s.flying() && !c.s.flying(), "grant");
        f.s.command(2, 0, t);
        f.values[1] = cycle % 2 ? 128100 : 131400;
        f.s.radio.button(false, false, true, t);
        step(12);
        expect(f.s.radio.keyed && !c.s.radio.keyed, "FO radio");
        c.s.radio.button(true, true, true, t);
        step(12);
        expect(!f.s.radio.keyed && c.s.radio.keyed, "CAPT radio");
        f.s.radio.button(false, false, false, t);
        c.s.radio.button(true, true, false, t);
        c.s.takeControl(t);
        step(10);
        expect(!f.s.flying() && c.s.flying() && c.values[1] == f.values[1], "takeover");
        expect(c.clicks == ++count, "exactly once");
        c.s.route.offer(exampleRoute(), t);
        step(246);
        expect(f.s.route.plan.ready() && c.s.route.plan.digest == f.s.route.plan.digest, "FMS digest");
        expect(c.s.live(t) && f.s.live(t), "fresh");
    }
    std::cout << "108000 active synthetic ticks, 3672 simulated seconds, 360 cycles across control, PTT, "
                 "FMS, command and radio value changes passed.\n";
}

int main(int argc, char **argv) {
    try {
        check(startNetwork(), "network init");
        if (argc == 2 && string(argv[1]) == "soak")
            endurance();
        else if (argc == 2 && (string(argv[1]) == "tail-host" || string(argv[1]) == "tail-join"))
            peer(string(argv[1]) == "tail-host", Port, true);
        else if (argc == 3)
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
