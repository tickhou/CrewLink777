#pragma once
#include "session.hpp"
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <sstream>
#include <thread>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#endif

namespace crew {
// This local-only diagnostic format deliberately has no string/message field.
// Each source of variable text must map to a known value before it can be queued.
struct BugSample {
    BugCounts input;
    unsigned ms = 0, rtt = 0, jitter = 0, age = 0, lag = 0, gap = 0;
    int xp = 0, peerXP = 0, ff = 0;
    unsigned shared = 0, missed = 0, noMotion = 0, noPress = 0, marker = 0;
    unsigned rampDiff = 0, meshDiff = 0, overheadDiff = 0, damageDiff = 0, pullDiff = 0;
    unsigned bp = 0, bpPeer = 0, jw = BridgeState::Missing, jwPeer = BridgeState::Missing;
    unsigned xpCommon = 0, xpDiff = 0, xpFirst = 0, doorDiff = 0;
    bool alert = false, loadWarning = false, systemWarning = false;
    unsigned indications = 0, fdDiff = 0, touchSent = 0, touchDone = 0;
    unsigned engineArmed = 0, enginePeer = 0, engineApplied = 0;
    bool voiceMismatch = false, savedDiff = false, routeDiff = false;
    const char *type = "SAMPLE", *role = "-", *model = "-", *link = "offline";
    const char *pf = "-", *ptt = "-", *mcp = "-", *transfer = "-", *plan = "-";
    std::array<const char *, 3> cdu{{"-", "-", "-"}};

    static unsigned millis(double sec) {
        return std::isfinite(sec) ? unsigned(std::clamp(sec * 1000., 0., 4294967294.) + .5) : 0;
    }
    static const char *display(const CduCheck &a, const CduCheck &b) {
        if (a.power == unknown || b.power == unknown)
            return "unavailable";
        if (a.power != b.power)
            return "power";
        if (!a.power)
            return "off";
        if (!a.title || !b.title || !a.scratch || !b.scratch)
            return "unreadable";
        auto difference = a.compare(b);
        if (difference == "PAGE")
            return "page";
        if (difference == "LEGS FIXES")
            return "legs";
        if (difference == "LEGS LIMITS")
            return "limits";
        if (difference == "PERF INIT")
            return "perf_init";
        if (difference == "ROUTE")
            return "route";
        if (difference == "IDENT") return "ident";
        if (difference == "DEP ARR") return "dep_arr";
        if (difference == "VNAV") return "vnav";
        if (difference == "TAKEOFF") return "takeoff";
        if (difference == "FIX INFO") return "fix_info";
        if (difference == "HOLD") return "hold";
        if (difference == "THRUST LIM") return "thrust_lim";
        if (difference == "APPROACH REF") return "approach_ref";
        if (difference == "SCRATCHPAD")
            return "scratchpad";
        if (bool(a.fields) != bool(b.fields) || bool(a.fixes) != bool(b.fixes))
            return "partial";
        return difference.empty() ? "ok" : "different";
    }
    static const char *mode(const ModeMonitor &monitor) {
        if (monitor.warning.empty())
            return "-";
        for (auto name : knobNames)
            if (monitor.candidate == name)
                return name;
        for (auto name : lampNames)
            if (monitor.candidate == name)
                return name;
        for (auto name : modeNames)
            if (monitor.candidate == name)
                return name;
        for (auto name : afdsNames)
            if (monitor.candidate == name) return name;
        if (monitor.candidate == "FPA") return "FPA";
        return "window";
    }
    template <class Sim> void capture(const Session &s, const Sim &sim, double t) {
        input = s.diagnostics;
        const bool paired = s.active;
        if (!paired && !s.wire.open())
            return;
        role = s.host ? "CAPT" : "FO";
        xp = s.me.xp;
        for (auto name : {"B772", "B77W", "B738", "A333", "C172", "BE58", "A321", "RV10", "SR22"})
            if (s.me.model == name)
                model = name;
        if (s.me.generic()) {
            static constexpr const char *genericModels[] = {"-", "GEN1", "GEN2", "GEN3", "GEN4"};
            model = genericModels[s.me.engineCount()];
        }
        if (s.me.ff() && s.me.version.size() == 6 &&
            s.me.version.find_first_not_of("0123456789") == string::npos)
            for (char v : s.me.version)
                ff = ff * 10 + (v - '0');
        if (!paired) {
            link = s.wire.listening() ? "waiting" : "pairing";
            return;
        }
        peerXP = s.peer.xp;
        link = s.motion.paused     ? "paused_local"
               : s.other.paused    ? "paused_peer"
               : !s.clock.fresh(t) ? "stale"
                                   : "live";
        pf = s.handingOver() ? "handover" : s.pf.fo ? "FO" : "CAPT";
        ptt = s.radio.inhibit                   ? "inhibit"
              : s.radio.owner == Radio::Captain ? "CAPT"
              : s.radio.owner == Radio::Officer ? "FO"
              : s.radio.held                    ? "request"
                                                : "idle";
        rtt = millis(s.clock.rtt);
        jitter = millis(s.clock.jitter);
        age = s.clock.last < 0 ? 0 : millis(t - s.clock.last);
        lag = millis(s.clock.lag);
        shared = unsigned(std::count(s.common.begin(), s.common.end(), char(1)));
        missed = unsigned(std::max(0, sim.missed));
        for (const auto &h : sim.hooks)
            noPress += h.unconfirmed;
        for (const auto &f : sim.switchMotion)
            noMotion += f.missing;
        alert = !sim.mcpAlert.empty();
        loadWarning = !sim.loadProblem.empty();
        systemWarning = !sim.systemDifference.empty();
        const auto &a = s.motion.extra, &b = s.other.extra;
        rampDiff = a.ramp.compare(b.ramp).different;
        meshDiff = a.positions.different(b.positions);
        overheadDiff = a.overhead.compare(b.overhead).different;
        damageDiff = a.damage.compare(b.damage).different;
        pullDiff = a.breakers.compare(b.breakers).different;
        xpCommon = unsigned(sim.readingMonitor.common);
        xpDiff = unsigned(sim.readingMonitor.different);
        xpFirst = xpDiff ? unsigned(sim.readingMonitor.first) + 1 : 0;
        doorDiff = a.xpDoors.compare(b.xpDoors).different;
        bp = a.bp.flags;
        bpPeer = b.bp.flags;
        jw = a.bridge.stage;
        jwPeer = b.bridge.stage;
        mcp = mode(sim.monitor);
        engineArmed = a.engines.armed;
        enginePeer = b.engines.armed;
        for (unsigned i=0; i<engineSlots; ++i)
            engineApplied += !!((a.engines.applied | b.engines.applied) & EngineFrame::bit(i));
        indications = s.liveFaults.different;
        savedDiff = s.liveFaults.savedDifferent(t);
        routeDiff = !a.fmc.diff(b.fmc).empty();
        voiceMismatch = s.voice.mismatch;
        for (size_t k = 0; k < AFDS::count; ++k)
            fdDiff += s.motion.deck.afds.differs(k, s.other.deck.afds);
        for (const auto &panel : s.touch.side) {
            touchSent += panel.sent;
            touchDone += panel.ack;
        }
        if (s.me.ff())
            for (size_t i = 0; i < cdu.size(); ++i)
                cdu[i] = display(s.motion.systems.cdu[i], s.other.systems.cdu[i]);
        switch (s.exchange.stage) {
        case FFExchange::Offered:
            transfer = "offered";
            break;
        case FFExchange::Transferring:
            transfer = "transfer";
            break;
        case FFExchange::Ready:
            transfer = "review";
            break;
        case FFExchange::Saved:
            transfer = "saved";
            break;
        default:
            break;
        }
        plan = s.route.confirmed      ? "saved"
               : s.route.sending      ? "transfer"
               : s.route.plan.ready() ? "ready"
                                      : "-";
    }
    bool changed(const BugSample &p) const {
        auto different = [](const char *a, const char *b) { return std::strcmp(a, b) != 0; };
        for (size_t i = 0; i < cdu.size(); ++i)
            if (different(cdu[i], p.cdu[i]))
                return true;
        return different(link, p.link) || different(pf, p.pf) || different(ptt, p.ptt) ||
               different(mcp, p.mcp) || different(transfer, p.transfer) || different(plan, p.plan) ||
               loadWarning != p.loadWarning || systemWarning != p.systemWarning || alert != p.alert ||
               bp != p.bp || bpPeer != p.bpPeer || jw != p.jw || jwPeer != p.jwPeer ||
               damageDiff != p.damageDiff || pullDiff != p.pullDiff ||
               xpDiff != p.xpDiff || xpFirst != p.xpFirst || doorDiff != p.doorDiff ||
               missed != p.missed || noPress != p.noPress || noMotion != p.noMotion ||
               input.rejected != p.input.rejected || input.unavailable != p.input.unavailable;
    }
    string line() const {
        std::ostringstream out;
        string modeName = mcp;
        std::replace(modeName.begin(), modeName.end(), ' ', '_');
        out << "t_ms=" << ms << " event=" << type << " marker=" << marker << " seat=" << role
            << " model=" << model << " xp=" << xp << " peer_xp=" << peerXP
            << " ff=" << (ff ? "0" + std::to_string(ff) : "-") << " link=" << link << " rtt_ms=" << rtt
            << " jitter_ms=" << jitter << " age_ms=" << age << " lag_ms=" << lag << " frame_gap_ms=" << gap
            << " pf=" << pf << " ptt=" << ptt << " cdu_l=" << cdu[0] << " cdu_r=" << cdu[1]
            << " cdu_c=" << cdu[2] << " mcp=" << modeName << " alert=" << alert
            << " systems=" << systemWarning << " load=" << loadWarning << " ff_save=" << transfer
            << " plan=" << plan << " shared=" << shared << " tx=" << input.tx << " rx=" << input.rx
            << " last_tx=" << input.sent << " last_rx=" << input.received << " value_tx=" << input.changed
            << " value_rx=" << input.applied << " blocked=" << input.rejected
            << " exec_l=" << input.blocked[0] << " exec_r=" << input.blocked[1]
            << " exec_c=" << input.blocked[2] << " no_command=" << input.unavailable
            << " last_skip=" << input.skipped << " readback=" << missed << " no_press=" << noPress
            << " ramp_diff=" << rampDiff << " anim_diff=" << meshDiff << " panel_diff=" << overheadDiff
            << " damage_diff=" << damageDiff << " cb_diff=" << pullDiff << " bp=" << bp
            << " bp_peer=" << bpPeer << " jw=" << jw << " jw_peer=" << jwPeer
            << " xp_seen=" << xpCommon << " xp_diff=" << xpDiff << " xp_first=" << xpFirst
            << " door_diff=" << doorDiff << " ff_ind=" << indications << " saved_diff=" << savedDiff
            << " engine_link=" << engineArmed << " engine_peer=" << enginePeer << " engine_applied=" << engineApplied
            << " rte_diff=" << routeDiff << " afds_diff=" << fdDiff << " key_diff=" << voiceMismatch
            << " efb_tx=" << touchSent << " efb_rx_last=" << touchDone
            << " no_motion=" << noMotion << '\n';
        return out.str();
    }
};

class BugLog {
    using Path = std::filesystem::path;
    enum State { Off, Running, Draining, Saved, Full, Failed };
    std::atomic<State> state{Off};
    std::mutex lock;
    std::condition_variable wake;
    std::array<BugSample, 128> queue{};
    size_t front = 0, count = 0;
    std::thread worker;
    double began = 0, checked = 0, previous = 0, lastRow = 0, detailUntil = 0, lastMark = -10;
    unsigned gap = 0;
    BugSample last;
    const char *ending = "stop";
    unsigned ended = 0;
    size_t limit = 0;
    std::atomic<unsigned> dropped{0};

    static const char *reason(const string &message) {
        if (message.empty())
            return "shutdown";
        if (message == "Pairing cancelled")
            return "cancel";
        if (message == "Disconnected / local control")
            return "disconnect";
        if (message.find("Aircraft changed") == 0)
            return "aircraft_change";
        if (message.find("timeout") != string::npos)
            return "timeout";
        if (message.find("VPN delay") == 0 || message.find("Late input") == 0 ||
            message.find("Stale packets") == 0)
            return "delay";
        if (message.find("Peer disconnected") == 0)
            return "peer_closed";
        if (message.find("Port 49777") == 0)
            return "bind_failed";
        if (message.find("Cannot reach host") == 0 || message.find("Check IP") == 0)
            return "unreachable";
        if (message.find("invite") != string::npos || message.find("pairing code") != string::npos)
            return "pairing_input";
        if (message.find("Match ") == 0 || message.find("Different ") == 0)
            return "incompatible";
        if (message.find("xPilot") != string::npos)
            return "xpilot_guard";
        if (message.find("Code expired") == 0)
            return "expired";
        if (message.find("paused") != string::npos)
            return "pause";
        if (message.find("Input rate") == 0 || message.find("backlog") != string::npos)
            return "overload";
        return "other_error";
    }
    static FILE *create(const Path &path) {
#ifdef _WIN32
        int fd = _wopen(path.c_str(), _O_EXCL | _O_CREAT | _O_WRONLY | _O_BINARY | _O_NOINHERIT,
                        _S_IREAD | _S_IWRITE);
        if (fd < 0)
            return nullptr;
        FILE *file = _fdopen(fd, "wb");
        if (!file)
            _close(fd);
#else
        int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0)
            return nullptr;
        FILE *file = ::fdopen(fd, "wb");
        if (!file)
            ::close(fd);
#endif
        return file;
    }
    static bool write(FILE *file, const string &text) {
        return std::fwrite(text.data(), 1, text.size(), file) == text.size() && std::fflush(file) == 0;
    }
    // The writer never calls XPLM or accesses simulator or peer objects.
    void run(FILE *file) noexcept {
        size_t rows = 0;
        unsigned peakRtt = 0, peakJitter = 0, peakGap = 0;
        State result = Saved;
        try {
            for (;;) {
                BugSample next;
                {
                    std::unique_lock<std::mutex> hold(lock);
                    wake.wait(hold, [&] { return count || state != Running; });
                    if (!count)
                        break;
                    next = queue[front];
                    front = (front + 1) % queue.size();
                    --count;
                }
                string text = next.line();
                if (text.size() + 256 > limit) {
                    std::lock_guard<std::mutex> hold(lock);
                    state = Draining;
                    ended = next.ms;
                    dropped += unsigned(count + 1);
                    result = Full;
                    break;
                }
                if (!write(file, text)) {
                    result = Failed;
                    break;
                }
                limit -= text.size();
                peakRtt = std::max(peakRtt, next.rtt);
                peakJitter = std::max(peakJitter, next.jitter);
                peakGap = std::max(peakGap, next.gap);
                ++rows;
            }
            if (result != Failed) {
                std::ostringstream footer;
                footer << "END reason=" << (result == Full ? "size_limit" : ending)
                       << " t_ms=" << ended << " rows=" << rows
                       << " dropped=" << dropped.load() << " peak_rtt_ms=" << peakRtt
                       << " peak_jitter_ms=" << peakJitter << " peak_gap_ms=" << peakGap << '\n';
                if (!write(file, footer.str()))
                    result = Failed;
            }
        } catch (...) {
            result = Failed;
        }
        if (std::fclose(file))
            result = Failed;
        // A concurrent stop must not replace a terminal state with Draining.
        std::lock_guard<std::mutex> hold(lock);
        state = result;
    }
    bool push(const BugSample &row) {
        {
            std::lock_guard<std::mutex> hold(lock);
            if (state != Running)
                return false;
            if (count == queue.size()) {
                ++dropped;
                return false;
            }
            queue[(front + count) % queue.size()] = row;
            ++count;
        }
        wake.notify_one();
        return true;
    }
    void finish(const char *why, double t) {
        {
            std::lock_guard<std::mutex> hold(lock);
            if (state != Running)
                return;
            ending = why;
            ended = BugSample::millis(t - began);
            state = Draining;
        }
        wake.notify_one();
    }

  public:
    string filename;
    unsigned marks = 0;
    static constexpr size_t maxSize = 32u * 1024 * 1024;
    bool active() const { return state == Running; }
    bool saving() const { return state == Draining; }
    bool failed() const { return state == Failed; }
    bool full() const { return state == Full; }
    unsigned lost() const { return dropped.load(); }
    const BugSample &sample() const { return last; }
    void wait() {
        if (worker.joinable())
            worker.join();
    }
    ~BugLog() {
        finish("shutdown", now());
        wait();
    }
    void start(Session &s, const Path &output, int xpVersion, double t, size_t bound = maxSize) {
        namespace fs = std::filesystem;
        check(!active() && !saving(), "Finish the last bug log first");
        wait();
        check(bound >= 1024 && bound <= maxSize, "Invalid log size");
        check(output.is_absolute() && fs::is_directory(fs::symlink_status(output)), "Check Output folder");
        const Path folder = output / "CrewLink777";
        if (!fs::exists(fs::symlink_status(folder)))
            fs::create_directory(folder);
        check(fs::is_directory(fs::symlink_status(folder)), "Check Output/CrewLink777");
        auto epoch = std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
        std::time_t stamp = std::time_t(epoch / 1000);
        std::tm utc{};
#ifdef _WIN32
        check(gmtime_s(&utc, &stamp) == 0);
        const char *platform = "windows-x64";
#elif defined(__aarch64__) || defined(__arm64__)
        check(gmtime_r(&stamp, &utc) != nullptr);
        const char *platform = "mac-arm64";
#else
        check(gmtime_r(&stamp, &utc) != nullptr);
        const char *platform = "mac-x64";
#endif
        char when[32]{};
        check(std::strftime(when, sizeof when, "%Y%m%d-%H%M%SZ", &utc) != 0);
        string name = "CL777-" + string(when) + "-" + newCode().substr(0, 6) + ".log";
        string header = "CrewLink777 buglog=1 plugin=0.17.0-alpha.1 protocol=16 platform=" + string(platform) +
                        " xp_build=" + std::to_string(xpVersion) + " utc=" + when +
                        " utc_ms=" + std::to_string(epoch) +
                        "\n# Local diagnostics. Times from start in ms. Search event=MARK or END reason=.\n";
        auto file = create(folder / name);
        check(file != nullptr, "Cannot create local bug log");
        if (!write(file, header)) {
            std::fclose(file);
            throw std::runtime_error("Cannot write local bug log");
        }
        state = Running;
        front = count = marks = gap = 0;
        dropped = 0;
        limit = bound - header.size();
        began = previous = t;
        checked = lastRow = lastMark = -10;
        detailUntil = 0;
        last = {};
        filename.swap(name);
        try {
            worker = std::thread([this, file] { run(file); });
        } catch (...) {
            std::fclose(file);
            state = Failed;
            throw;
        }
        s.diagnostics = {};
        s.diagnostics.enabled = true;
    }
    enum class Issue { Pairing, Operation, Situation, Plan };
    void issue(Issue issue, double t) {
        if (!active())
            return;
        BugSample row = last;
        row.ms = BugSample::millis(t - began);
        row.type = issue == Issue::Pairing     ? "PAIR_ERROR"
                   : issue == Issue::Situation ? "STATE_ERROR"
                   : issue == Issue::Plan      ? "PLAN_ERROR"
                                               : "CONTROL_ERROR";
        push(row);
    }
    template <class Sim> bool update(Session &s, const Sim &sim, double t, bool mark = false) noexcept {
        if (!active())
            return false;
        try {
            gap = std::max(gap, BugSample::millis(t - previous));
            previous = t;
            if (mark && t - lastMark < .5)
                return false;
            if (!mark && t - checked < .25 && s.diagnostics.rejected == last.input.rejected)
                return false;
            checked = t;
            BugSample row;
            row.capture(s, sim, t);
            bool change = row.changed(last);
            if (!mark && !change && t - lastRow < (t < detailUntil ? .25 : 1.))
                return false;
            row.type = mark ? "MARK" : lastRow < 0 ? "START" : change ? "CHANGE" : "SAMPLE";
            row.ms = BugSample::millis(t - began);
            row.marker = marks + unsigned(mark);
            row.gap = gap;
            if (!push(row))
                return false;
            if (mark) {
                ++marks;
                lastMark = t;
                detailUntil = t + 10;
            }
            last = row;
            lastRow = t;
            gap = 0;
            return true;
        } catch (...) {
            finish("capture_error", t);
            return false;
        }
    }
    template <class Sim> void stop(Session &s, const Sim &sim, double t, const string *notice = nullptr) {
        s.diagnostics.enabled = false;
        if (!active())
            return;
        try {
            // Network errors may already have cleared Session. Keep the last good sample.
            BugSample end;
            if (s.active || s.wire.open())
                end.capture(s, sim, t);
            else
                end = last;
            end.input = s.diagnostics;
            end.type = "STOP";
            end.ms = BugSample::millis(t - began);
            end.marker = marks;
            end.gap = std::max(gap, BugSample::millis(t - previous));
            push(end);
        } catch (...) {
        }
        finish(notice ? reason(*notice) : "user_stop", t);
    }
};
} // namespace crew
