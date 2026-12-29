#pragma once
// Included after Ref in sim.hpp. Implements the shared-cockpit contract
// described by BetterPushback in src/xplane.c. Only FO owns the slave flag.
namespace crew {
struct Pushback {
    using B = TugState;
    Ref running, connected, slave, plan, done, name;
    XPLMCommandRef start = nullptr;
    uint32_t library = 0;
    bool owns = false, closing = false, sent = false, seen = false, paired = false;
    double waitUntil = 0;
    uint8_t model = 0;
    string message;

    static uint32_t inventory(const std::filesystem::path &base) {
        // Read only the standard plugin version line and bounded tug configs,
        // once when binding. No filenames or config strings enter the wire.
        namespace fs = std::filesystem;
        if (!base.is_absolute())
            return 0;
        auto config = [](const fs::path &p) -> string {
            std::error_code ec;
            if (!fs::is_regular_file(p, ec))
                return {};
            std::ifstream file(p, std::ios::binary);
            string s(32769, '\0');
            file.read(s.data(), std::streamsize(s.size()));
            if (file.bad() || !file.eof() || file.gcount() <= 0)
                return {};
            s.resize(size_t(file.gcount()));
            s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
            return s;
        };
        std::istringstream cfg(config(base / "skunkcrafts_updater.cfg"));
        string line, manifest;
        while (std::getline(cfg, line))
            if (line.rfind("version|", 0) == 0 && line.size() > 8 && line.size() < 48 &&
                line.find_first_not_of("0123456789.", 8) == string::npos)
                manifest = line;
        if (manifest.empty())
            return 0;
        for (size_t i = 1; i < std::size(tugModels); ++i) {
            auto item = config(base / "objects" / "tugs" / tugModels[i] / "info.cfg");
            if (item.empty())
                return 0;
            manifest += '\n' + string(tugModels[i]) + '\n' + item;
        }
        auto hash = fingerprint(manifest);
        return Reader{hash}.u32();
    }
    void bind() {
        if (owns)
            return;
        *this = {};
        running = Ref("bp/started");
        if (!running.scalar())
            return;
        connected = Ref("bp/connected");
        slave = Ref("bp/slave_mode");
        plan = Ref("bp/plan_complete");
        done = Ref("bp/op_complete");
        name = Ref("bp/tug_name");
        start = XPLMFindCommand("BetterPushback/start");
        if (!start || !connected.scalar() || !(name.type & xplmType_Data) || !name.writable)
            return;
        for (auto r : {slave, plan, done})
            if (!r.scalar() || !r.writable)
                return;
        char path[4096]{};
        XPLMGetSystemPath(path);
        library = inventory(std::filesystem::u8path(path) / "Resources" / "plugins" / "BetterPushback");
    }
    B read() const {
        B state;
        if (!running.scalar())
            return state;
        state.flags = B::Present;
        auto mark = [&](const Ref &r, uint8_t flag) {
            auto v = r.get();
            if (v == 1)
                state.flags |= flag;
            return r.scalar() && (v == 0 || v == 1);
        };
        bool valid = mark(running, B::Running);
        valid &= mark(connected, B::Attached);
        valid &= mark(slave, B::Slave);
        valid &= mark(plan, B::Planned);
        valid &= mark(done, B::Done);
        state.library = valid ? library : 0;
        if (state.library && owns && !closing && state.has(B::Slave))
            state.flags |= B::Armed;
        if (state.has(B::Running)) {
            auto n = name.text();
            for (size_t i = 1; i < std::size(tugModels); ++i)
                if (n == tugModels[i])
                    state.tug = uint8_t(i);
        }
        return state;
    }
    static string status(const B &b) {
        return !b.has(B::Present) ? "No BP" :
               b.has(B::Running) ? (b.has(B::Done) ? "Finishing" :
                                    b.has(B::Attached) ? "Attached" : "Starting") :
               b.has(B::Armed) ? "Ready" : b.has(B::Slave) ? "Follower" :
               !b.library ? "View only" : "Idle";
    }
    static bool clear(const Session &s) {
        auto &a = s.motion.extra, &b = s.other.extra;
        return a.parked && b.parked && s.motion.ground && s.other.ground &&
               !a.blockedForTow() && !b.blockedForTow();
    }
    static bool eligible(const Session &s) {
        auto &a = s.motion.extra, &b = s.other.extra;
        return s.profile.ff() && s.me.xp == s.peer.xp && !s.pf.fo && clear(s) &&
               a.bp.compatible(b.bp) && !a.tugBusy() && !b.tugBusy() &&
               !a.bp.has(B::Slave) && !b.bp.has(B::Slave) && !a.ramp.on(2) && !b.ramp.on(2);
    }
    void retire() {
        if (!closing || !owns)
            return;
        // BP asserts if slave_mode is written even once during a push.
        if (slave.get() == 1) {
            if (running.get() != 0 || connected.get() != 0) {
                if (sent && done.get() == 0)
                    done.set(1);
                return;
            }
            slave.set(0);
            if (slave.get() != 0)
                return;
        }
        owns = closing = sent = seen = false;
        model = 0;
        waitUntil = 0;
    }
    void cancel() {
        paired = false;
        closing = owns;
        retire();
    }
    void update(Session &s, uint8_t &consent, double t) {
        auto &a = s.motion.extra;
        const auto &b = s.other.extra;
        auto finish = [&](const string &reason) {
            message = reason;
            consent &= uint8_t(~ExtraSystems::Tow);
            a.consent = consent;
            cancel();
            s.note(reason, t);
        };
        if (!(consent & ExtraSystems::Tow)) {
            cancel();
            return;
        }
        if (!s.live(t)) {
            // Pause preserves the same operation. Disconnect calls cancel().
            if (s.active && s.clock.fresh(t) && s.practice())
                return;
            return finish("BP link suspended");
        }
        if (!s.practice() || s.pf.fo || !s.motion.ground || !s.other.ground || !a.bp.compatible(b.bp) ||
            !s.profile.ff() || s.me.xp != s.peer.xp)
            return finish("BP link stopped / check both aircraft");
        if (!(b.consent & ExtraSystems::Tow)) {
            if (paired || a.tugBusy() || b.tugBusy())
                return finish("BP link off / check tug");
            message = "Waiting for both pilots";
            return;
        }
        paired = true;
        if (s.host) {
            if (a.bp.has(B::Slave) || (a.tugBusy() && !b.bp.has(B::Armed)))
                return finish("BP not ready / captain only");
            if (!a.tugBusy() && !b.tugBusy() && (!clear(s) || a.ramp.on(2) || b.ramp.on(2)))
                return finish("Ramp changed / confirm clearance again");
            message = !b.bp.has(B::Armed) ? "Wait for FO ready" :
                      a.tugBusy() ? "CAPT controls pushback" : "Ready / CAPT starts BetterPushback";
            return;
        }
        if (b.bp.has(B::Slave) || closing)
            return finish("BP mode conflict");
        if (!owns) {
            if (!eligible(s) || running.get() != 0 || connected.get() != 0 || slave.get() != 0)
                return finish("Wait for both tugs to be idle");
            slave.set(1);
            if (slave.get() != 1)
                return finish("BP follower mode unavailable");
            owns = true;
            message = "Ready / wait for CAPT";
            return;
        }
        if (slave.get() != 1)
            return finish("BP follower mode lost");
        if (!sent) {
            if (a.tugBusy() || running.get() != 0 || connected.get() != 0)
                return finish("Unexpected local tug");
            if (!clear(s) || a.ramp.on(2) || (b.ramp.on(2) && !b.bp.has(B::Running)))
                return finish("Ground changed / check before push");
            if (!b.bp.has(B::Running))
                return;
            if (b.bp.has(B::Done) || b.bp.has(B::Attached))
                return finish("Too late to join this push");
            if (!b.bp.tug) {
                if (!waitUntil)
                    waitUntil = t + 12;
                if (t >= waitUntil)
                    finish("Unknown tug / CAPT motion only");
                return;
            }
            model = b.bp.tug;
            char buf[64]{};
            std::strcpy(buf, tugModels[model]);
            XPLMSetDatab(name.h, buf, 0, int(sizeof buf));
            if (name.text() != tugModels[model])
                return finish("Unable to confirm tug model");
            done.set(0);
            plan.set(b.bp.has(B::Planned));
            if (slave.get() != 1 || running.get() != 0 || done.get() != 0 ||
                plan.get() != int(b.bp.has(B::Planned)))
                return finish("BP rejected initial settings");
            sent = true;
            waitUntil = t + 2;
            XPLMCommandOnce(start);
            message = string("Joining / ") + tugModels[model];
            return;
        }
        if (!b.bp.has(B::Running))
            return finish("CAPT push ended / verify disconnect");
        if (b.bp.tug && b.bp.tug != model)
            return finish("Tug changed / check both seats");
        if (!a.bp.has(B::Running)) {
            if (seen || t >= waitUntil)
                finish(seen ? "BP completed / check both seats" : "FO tug did not start");
            return;
        }
        seen = true;
        if (plan.get() != int(b.bp.has(B::Planned)))
            plan.set(b.bp.has(B::Planned));
        if (done.get() != int(b.bp.has(B::Done)))
            done.set(b.bp.has(B::Done));
        message = b.bp.has(B::Done) ? "Releasing / follow CAPT" :
                  b.bp.has(B::Attached) != a.bp.has(B::Attached) ? "Check both tug attachments" :
                  "Following CAPT / do not plan a second push";
    }
};
} // namespace crew
