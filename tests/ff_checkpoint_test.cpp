// Synthetic FF situation fixtures. The optional native folders are read only.
// All flight state, session and disk tests operate in a temporary directory.
#include "../src/ff_checkpoint_job.hpp"
#include <iostream>
#include <thread>

using namespace crew;
namespace fs = std::filesystem;
using State = FFCheckpoint;
using Files = State::Files;

template <class Fn> void rejects(Fn fn) {
    try {
        fn();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Expected a rejected FF checkpoint");
}
struct Fixture {
    fs::path folder = fs::temp_directory_path() / ("crewlink-checkpoint-" + newCode());
    Fixture() { check(fs::create_directory(folder)); }
    ~Fixture() {
        std::error_code ignored;
        fs::remove_all(folder, ignored);
    }
};
static void write(const fs::path &path, const Bytes &data) {
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), std::streamsize(data.size()));
    out.close();
    check(out.good(), "write test file");
}
static fs::path make(const fs::path &root, const Identity &id, const Files &files) {
    auto dir = root / "data" / "states" / ("xp" + std::to_string(id.xp)) /
               (id.model == "B77W" ? "777-300ER" : "777-200ER") / "CLCHECK";
    fs::create_directories(dir);
    for (auto &f : files)
        write(dir / f.first, f.second);
    return dir;
}
static Files sample(bool captain) {
    Files files;
    for (const auto &key : FFStateFields::names())
        files[key] = "; preserve local\n";
    files["!engine_type.txt"] = "ENGINE";
    files["!aux_tank.txt"] = "0";
    files["options.state.ini"] = captain ? "LOCAL_CAPTAIN_OPTIONS" : "LOCAL_FO_OPTIONS";
    files["navigraph.state.ini"] = "LOCAL_NAV_DATA";
    files["BoeingFmc.state.ini"] = string(captain ? "; LOCAL_HEADER\n" : "; FO_HEADER\n") +
                                   "version=0\n[0]\n[15_Fmc_Left]\n[16_Fmc_Right]\n";
    files["afds.state.ini"] = "; local\nversion=0\n[0]\n[1]\n[1/0]\n";
    auto &archive = files["BoeingFmc_cpp.txt"];
    archive = "22 serialization::archive 19 0 1 stsff::navigation::cdu::RtePage ";
    for (int i = 0; i < 2200; i++)
        archive += captain ? "42 " : "19 ";
    archive += "\n0 1 0\n1 2 0\n";
    files["afds_cpp.txt"] = "22 serialization::archive 19 0 0 " + string(60, '0') + " ";
    for (int i = 0; i < 100; i++)
        files["afds_cpp.txt"] += captain ? "21 " : "12 ";
    files["afds_cpp.txt"] += "\n";
    files["failures.state.ini"] =
        string("[failList]\n[failList/1]\ninfo>str=Sample failure\nclass>num=1.000000\n") +
        (captain ? "state>num=1.000000\ntime>num=95.000000\n" : "state>num=0.000000\ntime>num=900.000000\n");
    files["mcp.state.ini"] = captain ? "[mcp]\nalt>num=14000.000000\n" : "[mcp]\nalt>num=25000.000000\n";
    if (!captain)
        for (auto &entry : files)
            entry.second = State::localLines(entry.second, "\r\n");
    return files;
}
// Deliberately unrelated cockpit, equipment, load and AFDS values should
// remain local even when a breaker, MCP and hydraulic fault share changes.
static Files faultSample(bool captain) {
    Files f = sample(captain);
    auto row = [](const string &name, unsigned state, const string &time) {
        return "class>num=1.000000\ninfo>str=" + name + "\nstate>num=" + std::to_string(state) +
               ".000000\ntime>num=" + time + "\n";
    };
    auto cb = row("CB short circuit Example", captain ? 1 : 0, captain ? "-0.000002" : "965.123456");
    auto hyd = row("Hydraulic pump", captain ? 0 : 1, captain ? "591.123456" : "0.000000");
    auto mcp = row("MCP", captain ? 6 : 0, captain ? "0.000000" : "670.765432");
    auto engine = row("Left engine", captain ? 1 : 0, captain ? "-0.000001" : "560.765432");
    f["failures.state.ini"] = "[failList]\n[failList/1]\n" + (captain ? cb : mcp) +
                               "[failList/2]\n" + (captain ? mcp : cb) + "[failList/3]\n" + hyd +
                               "[failList/4]\ncb>str=KnownCB\n" + engine +
                               "[failList/4/group]\n1>str=engines\n[failList/4/status]\n"
                               "text>str=TEST-ALARM\ntype>num=5.000000\n";
    f["mcp.state.ini"] = string("[mcp]\nalt>num=") + (captain ? "5000" : "9000") + ".000000\n[mcp/fail]\n" + mcp;
    f["electrical.state.ini"] = string("[cb/Example]\nstate>num=") + (captain ? "1" : "0") +
                                ".000000\n[cb/Example/fault]\n" + cb;
    f["hydraulics.state.ini"] = "[dem/2/primHeatExch]\n" + hyd + "[prim/2/primHeatExch]\n" + hyd;
    f["gedw.state.ini"] = captain ? "CAPT weight" : "FO weight";
    if (!captain)
        for (auto &name : FFStateFields::names(FFStateFields::Mode::Faults))
            f.at(name) = State::localLines(f.at(name), "\r\n");
    return f;
}

static void faultsOnly() {
    const Identity id{"B77W", "020618", 12};
    const auto source = faultSample(true), local = faultSample(false);
    auto bytes = State::encode(source, id, State::Faults);
    check(bytes.size() < 128 && bytes.find("TEST-ALARM") == string::npos && bytes.find("CAPT") == string::npos);
    auto copy = local;
    auto result = State::applyToCopy(copy, id, bytes);
    check(result.scope == State::Faults && result.faults == 4 && result.aliases == 4 && result.active == 3 &&
          result.changes == 4 && result.cleared == 1 && result.changedTimers == 4 &&
          !result.changedValues && !result.fmcDiffers && !result.afdsDiffers);
    check(result.label().find("1 cleared") != string::npos);
    for (const auto &item : local)
        if (!State::selection(State::Faults).count(item.first))
            check(copy.at(item.first) == item.second, "Fault-only altered an unrelated module");
    check(copy.at("mcp.state.ini").find("alt>num=9000.000000\r\n") != string::npos);
    check(copy.at("mcp.state.ini").find("state>num=6.000000\r\n") != string::npos);
    check(copy.at("electrical.state.ini").find("[cb/Example]\r\nstate>num=0.000000\r\n") != string::npos);
    check(copy.at("electrical.state.ini").find("state>num=1.000000\r\ntime>num=-0.000002") != string::npos);
    check(State::canonical(copy.at("hydraulics.state.ini")) == source.at("hydraulics.state.ini"));
    check(!State::applyToCopy(copy, id, bytes).differs());
    check(State::applyToCopy(copy, id, State::encode(local, id, State::Faults)).cleared == 3 && copy == local);
    auto reject = [&](Files changed, const Bytes &wire) {
        auto prior = changed;
        rejects([&] { State::applyToCopy(changed, id, wire); });
        check(changed == prior);
    };
    for (auto entry : {std::pair{"failures.state.ini", "KnownCB"}, {"failures.state.ini", "TEST-ALARM"},
                       {"failures.state.ini", "engines"}, {"hydraulics.state.ini", "0.000000"},
                       {"mcp.state.ini", "670.765432"}, {"electrical.state.ini", "Example/fault"}}) {
        auto modified = local;
        auto &text = modified.at(entry.first);
        text.at(text.find(entry.second)) = '9';
        reject(modified, bytes);
    }
    auto edited = local;
    edited.at("hydraulics.state.ini") = "; no native mirrors\n";
    rejects([&] { State::encode(edited, id, State::Faults); });
    edited.erase("hydraulics.state.ini");
    reject(edited, bytes);
    auto disabled = source;
    auto &raw = disabled.at("failures.state.ini");
    raw.insert(raw.find("cb>str="), "disabled>bool=1\n");
    rejects([&] { State::encode(disabled, id, State::Faults); });
    reject(local, bytes + "!");
    reject(local, bytes.substr(0, bytes.size() - 1));
    rejects([&] { State::encode(source, {"B772", "020618", 11}, State::Faults); });
    rejects([&] { State::encode(source, id, State::Faults | State::Fmc); });
    std::cout << "FF faults only: restored, cleared, isolated, mirror and option checks passed\n";
}
// Only the four fault-bearing INIs and equipment tags are read. Exercise
// every enabled row and mirror in RAM without writing the native samples.
static void nativeFaults(const fs::path &folder) {
    const Identity id{"B77W", "020618", 12};
    Files local;
    for (const auto &name : State::selection(State::Faults))
        local.emplace(name, FFCheck::readSaved(folder / name));
    auto checkOnly = State::encode(local, id, State::Faults);
    auto synthetic = local;
    size_t rows = 0, aliases = 0;
    for (const auto &name : FFStateFields::names(FFStateFields::Mode::Faults)) {
        auto &dest = synthetic.at(name);
        FFTimers::scan(local.at(name), [&](const string &, const string &entry, size_t base) {
            if (entry.find("\ninfo>str=") == string::npos || FFTimers::field(entry, "disabled>bool=", true) == "1")
                return;
            auto state = FFTimers::field(entry, "state>num=");
            check(state == "0.000000", "Pass a clean, inactive FF sample");
            auto position = base + entry.find("\nstate>num=") + string("\nstate>num=").size();
            dest.at(position) = '1';
            if (name == "failures.state.ini")
                ++rows;
            else
                ++aliases;
        });
    }
    auto modified = State::encode(synthetic, id, State::Faults);
    auto copy = local;
    auto info = State::applyToCopy(copy, id, modified);
    check(rows && aliases && info.active == rows && info.changes == rows && !info.changedTimers &&
              info.aliases >= aliases && copy == synthetic, "Native fault copies differ");
    auto clear = State::applyToCopy(copy, id, checkOnly);
    check(clear.cleared == rows && copy == local, "Failed to restore native fixture");
    std::cout << "FF XP12 read-only fixture, simulated set/clear in RAM passed for " << rows
              << " rows and " << aliases << " mirrors, " << modified.size() << " bytes\n";
}
static void validate() {
    auto record = [](int n, string name, int code) {
        return "[failList/" + std::to_string(n) + "]\ninfo>str=" + name +
               "\nstate>num=" + std::to_string(code) + "\n";
    };
    auto a = FFCheck::comparable(record(1, "B", 1) + record(2, "A", 0));
    auto b = FFCheck::comparable(record(1, "A", 0) + record(2, "B", 1));
    check(a.id == b.id && a.states == b.states && a.names == b.names, "name order");
    auto c = FFCheck::comparable(record(1, "B", 1) + record(2, "A", 0) + record(3, "A", 0));
    auto d = FFCheck::comparable(record(1, "A", 0) + record(2, "B", 1) + record(3, "A", 0));
    check(c.id != d.id, "Ambiguous duplicate names must stay in their slots");
    auto source = sample(true), local = sample(false);
    const Identity plane{"B77W", "020618", 12};
    for (unsigned scope : {State::Fmc, State::Systems, State::Both}) {
        auto bytes = State::encode(source, plane, scope);
        check(bytes.find("LOCAL_") == string::npos && bytes.find("options.state.ini") == string::npos);
        auto copy = local;
        auto info = State::applyToCopy(copy, plane, bytes);
        check(info.scope == scope && info.active == !!(scope & State::Systems));
        check(info.differs() && info.fmcDiffers == bool(scope & State::Fmc) &&
              info.afdsDiffers == bool(scope & State::Systems));
        check(info.changes == info.active && info.changedValues == info.active &&
              info.changedTimers == info.active);
        check((info.label().find("FMC differs") != string::npos) == info.fmcDiffers);
        check((info.label().find("AFDS differs") != string::npos) == info.afdsDiffers);
        auto verified = State::applyToCopy(copy, plane, bytes);
        check(!verified.differs() && verified.active == info.active, "local comments and CRLF are ignored");
        check(copy.at("options.state.ini") == local.at("options.state.ini"));
        check(copy.at("BoeingFmc.state.ini").rfind("; FO_HEADER", 0) == 0);
        for (auto key : {"BoeingFmc_cpp.txt", "afds_cpp.txt", "mcp.state.ini", "failures.state.ini"}) {
            bool fmc = string(key) == "BoeingFmc_cpp.txt";
            bool changes = scope & (fmc ? State::Fmc : State::Systems);
            check(State::canonical(copy.at(key)) == State::canonical((changes ? source : local).at(key)));
            check(copy.at(key).find("\r\n") != string::npos);
        }
        check(State::encode(copy, plane, scope) == bytes);
        rejects([&] {
            auto other = local;
            State::applyToCopy(other, {"B772", "020618", 12}, bytes);
        });
        rejects([&] {
            auto other = local;
            other["!engine_type.txt"] = "OTHER";
            State::applyToCopy(other, plane, bytes);
        });
        rejects([&] {
            auto other = local;
            State::applyToCopy(other, plane, bytes.substr(0, bytes.size() - 1));
        });
        rejects([&] {
            auto other = local;
            State::applyToCopy(other, plane, bytes + "!");
        });
    }
    for (auto target : {"BoeingFmc_cpp.txt", "afds_cpp.txt", "BoeingFmc.state.ini", "afds.state.ini"}) {
        auto edited = source;
        edited[target] += "../other/file\n";
        rejects([&] { State::encode(edited, plane, State::Both); });
    }
    auto wrong = State::encode(source, plane, State::Both);
    wrong[wrong.find("RtePage")] = 'Z';
    rejects([&] {
        auto copy = local;
        State::applyToCopy(copy, plane, wrong);
    });
    auto order = source;
    order["BoeingFmc_cpp.txt"] += "3 4 0\n";
    rejects([&] { State::encode(order, plane, State::Both); });
    std::cout
        << "FF checkpoint scopes, CRLF, settings isolation, aircraft mismatch and archive bounds passed\n";
}
static void disk() {
    {
        Identity plane{"B77W", "020618", 12};
        auto files = sample(true);
        FFReview review;
        review.local.id = review.peer.id = fingerprint(State::encode(files, plane, State::Fmc));
        review.sent = 1;
        review.received = 31;
        check(review.result(FFCheck::SavedFmc, 32) == "Saved FMC and equipment agree");
        files["!aux_tank.txt"] = "1";
        review.peer.id = fingerprint(State::encode(files, plane, State::Fmc));
        check(review.result(FFCheck::SavedFmc, 32) == "Check saved FMC or equipment");
        review.received = 31.1;
        check(review.result(FFCheck::SavedFmc, 32) == "Both check fresh FMC saves within 30 s");
    }
    Fixture tmp;
    const Identity id{"B77W", "020618", 12};
    auto fresh = make(tmp.folder, id, sample(false));
    auto dest = fresh.parent_path() / State::target;
    auto wire = State::encode(sample(true), id, State::Both);
    auto preview = State::review(tmp.folder, id, wire);
    check(preview.faults == 1 && preview.active == 1 && preview.changes == 1);
    auto prior = preview.reviewedSource;
    rejects([&] { State::stage(tmp.folder, id, wire, "stale"); });
    {
        auto copy = State::stage(tmp.folder, id, wire, prior);
        check(!fs::exists(dest));
        fs::create_directory(dest);
        write(dest / "protected.txt", "keep me");
        rejects([&] { copy->publish(); });
        check(FFCheck::readSaved(dest / "protected.txt") == "keep me");
    }
    rejects([&] { State::stage(tmp.folder, id, wire, prior); });
    check(std::distance(fs::directory_iterator(fresh.parent_path().parent_path()),
                        fs::directory_iterator{}) == 1);
    auto input = State::read(tmp.folder, id, State::Both, true);
    write(fresh / "mcp.state.ini", "; new\n");
    rejects([&] { input.verify(); });
    auto path = fresh / "BoeingFmc_cpp.txt";
    fs::last_write_time(path, fs::file_time_type::clock::now() - std::chrono::minutes(7));
    rejects([&] { State::capture(tmp.folder, id, State::Both); });
#ifndef _WIN32
    fs::remove(path);
    fs::create_symlink(fresh / "mcp.state.ini", path);
    rejects([&] { State::capture(tmp.folder, id, State::Fmc); });
#endif
    std::cout
        << "FF checkpoint refusal on collision, cancelled staging, concurrent edit and stale source passed\n";
}
static void transfer(Files host, Files other, const Identity &id, bool cancelFirst,
                     unsigned scope = State::Both) {
    Fixture temp;
    auto left = temp.folder / "CAPT", right = temp.folder / "FO";
    auto first = make(left, id, host), second = make(right, id, other);
    auto saved = second.parent_path() / State::target;
    auto payload = State::capture(left, id, scope);
    check(!fs::exists(saved));
    Session c, f;
    auto pin = newCode();
    double t = now();
    for (auto p : {&c, &f}) {
        p->selectProfile(id);
        p->motion.extra.parked = p->motion.ground = true;
        p->start(p == &c, "127.0.0.1", pin, id, Bytes(p->specs.size() + p->buttons.size(), 1), t,
                 p == &c ? 0 : c.wire.listeningPort());
        p->nav = { "2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp") };
    }
    FFCheckpointJob cap, fo;
    cap.scope = scope;
    auto tick = [&](int count) {
        for (int i = 0; i < count; i++) {
            t += .034;
            c.tick(t, [] {});
            f.tick(t, [] {});
            cap.guard(c, t);
            fo.guard(f, t);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    auto wait = [&](FFCheckpointJob &job, Session &seat, const fs::path &root) {
        for (int i = 0; i < 1500 && !job.complete(); i++)
            tick(1);
        check(job.complete(), "FF checkpoint worker timeout");
        job.finish(seat, root, t);
    };
    tick(20);
    check(c.exchangeWindow(t) && f.exchangeWindow(t));
    if (scope & State::Fmc) {
        // This action shares a fixed-size digest of the validated FMC-only
        // capture. It must not start a transfer or create a situation.
        cap.compareFmc(c, left, t);
        fo.compareFmc(f, right, t);
        wait(cap, c, left);
        wait(fo, f, right);
        tick(8);
        const bool same = State::capture(left, id, State::Fmc) == State::capture(right, id, State::Fmc);
        for (auto seat : {&c, &f}) {
            auto &v = seat->savedFmc;
            check(v.fresh(t) && v.local.id == fingerprint(State::capture(seat == &c ? left : right, id, State::Fmc)));
            check(v.local.encode(FFCheck::SavedFmc).size() == 35);
            check(v.result(FFCheck::SavedFmc, t) == (same ? "Saved FMC and equipment agree" : "Check saved FMC or equipment"));
            check(seat->exchange.stage == FFExchange::Idle && !fs::exists(saved));
        }
        f.motion.extra.parked = false;
        tick(5);
        check(!c.savedFmc.local.ready() && !f.savedFmc.peer.ready());
        f.motion.extra.parked = true;
        tick(5);
        std::cout << "FMC-only saved digest, expiry and transfer isolation passed\n";
    }
    auto offer = [&] {
        cap.begin(c, left, t);
        wait(cap, c, left);
        tick(8);
        check(f.exchange.stage == FFExchange::Offered && f.exchange.progress == 0 && !fs::exists(saved));
        fo.begin(f, right, t);
        for (int i = 0; i < 1200 && f.exchange.stage != FFExchange::Ready; i++)
            tick(1);
        check(f.receivedState(t) == payload && !fs::exists(saved));
        fo.begin(f, right, t);
        wait(fo, f, right);
        check(fo.reviewed(f) && fo.summary.faults && !fs::exists(saved));
        tick(5);
    };
    if (cancelFirst) {
        offer();
        fo.begin(f, right, t);
        f.motion.extra.parked = false;
        tick(4);
        wait(fo, f, right);
        check(!fs::exists(saved) && !fo.reviewed(f), "late worker saved after brake release");
        f.motion.extra.parked = true;
        tick(6);
    }
    offer();
    auto summary = fo.summary;
    fo.begin(f, right, t);
    wait(fo, f, right);
    tick(6);
    check(c.exchange.stage == FFExchange::Saved && f.exchange.stage == FFExchange::Saved);
    Files output;
    for (auto &item : other) {
        auto &name = item.first;
        check(FFCheck::readSaved(second / name) == item.second, "original FO changed");
        check(FFCheck::readSaved(first / name) == host.at(name), "original CAPT changed");
        output.emplace(name, FFCheck::readSaved(saved / name));
    }
    check(State::encode(output, id, scope) == payload);
    if (scope == State::Faults)
        for (const auto &it : other)
            if (!State::selection(scope).count(it.first))
                check(output.at(it.first) == it.second, "Fault-only altered a local file");
    check(!State::applyToCopy(output, id, payload).differs(), "re-read changed a shared value");
    check(output.at("options.state.ini") == other.at("options.state.ini"));
    check(!fs::exists(first.parent_path() / State::target));
    std::cout << id.model << " " << id.version << " FF checkpoint via TCP and disk passed, " << payload.size()
              << " bytes, " << summary.values << " values / " << summary.faults << " rows / "
              << summary.active << " nonzero, differences " << summary.changedValues << " values, "
              << summary.changedTimers << " timers, " << summary.changes << " faults\n";
    f.stop();
    c.stop();
}
// Exercise the full offer, consent, review, save and receipt path across
// native and Wine processes. Only synthetic files under temporary roots.
static void mixedSeat(bool captain, int port) {
    check(port > 0 && port <= 65535);
    Fixture tmp;
    const Identity id{"B77W", "020618", 12};
    auto root = tmp.folder / (captain ? "CAPT" : "FO");
    auto left = sample(true), right = sample(false);
    for (int i = 2; i < 14000; ++i) {
        left["BoeingFmc_cpp.txt"] += std::to_string(i) + " 1 0 22\n";
        right["BoeingFmc_cpp.txt"] += std::to_string(i) + " 1 0 11\r\n";
    }
    auto source = make(root, id, captain ? left : right);
    auto target = source.parent_path() / State::target;
    auto expected = State::encode(left, id, State::Both);
    Session seat;
    FFCheckpointJob job;
    seat.selectProfile(id);
    seat.motion.extra.parked = seat.motion.ground = true;
    auto start = now();
    seat.start(captain, "127.0.0.1", "1234567890123456ABCDEF0123456789", id,
               Bytes(seat.specs.size() + seat.buttons.size(), 1), start, port);
    seat.nav = { "2501", "1", "2501", fingerprint("ff"), fingerprint("xp"), fingerprint("cifp") };
    if (captain)
        std::cout << "Host listening" << std::endl;
    bool offered = false, consent = false, save = false;
    int saved = 0;
    for (auto t = start; t - start < 20; t = now()) {
        seat.tick(t, [] {});
        job.guard(seat, t);
        job.discardFinished();
        if (job.complete())
            job.finish(seat, root, t);
        if (captain && seat.exchangeWindow(t) && !offered) {
            offered = true;
            job.begin(seat, root, t);
        }
        if (!captain && !job.busy()) {
            if (seat.exchange.stage == FFExchange::Offered && !consent) {
                check(!fs::exists(target));
                job.begin(seat, root, t);
                consent = true;
            } else if (seat.exchange.stage == FFExchange::Ready && !save) {
                check(consent && !fs::exists(target));
                if (job.reviewed(seat)) {
                    const auto &a = job.summary;
                    check(a.fmcDiffers && a.afdsDiffers && a.changes == 1 && a.changedTimers == 1 &&
                          a.changedValues == 1 && a.active == 1);
                    save = true;
                }
                job.begin(seat, root, t);
            }
        }
        // Keep pumping the FO long enough to flush the save acknowledgement.
        if (seat.exchange.stage == FFExchange::Saved && (captain || ++saved >= 5))
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (captain) {
        check(seat.exchange.stage == FFExchange::Saved && !fs::exists(target));
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    } else {
        check(save && fs::is_directory(target));
        Files output;
        for (auto &[filename, contents] : right) {
            check(FFCheck::readSaved(source / filename) == contents);
            output.emplace(filename, FFCheck::readSaved(target / filename));
        }
        check(output.at("options.state.ini") == right.at("options.state.ini"));
        check(State::encode(output, id, State::Both) == expected);
        check(!State::applyToCopy(output, id, expected).differs());
    }
    std::cout << (captain ? "CAPT receipt" : "FO save and readback") << " passed, " << expected.size()
              << " bytes" << std::endl;
    seat.stop();
}
int main(int argc, char **argv) {
    try {
        check(startNetwork(), "network initialization");
        if (argc == 3 && (string(argv[1]) == "host" || string(argv[1]) == "join")) {
            mixedSeat(string(argv[1]) == "host", std::stoi(argv[2]));
            stopNetwork();
            return 0;
        }
        validate();
        faultsOnly();
        transfer(faultSample(true), faultSample(false), {"B772", "020618", 12}, true, State::Faults);
        transfer(faultSample(false), faultSample(true), {"B77W", "020618", 12}, false, State::Faults);
        disk();
        transfer(sample(true), sample(false), {"B77W", "020618", 12}, true);
        if (argc == 3 && string(argv[1]) == "--xp12-77w") {
            auto base = fs::u8path(argv[2]);
            Files files;
            for (const auto &name : State::selection(State::Both))
                files.emplace(name, FFCheck::readSaved(base / name));
            files["options.state.ini"] = "LOCAL_TEST_ONLY";
            transfer(files, files, {"B77W", "020618", 12}, false);
            nativeFaults(base);
        } else if (argc == 3 && string(argv[1]) == "--faults-77w") {
            nativeFaults(fs::u8path(argv[2]));
        } else if (argc > 1) {
            check(argc == 3 || argc == 4, "pass a B772 XP11, a B77W XP12 and optionally a second B772 save");
            Files earlier;
            for (int n = 1; n < argc; n++) {
                Identity id = n != 2 ? Identity{"B772", "020607", 11} : Identity{"B77W", "020618", 12};
                auto base = fs::u8path(argv[n]);
                Files files;
                for (auto &name : FFStateFields::names())
                    files.emplace(name, FFCheck::readSaved(base / name));
                for (auto name : {"!engine_type.txt", "!aux_tank.txt", "BoeingFmc_cpp.txt",
                                  "BoeingFmc.state.ini", "afds_cpp.txt", "afds.state.ini"})
                    files.emplace(name, FFCheck::readSaved(base / name));
                files["options.state.ini"] = "CAPT_PRIVATE_TEST";
                if (n == 1)
                    earlier = files;
                if (n == 3) {
                    auto a = FFCheck::comparable(files.at("failures.state.ini"));
                    auto b = FFCheck::comparable(earlier.at("failures.state.ini"));
                    check(a.id == b.id && a.states == b.states, "equivalent saved fault order");
                    check(files.at("BoeingFmc_cpp.txt") != earlier.at("BoeingFmc_cpp.txt"));
                    transfer(files, earlier, id, false);
                    transfer(earlier, files, id, false);
                    std::cout << "Two distinct 772 saves both directions passed\n";
                    continue;
                }
                auto foil = files;
                foil["options.state.ini"] = "FO_PRIVATE_TEST";
                // All changes are confined to an isolated copy. Alter a
                // countdown and valid archive numeric tokens in the fixture.
                auto &fault = foil.at("failures.state.ini");
                auto at = fault.find("time>num=");
                check(at != string::npos);
                fault[at + 9] = fault[at + 9] == '1' ? '2' : '1';
                auto &archive = foil.at("BoeingFmc_cpp.txt");
                archive[archive.size() - 2] = '2';
                transfer(files, foil, id, false);
            }
        }
        stopNetwork();
    } catch (const std::exception &e) {
        std::cerr << "Checkpoint test failed: " << e.what() << "\n";
        return 1;
    }
}
