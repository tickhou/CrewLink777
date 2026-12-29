#pragma once
#include "ff_timers.hpp"
#include "shared_systems.hpp"
#include <future>

namespace crew {
// FF exposes status animations and annunciators, not a writable mapping from
// an indication to a failure. A lamp can also illuminate during a test. Keep
// indication history separate from FF's own failure records in a saved state.
struct FFLiveFaults {
    static constexpr size_t count = Damage::count + Cautions::count + Breakers::count;
    static constexpr size_t maxBytes = 64;
    static constexpr double settle = .25, persist = 1.5, savedLifetime = 90;
    unsigned common = 0, activeCAPT = 0, activeFO = 0, different = 0, events = 0;
    string first, last;

  private:
    struct Seat {
        uint8_t stable = 0, sample = 0; // 0 unknown, 1 off, 2 on
        double since = 0;
        bool observe(uint8_t value, double t) {
            if (!value || !stable) {
                stable = sample = value;
                since = t;
            } else if (value != sample) {
                sample = value;
                since = t;
            } else if (stable != sample && t - since >= settle) {
                stable = sample;
                return true;
            }
            return false;
        }
    };
    struct Pair {
        Seat cap, fo;
        double since = 0;
        uint8_t direction = 0, leader = 0;
        bool reported = false;
    };
    std::array<Pair, count> signals{};
    double sampled = -1;

    // Save exchange is opt-in at both seats. An idle frame costs one byte.
    // TCP carries a full list once per new save in bounded sequential chunks.
    // The first includes the canonical layout fingerprint. No local labels,
    // filenames, timers or unparsed FF data are carried in any frame.
    enum : uint8_t { Off, Wait, Chunk, Done, Join, Ack };
    static constexpr size_t nextSize = maxBytes - 9, firstSize = nextSize - 32;
    bool enabled = false, agreed = false, introduced = false;
    // The upper five bits distinguish a new opt-in from a delayed response
    // to an old one. The paired TCP link supplies ordering and authentication.
    uint8_t epoch = 0, peerEpoch = 0, reply = 0;
    uint32_t serial = 0, incoming = 0;
    size_t offset = 0, total = 0;
    double started = -1, captured = -1, received = -1;
    FFCheck local, remote, partial;
    string report, notice, problem;
    bool unequal = false;
    friend struct FFLiveFaultWatch;

    static bool recent(double t, double at) { return at >= 0 && t >= at && t - at < savedLifetime; }
    void clearRemote() {
        remote = partial = {};
        started = received = -1;
        total = 0;
        unequal = false;
        report.clear();
        notice.clear();
    }
    void clearLocal() {
        local = {};
        captured = -1;
        offset = 0;
        unequal = false;
        report.clear();
        notice.clear();
    }
    void watch(bool value) {
        if (enabled == value)
            return;
        clearRemote();
        clearLocal();
        agreed = introduced = false;
        peerEpoch = reply = 0;
        enabled = value;
        if (enabled)
            epoch = uint8_t(1 + epoch % 31);
        serial = incoming = 0;
        problem.clear();
    }
    void compare(double t) {
        if (!savedFresh(t))
            return;
        unequal = local.id != remote.id || local.states != remote.states;
        if (local.id != remote.id || local.states.size() != remote.states.size()) {
            report = "CLCHECK / FF failure lists differ";
        } else {
            unsigned changed = 0, set = 0;
            size_t index = 0;
            for (size_t i = 0; i < local.states.size(); ++i) {
                if (local.states[i])
                    ++set;
                if (local.states[i] != remote.states[i]) {
                    if (!changed)
                        index = i;
                    ++changed;
                }
            }
            if (changed) {
                // Use only the corresponding label from the locally parsed save.
                auto label = local.names.at(index).substr(0, 42);
                for (auto &c : label)
                    if (c < ' ' || c > '~')
                        c = '?';
                report = std::to_string(changed) + " saved diff / " + label;
            } else {
                report = std::to_string(local.states.size()) + " saved rows match / " +
                         std::to_string(set) + " nonzero";
            }
        }
        notice = report;
    }
    void publish(FFCheck snapshot, double t) {
        check(enabled && snapshot.ready() && !snapshot.states.empty() &&
                  snapshot.states.size() == snapshot.names.size() && snapshot.states.size() <= FFCheck::maximum,
              "Invalid local FF failure snapshot");
        clearLocal();
        local = std::move(snapshot);
        captured = t;
        if (!++serial)
            ++serial;
        compare(t);
    }

  public:
    void reset() {
        auto previous = epoch;
        *this = {};
        epoch = previous;
    }
    // Always pass the two seats in CAPT, FO order, regardless of the PF.
    // Losing a ref or pairing with an indication already on is not an edge.
    string update(const ExtraSystems &captain, const ExtraSystems &officer, double t, bool valid = true) {
        if (!valid || !std::isfinite(t) || t < 0) {
            reset();
            return {};
        }
        if (sampled >= 0 && (t < sampled || t - sampled > 5))
            signals = {};
        sampled = t;
        common = activeCAPT = activeFO = different = 0;
        first.clear();
        unsigned changes = 0;
        string message;
        auto emit = [&](const string &text) {
            if (!changes++)
                message = text;
        };
        size_t index = 0;
        auto group = [&](const auto &a, const auto &b, const auto &labels, const char *kind) {
            for (size_t i = 0; i < a.count; ++i) {
                auto &p = signals[index++];
                auto x = p.cap.observe(a.has(i) ? (a.on(i) ? 2 : 1) : 0, t);
                auto y = p.fo.observe(b.has(i) ? (b.on(i) ? 2 : 1) : 0, t);
                bool cap = p.cap.stable == 2, fo = p.fo.stable == 2;
                activeCAPT += cap;
                activeFO += fo;
                bool known = p.cap.stable && p.fo.stable;
                common += known;
                auto label = [&] { return string(kind) + labels[i]; };
                if (known && cap != fo) {
                    uint8_t side = cap ? 1 : 2;
                    if (p.direction != side) {
                        p.direction = side;
                        p.leader = x == y ? 0 : x ? 1 : 2;
                        p.reported = false;
                        p.since = t;
                    }
                    if (p.reported || (t - p.since >= persist && p.cap.sample == p.cap.stable &&
                                       p.fo.sample == p.fo.stable)) {
                        ++different;
                        if (first.empty())
                            first = (cap ? "CAPT / " : "FO / ") + label();
                        if (!p.reported) {
                            p.reported = true;
                            emit((cap ? "CAPT only / " : "FO only / ") + label());
                        }
                    }
                } else {
                    if (known && p.reported)
                        emit("FF matched / " + label());
                    // Do not announce a second edge if one seat merely caught up.
                    bool caughtUp = (p.leader == 1 && y) || (p.leader == 2 && x);
                    if ((x || y) && (!known || (!caughtUp && !p.reported)))
                        emit((x && y ? "Both / " : x ? "CAPT / " : "FO / ") + label() +
                             ((x ? cap : fo) ? " ON" : " OFF"));
                    p.direction = p.leader = 0;
                    p.reported = false;
                }
                if (known && cap != fo && (x || y))
                    emit((x ? "CAPT / " : "FO / ") + label() + ((x ? cap : fo) ? " ON" : " OFF"));
            }
        };
        group(captain.damage, officer.damage, damageNames, "FF damage / ");
        group(captain.cautions, officer.cautions, cautionNames, "FF lamp / ");
        group(captain.breakers, officer.breakers, breakerNames, "FF CB / ");
        if (changes) {
            events += changes;
            if (changes > 1)
                message += " +" + std::to_string(changes - 1);
            last = message;
        }
        return message;
    }

    bool watching() const { return enabled; }
    bool peerWatching() const { return agreed; }
    bool savedFresh(double t) const {
        return enabled && agreed && recent(t, captured) && recent(t, received) && local.ready() && remote.ready();
    }
    bool savedDifferent(double t) const { return savedFresh(t) && unequal; }
    string saved(double t) const {
        if (!enabled)
            return "CLCHECK watch off";
        if (!agreed)
            return "Waiting for both seats to opt in";
        if (!problem.empty())
            return problem;
        if (!recent(t, captured))
            return "Save a new CLCHECK in FF Situations";
        if (total)
            return "Receiving peer CLCHECK flags";
        if (!savedFresh(t))
            return "Waiting for a new peer CLCHECK";
        return report;
    }
    void write(Writer &w, double t, bool allowed = true) {
        // A pilot may log in or pause before the next UI / worker poll.
        if (!allowed)
            watch(false);
        if (!enabled) {
            w.u8(Off);
            return;
        }
        if (!introduced || (!agreed && !reply)) {
            introduced = true;
            w.u8(uint8_t(Join | (epoch << 3)));
            return;
        }
        if (reply) {
            w.u8(uint8_t(Ack | (reply << 3)));
            reply = 0;
            return;
        }
        if (!recent(t, captured)) {
            w.u8(Wait);
            return;
        }
        if (offset == local.states.size()) {
            w.u8(Done);
            return;
        }
        w.u8(Chunk);
        w.u32(serial);
        w.u16(uint16_t(local.states.size()));
        w.u16(uint16_t(offset));
        if (offset == 0)
            w.b += local.id;
        auto n = std::min(local.states.size() - offset, offset ? nextSize : firstSize);
        w.b.append(local.states, offset, n);
        offset += n;
    }
    void read(Reader &r, double t) {
        auto ctl = r.u8(), mode = ctl & 7u, epochIn = ctl >> 3;
        check(mode <= Ack && ((mode == Join || mode == Ack) == (epochIn != 0)), "Invalid FF watch mode");
        if (mode != Chunk) {
            if (!enabled || mode == Off) {
                agreed = introduced = false;
                peerEpoch = reply = 0;
                incoming = 0;
                offset = 0;
                clearRemote();
            } else if (mode == Join) {
                if (peerEpoch != epochIn) {
                    peerEpoch = uint8_t(epochIn);
                    offset = incoming = 0;
                    clearRemote();
                }
                reply = peerEpoch;
            } else if (mode == Ack && introduced && epochIn == epoch) {
                agreed = true;
            } else if (agreed && mode == Wait)
                clearRemote();
            else if (agreed && mode == Done)
                check(!total, "Incomplete FF fault watch list");
            return;
        }
        const auto revision = r.u32();
        const size_t size = r.u16(), position = r.u16();
        check(revision && size && size <= FFCheck::maximum && position < size &&
                  (!position || (position >= firstSize && (position - firstSize) % nextSize == 0)),
              "Invalid FF watch chunk");
        Bytes layout = position ? Bytes{} : r.bytes(32);
        auto flags = r.bytes(std::min(size - position, position ? nextSize : firstSize));
        // A cancellation can cross packets already queued by the other seat.
        if (!enabled || !agreed)
            return;
        if (position == 0) {
            check(revision > incoming, "Repeated FF watch snapshot");
            clearRemote();
            partial.id = std::move(layout);
            incoming = revision;
            total = size;
            started = t;
        }
        check(total != 0, "Missing first FF fault watch chunk");
        check(incoming == revision && total == size && position == partial.states.size(),
              "Out of order FF fault watch chunk");
        if (t < started || t - started > 10) {
            clearRemote();
            return;
        }
        partial.states += flags;
        if (partial.states.size() == total) {
            total = 0;
            remote = std::move(partial);
            received = t;
            compare(t);
        }
    }
};

// Only an explicitly enabled, newly saved CLCHECK can produce a comparison.
// Never inspect unrelated situations, open aircraft executables or write any
// file. All filesystem operations, parsing and hashing run off the sim thread.
struct FFLiveFaultWatch {
    using Path = std::filesystem::path;
    using Stamp = std::filesystem::file_time_type;
  private:
    struct File {
        Stamp stamp{};
        uintmax_t bytes = 0;
        bool operator==(const File &b) const { return stamp == b.stamp && bytes == b.bytes; }
    };
    struct Scan {
        File file;
        FFCheck snapshot;
        bool invalid = false;
    };
    std::future<Scan> task;
    bool discarded = false;
    File seen, accepted;
    Stamp enabledAt{};
    double next = 0;
    Path root;
    Identity plane;

    static Scan scan(const Path &path, const Identity &id, Stamp after, File previous, File loaded) {
        namespace fs = std::filesystem;
        Scan out;
        try {
            auto p = FFTimers::folder(path, id) / "failures.state.ini";
            if (!fs::is_regular_file(fs::symlink_status(p)))
                return out;
            auto stamp = fs::last_write_time(p);
            if (stamp < after)
                return out;
            out.file = {stamp, fs::file_size(p)};
            // Two identical observations before parsing avoid reporting a
            // partially written list while FF is still saving the situation.
            if (!(out.file == previous) || out.file == loaded)
                return out;
            auto raw = FFCheck::readSaved(p, true);
            check(fs::last_write_time(p) == stamp && raw.size() == out.file.bytes,
                  "FF situation still changing");
            out.snapshot = FFCheck::comparable(raw);
        } catch (...) {
            out.invalid = out.file.bytes != 0;
        }
        return out;
    }
    bool complete() const {
        return task.valid() && task.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

  public:
    bool busy() const { return task.valid(); }
    void reset(FFLiveFaults &faults) {
        discarded = true;
        root.clear();
        plane = {};
        seen = accepted = {};
        next = 0;
        faults.watch(false);
        if (complete())
            task = {};
    }
    string poll(const Path &path, const Identity &id, double t, bool enable, FFLiveFaults &faults) {
        if (!enable || !id.ff() || path.empty() || !std::isfinite(t)) {
            reset(faults);
            return {};
        }
        if (!faults.watching() || root != path || plane.model != id.model || plane.version != id.version ||
            plane.xp != id.xp) {
            reset(faults);
            root = path;
            plane = id;
            enabledAt = Stamp::clock::now();
            faults.watch(true);
        }
        try {
            if (complete()) {
                auto out = task.get();
                if (!discarded) {
                    if (!(seen == out.file) || out.invalid) {
                        faults.clearLocal();
                        accepted = {};
                    }
                    seen = out.file;
                    faults.problem = out.invalid ? "Check FF CLCHECK and save again" : "";
                    if (out.snapshot.ready()) {
                        faults.publish(std::move(out.snapshot), t);
                        accepted = seen;
                    }
                }
            }
            if (!busy() && t >= next) {
                next = t + .75;
                discarded = false;
                task = std::async(std::launch::async, scan, root, plane, enabledAt, seen, accepted);
            }
        } catch (...) {
            faults.clearLocal();
            accepted = {};
            faults.problem = "Check local FF CLCHECK";
            next = t + 2;
        }
        return std::exchange(faults.notice, {});
    }
};
} // namespace crew
