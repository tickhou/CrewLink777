#include "../src/bug_log.hpp"
#include <cassert>
#include <iostream>
using namespace crew;
namespace fs = std::filesystem;
struct Adapter {
    struct Button {
        unsigned unconfirmed;
    };
    struct Control {
        unsigned missing;
    };
    std::vector<Button> hooks{{2}};
    std::vector<Control> switchMotion{{3}};
    int missed = 4;
    ModeMonitor monitor;
    SystemReadingMonitor readingMonitor;
    string loadProblem, mcpAlert, systemDifference;
};
static string read(const fs::path &path) {
    std::ifstream f(path, std::ios::binary);
    check(f.good(), "Log not found");
    return string(std::istreambuf_iterator<char>(f), {});
}
int main(int argc, char **argv) {
    check(startNetwork());
    fs::path output = fs::temp_directory_path() / fs::u8path("crew-測試 " + newCode());
    fs::create_directory(output);
    auto folder = output / "CrewLink777";
    try {
        Session seat;
        Adapter mock;
        BugLog log;
        check(!log.active() && !log.update(seat, mock, 1, true) && !fs::exists(folder));
        seat.me = seat.peer = {"B77W", "020618", 12};
        seat.pilot.call = "SECRET123";
        seat.otherPilot.call = "SECRET456";
        seat.motion.lat = 35.14723;
        seat.note("SECRET_CALL 192.168.1.125 CDU L KSEA", 1);
        seat.route.notice = "SECRET_ROUTE";
        mock.mcpAlert = "SECRET_ALERT";
        mock.monitor.candidate = "SECRET_MODE";
        mock.monitor.warning = "SECRET_ALERT";
        seat.active = seat.host = true;
        seat.clock.last = 1;
        seat.clock.rtt = .089;
        seat.motion.extra.bridge.stage = BridgeState::Docked;
        seat.motion.extra.bp.flags = TugState::Present;
        seat.motion.extra.positions.set(22, .79);
        seat.clock.jitter = .012;
        seat.motion.systems.cdu[1] = {1, 41, 21, 0, CduCheck::perfData | 34};
        seat.other = seat.motion;
        seat.other.extra.positions.set(22, .2);
        seat.motion.extra.readings.observe(10, 115);
        seat.other.extra.readings.observe(10, 90);
        seat.motion.extra.xpDoors.mark(0, false);
        seat.other.extra.xpDoors.mark(0, true);
        for (int k = 0; k < 12; ++k)
            mock.readingMonitor.update(seat.motion.extra.readings, seat.other.extra.readings, k * .2, true);
        log.start(seat, output, 12040, 1);
        check(log.active() && seat.diagnostics.enabled && log.update(seat, mock, 1));
        auto first = folder / log.filename;
        check(!log.update(seat, mock, 1.01));
        double t = 1;
        for (int i = 1; i <= 1200; ++i) {
            t = 1 + i / 30.;
            seat.clock.last = t;
            if (i == 600) {
                seat.other.systems.cdu[1].fields++;
                seat.diagnostics.skipped = BugCounts::group("CDU R exec");
                seat.diagnostics.blocked[1]++;
                seat.diagnostics.rejected++;
            }
            if (i == 610) {
                check(log.update(seat, mock, t, true));
                check(!log.update(seat, mock, t, true));
            }
            if (i == 710)
                seat.other = seat.motion;
            if (i == 770)
                seat.pf.fo = true;
            if (i == 810)
                seat.radio.owner = Radio::Officer;
            if (i == 940)
                seat.radio.owner = Radio::Free;
            if (i == 970)
                seat.motion.paused = true;
            if (i == 999)
                seat.motion.paused = false;
            if (i == 1100)
                seat.clock.rtt = .7;
            log.update(seat, mock, t);
        }
        check(log.marks == 1 && seat.active && seat.pf.fo);
        log.issue(BugLog::Issue::Situation, t);
        seat.stop();
        string reason = "Link timeout. SECRET_MESSAGE";
        log.stop(seat, mock, t + .3, &reason);
        log.wait();
        check(!log.active() && !log.failed() && log.lost() == 0 && !seat.diagnostics.enabled);
        auto data = read(first);
        for (auto token : {"event=START", "event=MARK marker=1", "event=STATE_ERROR", "END reason=timeout",
                           "rtt_ms=89", "cdu_r=perf_init", "exec_r=1", "last_skip=R_EXEC", "no_motion=3",
                           "xp_seen=1", "xp_diff=1", "xp_first=11", "door_diff=1",
                           "bp=1", "jw=6", "anim_diff=1", "no_press=2", "readback=4", "pf=FO", "ptt=FO", "link=paused_local", "link=stale",
                           "peak_rtt_ms=700", "ff=020618", "model=B77W", "xp_build=12040"})
            check(data.find(token) != string::npos, token);
        for (auto secret : {"SECRET", "192.168", "KSEA", "35.147", "crew-測試", "CL777-16 ", "DAL456"})
            check(data.find(secret) == string::npos, "Unexpected private data");
        check(BugCounts::group("CDU L A") == string("CDU_L"));
        check(BugCounts::group("CDU B 9") == string("CDU_C"));
        check(BugCounts::group("CDU L exec") == string("L_EXEC"));
        check(BugCounts::group("CDU B exec") == string("C_EXEC"));
        if (argc == 2)
            fs::copy_file(first, fs::u8path(argv[1]));
        log.start(seat, output, 11050, 60, 1024);
        for (int i = 0; i < 50; ++i)
            log.update(seat, mock, 60 + i * 2);
        log.stop(seat, mock, 200);
        log.wait();
        auto second = folder / log.filename;
        check(first != second && read(first) == data);
        check(log.full() && fs::file_size(second) <= 1024);
        check(read(second).find("reason=size_limit") != string::npos);
        for (int n = 0; n < 12; ++n) {
            log.start(seat, output, 12040, 1, 1024);
            log.update(seat, mock, 1);
            log.update(seat, mock, 4);
            if (n % 2)
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            log.stop(seat, mock, 6);
            log.wait();
            check(log.full() && !log.saving() && log.lost() > 0, "concurrent size limit and stop");
        }
        BugLog closed;
        auto invalid = output / "no-such-directory";
        try {
            closed.start(seat, invalid, 12040, 0);
            check(false, "Accepted missing output");
        } catch (const std::exception &) {
            check(!closed.active() && !fs::exists(invalid));
        }
#ifndef _WIN32
        auto other = output / "other";
        fs::create_directory(other);
        fs::create_directory_symlink(folder, other / "CrewLink777");
        bool rejected = false;
        try {
            closed.start(seat, other, 12040, 0);
        } catch (const std::exception &) {
            rejected = true;
        }
        check(rejected && !closed.active());
#endif
        string last;
        {
            BugLog unload;
            unload.start(seat, output, 12040, 1);
            last = unload.filename;
            unload.update(seat, mock, 1);
        }
        check(read(folder / last).find("END reason=shutdown") != string::npos);
        std::cout
            << "Bug log: marker, private data exclusion, timeline, timeout, size cap and shutdown passed\n";
    } catch (const std::exception &e) {
        std::cerr << "Bug log test: " << e.what() << std::endl;
        fs::remove_all(output);
        return 1;
    }
    fs::remove_all(output);
    stopNetwork();
}
