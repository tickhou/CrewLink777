#pragma once
#include "identity.hpp"
#include <atomic>
#include <future>
#include <map>
#include <memory>

namespace crew {
// A disk snapshot for FF and generic XP12 pairings. The active database selected in the CDU
// and any changes made after pairing still require a crew cross-check.
struct Navigation {
    using Path = std::filesystem::path;
    string ffCycle, revision, xpCycle;
    Bytes database, core, procedures;
    static bool digits(const string &s) {
        return !s.empty() && s.find_first_not_of("0123456789") == string::npos;
    }
    static bool cycle(const string &s) {
        return s.size() == 4 && digits(s) && s.substr(2) >= "01" && s.substr(2) <= "14";
    }
    bool xpReady() const {
        return cycle(xpCycle) && core.size() == 32 && procedures.size() == 32;
    }
    bool readyFor(const Identity &id) const {
        return id.ff() ? ready() : !id.checkXPNav() || xpReady();
    }
    void encodeXP(Writer &w) const {
        check(xpReady(), "XP navigation check incomplete");
        w.str(xpCycle);
        w.b += core + procedures;
    }
    void matchXP(Reader &r) const {
        check(xpReady() && r.str() == xpCycle, "Match XP AIRAC on both seats");
        check(r.bytes(32) == core, "X-Plane navigation files differ. Update both seats");
        check(r.bytes(32) == procedures, "CIFP procedures differ. Update both seats");
    }
    void requirePlanFor(const string &airac, const Identity &id) const {
        if (id.ff())
            requirePlan(airac, id.xp);
        else if (id.checkXPNav())
            check(xpReady() && xpCycle == airac, "Match flight plan with the XP AIRAC");
    }
    bool ready() const {
        return cycle(ffCycle) && cycle(xpCycle) && revision.size() <= 3 && digits(revision) &&
               database.size() == 32 && core.size() == 32 && procedures.size() == 32;
    }
    void encode(Writer &w) const {
        check(ready(), "Navigation check incomplete");
        w.str(ffCycle);
        w.str(revision);
        w.str(xpCycle);
        w.b += database + core + procedures;
    }
    void match(Reader &r, bool sameXP) const {
        Navigation peer{r.str(), r.str(), r.str(), r.bytes(32), r.bytes(32), r.bytes(32)};
        check(ready() && peer.ready(), "Invalid navigation check");
        if (ffCycle != peer.ffCycle || revision != peer.revision)
            throw std::runtime_error("FF AIRAC " + ffCycle + "." + revision + " / peer " + peer.ffCycle +
                                     "." + peer.revision + " / match both");
        check(database == peer.database, "FF navigation files differ. Update both seats");
        if (xpCycle != peer.xpCycle)
            throw std::runtime_error("XP AIRAC " + xpCycle + " / peer " + peer.xpCycle + " / match both");
        if (sameXP) {
            check(core == peer.core, "X-Plane navigation files differ. Update both seats");
            check(procedures == peer.procedures, "CIFP procedures differ. Update both seats");
        }
    }
    void requirePlan(const string &airac, int xp) const {
        check(ready(), "Check AIRAC before sharing");
        if (airac != ffCycle)
            throw std::runtime_error("Plan " + airac + " / FF " + ffCycle + " / match AIRAC");
        check(xp != 12 || xpCycle == airac, "Match XP12 and FF AIRAC before sharing a plan");
    }
    static string field(const Path &file, const string &key, bool colon) {
        std::ifstream f(file, std::ios::binary);
        char buf[512];
        f.read(buf, sizeof buf);
        string header(buf, size_t(f.gcount()));
        size_t pos = header.find(key);
        check(pos != string::npos, "Missing navigation cycle or revision");
        pos = header.find_first_not_of(" \t", pos + key.size());
        if (colon) {
            check(pos < header.size() && header[pos] == ':', "Invalid FF cycle information");
            pos = header.find_first_not_of(" \t", pos + 1);
        }
        check(pos < header.size(), "Missing AIRAC number");
        size_t end = header.find_first_of(" \t\r\n,", pos);
        return header.substr(pos, end - pos);
    }
    struct Scan {
        const std::atomic<bool> &cancel;
        uintmax_t remaining = 2ull * 1024 * 1024 * 1024;
        std::array<uint8_t, 65536> chunk;
        void guard() const { check(!cancel.load(), "Navigation scan cancelled"); }
        Bytes digest(const Path &p, bool text) {
            namespace fs = std::filesystem;
            guard();
            check(fs::is_regular_file(p), "Incomplete navigation data");
            auto stamp = fs::last_write_time(p);
            auto size = fs::file_size(p);
            check(size && size <= 512ull * 1024 * 1024 && size <= remaining, "Check navigation file sizes");
            remaining -= size;
            std::ifstream input(p, std::ios::binary);
            crypto_blake2b_ctx state;
            crypto_blake2b_init(&state, 32);
            for (uintmax_t left = size; left;) {
                guard();
                size_t n = size_t(std::min<uintmax_t>(left, chunk.size()));
                check(bool(input.read(reinterpret_cast<char *>(chunk.data()), n)), "Navigation read failed");
                left -= n;
                if (text)
                    n = size_t(std::remove(chunk.begin(), chunk.begin() + n, uint8_t('\r')) - chunk.begin());
                crypto_blake2b_update(&state, chunk.data(), n);
            }
            check(stamp == fs::last_write_time(p) && size == fs::file_size(p),
                  "Navigation data changed. Pair again after update");
            Bytes id(32, 0);
            crypto_blake2b_final(&state, reinterpret_cast<uint8_t *>(id.data()));
            return id;
        }
    };
    static Navigation read(const Path &root, const Path &plane, const std::atomic<bool> &cancel,
                           bool nativeOnly = false) try {
        namespace fs = std::filesystem;
        check(root.is_absolute() && (nativeOnly || plane.is_absolute()), "Missing navigation paths");
        Scan scan{cancel, 2ull * 1024 * 1024 * 1024, {}};
        Navigation n;
        const auto custom = root / "Custom Data";
        Path ff;
        fs::file_time_type ffStamp{};
        if (!nativeOnly) {
            ff = custom / "STSFF" / "nav-data" / "ndbl" / "data";
            const bool updated = fs::exists(ff);
            if (!updated)
                ff = plane / "data" / "fallbackNavdata";
            ffStamp = fs::last_write_time(ff);
            auto info = ff / "cycle_info.txt";
            check(fs::is_regular_file(info), "Missing FF cycle information");
            n.ffCycle = field(info, "AIRAC cycle", true);
            n.revision = field(info, "Version", true);
            check(cycle(n.ffCycle) && digits(n.revision) && n.revision.size() <= 3, "Invalid FF cycle information");
            if (updated) {
                auto one = scan.digest(ff / "nav1.db", false);
                n.database = fingerprint(one + scan.digest(ff / "nav2.db", false));
            } else
                n.database = scan.digest(ff / "navdata.zip", false);
        }
        check(!fs::exists(custom / "earth_424.dat"), "ARINC master data needs manual verification");
        bool installed = fs::exists(custom / "CIFP");
        for (auto name : {"nav", "fix", "awy", "hold", "mora", "msa", "aptmeta"})
            installed |= fs::exists(custom / (string("earth_") + name + ".dat"));
        const auto base = installed ? custom : root / "Resources" / "default data";
        auto baseStamp = fs::last_write_time(base);
        Writer native;
        for (auto name : {"nav", "fix", "awy", "hold", "mora", "msa", "aptmeta"}) {
            const auto file = base / (string("earth_") + name + ".dat");
            if (!fs::exists(file) && string(name) != "nav" && string(name) != "fix" && string(name) != "awy")
                continue;
            check(fs::is_regular_file(file), "Missing X-Plane navigation files");
            auto code = field(file, "data cycle ", false);
            if (n.xpCycle.empty())
                n.xpCycle = code;
            check(cycle(code) && n.xpCycle == code, "Mixed X-Plane AIRAC files. Finish update first");
            native.str(name);
            native.b += scan.digest(file, true);
        }
        n.core = fingerprint(native.b);
        const auto dir = base / "CIFP";
        auto dirStamp = fs::last_write_time(dir);
        std::map<string, Path> files;
        size_t visited = 0;
        for (const auto &entry : fs::directory_iterator(dir)) {
            scan.guard();
            check(++visited <= 65536, "Too many procedure files");
            auto name = entry.path().filename().u8string();
            for (char &c : name)
                if (c >= 'a' && c <= 'z')
                    c = char(c - 'a' + 'A');
            if (name.size() < 5 || name.compare(name.size() - 4, 4, ".DAT") || name[0] == '.')
                continue;
            check(name.size() <= 64 && files.emplace(name, entry.path()).second, "Invalid CIFP file set");
        }
        check(!files.empty(), "Missing CIFP procedures");
        Writer manifest;
        for (const auto &item : files) {
            manifest.str(item.first);
            manifest.b += scan.digest(item.second, true);
        }
        n.procedures = fingerprint(manifest.b);
        check(dirStamp == fs::last_write_time(dir) && baseStamp == fs::last_write_time(base) &&
                  (nativeOnly || ffStamp == fs::last_write_time(ff)), "Navigation folders changed. Pair again");
        return n;
    } catch (const std::filesystem::filesystem_error &) {
        throw std::runtime_error(nativeOnly ? "Check X-Plane navigation and CIFP folders" :
                                 "Check FF, X-Plane navigation and CIFP folders");
    }
};

// No XPLM calls on the worker. A disconnected scan cannot enter a new session.
struct NavJob {
    std::future<Navigation> job;
    std::shared_ptr<std::atomic<bool>> cancelled;
    void stop() {
        if (cancelled)
            cancelled->store(true);
    }
    ~NavJob() { stop(); }
    bool finished() {
        return job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
    void start(Navigation::Path root, Navigation::Path plane, bool nativeOnly = false) {
        check(!job.valid() || finished(), "Previous navigation scan stopping. Try again");
        cancelled = std::make_shared<std::atomic<bool>>(false);
        job = std::async(std::launch::async, [root, plane, nativeOnly, flag = cancelled]() {
            return Navigation::read(root, plane, *flag, nativeOnly);
        });
    }
    void poll(Navigation &nav) {
        if (finished() && !cancelled->load())
            nav = job.get();
    }
};
} // namespace crew
