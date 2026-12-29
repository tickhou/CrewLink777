#pragma once
#include "ff_failures.hpp"
#include "engine_faults.hpp"
#include <map>

namespace crew {
// An offline training copy only. Never load a situation, change a running
// failure, accept file names from the peer or overwrite an existing save.
struct FFTimers {
    using Times = std::vector<uint64_t>; // exact FF decimal seconds, in microseconds
    using Key = std::pair<string, uint64_t>;
    Bytes layout;
    std::vector<Key> rows;
    Times times;
    std::vector<uint8_t> enabled;
    size_t engineRow(const EnginePlan &plan) const {
        check(plan.active() && plan.valid() && rows.size() == enabled.size(), "Check FF engine plan");
        const string wanted = engineLabel(plan.event - 1, true);
        size_t found = rows.size();
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].first == wanted) {
                check(found == rows.size() && enabled[i], "FF engine item ambiguous or disabled");
                found = i;
            }
        check(found < rows.size(), "FF engine item not available");
        return found;
    }
    void schedule(const EnginePlan &plan) {
        const size_t index = engineRow(plan);
        check(times.size() == rows.size());
        times[index] = plan.time();
    }
    static constexpr uint64_t low = 30000000, high = 9000000000000000000ull;
    static uint64_t decimal(const string &n) {
        check(n.size() >= 8 && n.size() <= 20 && n.find('.') == n.size() - 7, "Unknown FF timer format");
        uint64_t v = 0;
        for (char c : n) {
            if (c == '.')
                continue;
            check(c >= '0' && c <= '9' && v <= (high - unsigned(c - '0')) / 10, "Invalid FF timer");
            v = v * 10 + unsigned(c - '0');
        }
        check(v >= low, "Use a fresh save with at least 30 s remaining");
        return v;
    }
    static string seconds(uint64_t v) {
        check(v >= low && v <= high, "Invalid FF time");
        return std::to_string(v / 1000000) + "." + std::to_string(v % 1000000 + 1000000).substr(1);
    }
    // Iterate sections without normalizing the local file's encoding or line endings.
    template <class F> static void scan(const Bytes &b, F visit) {
        size_t start = 0;
        while (start < b.size()) {
            auto end = b.find("\n[", start);
            if (end == string::npos)
                end = b.size();
            else
                ++end;
            if (b[start] == '[') {
                auto section = b.substr(start, end - start);
                auto title = section.substr(0, section.find_first_of("\r\n"));
                visit(title, section, start);
            }
            start = end;
        }
    }
    static string field(const string &s, const string &key, bool optional = false) {
        auto i = s.find("\n" + key);
        if (i == string::npos && optional)
            return {};
        check(i != string::npos && s.find("\n" + key, i + 1) == string::npos,
              "Missing or duplicate FF field");
        i += key.size() + 1;
        return s.substr(i, s.find_first_of("\r\n", i) - i);
    }
    static FFTimers parse(const Bytes &data) {
        auto checkList = FFCheck::parseSnapshot(data);
        FFTimers out;
        Writer layout;
        layout.b += checkList.id;
        std::map<Key, size_t> seen;
        scan(data, [&](auto &name, auto &entry, size_t) {
            if (name.rfind("[failList/", 0) != 0 || name.find('/', 10) != string::npos)
                return;
            auto i = out.rows.size();
            check(i < checkList.states.size() && !checkList.states[i],
                  "Use a clean FF situation without active failures");
            auto v = decimal(field(entry, "time>num="));
            auto key = Key{checkList.names[i], v};
            check(seen.emplace(key, i).second, "Ambiguous FF timer reference");
            layout.str(field(entry, "class>num="));
            auto disabled = field(entry, "disabled>bool=", true);
            layout.str(disabled);
            out.enabled.push_back(disabled.empty() || disabled == "0");
            out.rows.push_back(key);
            out.times.push_back(v);
        });
        check(out.rows.size() == checkList.states.size(), "Incomplete FF timer list");
        out.layout = fingerprint(layout.b);
        return out;
    }
    Bytes replace(const Bytes &b, const Times &source, bool main) const {
        check(source.size() == rows.size(), "Different FF timer counts");
        std::map<Key, size_t> ids;
        for (size_t i = 0; i < rows.size(); ++i)
            ids.emplace(rows[i], i);
        Bytes dst;
        size_t pos = 0, count = 0;
        scan(b, [&](auto &name, auto &entry, size_t base) {
            if (main && (name.rfind("[failList/", 0) != 0 || name.find('/', 10) != string::npos))
                return;
            if (entry.find("\ninfo>str=") == string::npos || entry.find("\ntime>num=") == string::npos)
                return;
            auto v = field(entry, "time>num=");
            auto it = ids.find({field(entry, "info>str="), decimal(v)});
            check(it != ids.end() && field(entry, "state>num=") == "0.000000", "FF subsystem timer mismatch");
            auto offset = base + entry.find("\ntime>num=") + 10;
            check(offset >= pos && b.compare(offset, v.size(), v) == 0, "Invalid FF timer offset");
            dst.append(b, pos, offset - pos);
            dst += seconds(source.at(it->second));
            pos = offset + v.size();
            ++count;
        });
        check(!main || count == rows.size(), "FF timer copy failed");
        dst.append(b, pos, string::npos);
        return dst;
    }
    static std::filesystem::path folder(const std::filesystem::path &root, const Identity &p) {
        namespace fs = std::filesystem;
        p.validate();
        check(p.ff() && root.is_absolute(), "FF777 required");
        auto dir = root;
        for (string part : std::vector<string>{"data", "states", "xp" + std::to_string(p.xp),
                                               p.model == "B77W" ? "777-300ER" : "777-200ER"}) {
            dir /= part;
            check(fs::is_directory(fs::symlink_status(dir)), "Check local FF situations folder");
        }
        for (auto name : {"CLCHECK", "clcheck", "Clcheck"})
            if (fs::is_directory(fs::symlink_status(dir / name)))
                return dir / name;
        throw std::runtime_error("Save a new CLCHECK in FF Situations");
    }
    static FFTimers read(const std::filesystem::path &root, const Identity &plane) {
        return parse(FFCheck::readSaved(folder(root, plane) / "failures.state.ini", true));
    }
    size_t within(const Bytes &expected, const Times &source, uint64_t tolerance) const {
        check(layout == expected && times.size() == source.size(), "FF layout or options differ");
        size_t n = 0;
        for (size_t i = 0; i < times.size(); ++i) {
            auto a = times[i], b = source[i];
            if ((a > b ? a - b : b - a) <= tolerance)
                ++n;
        }
        return n;
    }
    static void makeCopy(const std::filesystem::path &root, const Identity &plane, const Bytes &expected,
                         const Times &source, EnginePlan plan = {}) {
        namespace fs = std::filesystem;
        check(plan.valid() && (!plan.active() || plane.xp == 12), "XP12 engine exercise required");
        auto dir = folder(root, plane);
        const string slot = plan.active() ? "CLENGINE" : "CLTIMERS";
        auto target = dir.parent_path() / slot;
        check(!fs::exists(fs::symlink_status(target)), plan.active() ? "CLENGINE exists. Keep it or rename it first" :
                                                               "CLTIMERS exists. Keep it or rename it first");
        auto local = read(root, plane);
        check(local.layout == expected && local.rows.size() == source.size(), "FF layout or options differ");
        if (plan.active()) {
            check(source.at(local.engineRow(plan)) == plan.time(), "Wrong FF engine or delay");
            for (auto v : source) check(v >= low && v <= high, "Engine timer outside range");
        }
        std::map<fs::path, Bytes> files;
        std::map<fs::path, fs::file_time_type> stamps;
        size_t total = 0;
        for (auto &item : fs::directory_iterator(dir)) {
            auto path = item.path();
            auto n = path.filename();
            check(files.size() < 160 && fs::is_regular_file(item.symlink_status()) &&
                      (path.extension() == ".ini" || path.extension() == ".txt"),
                  "Unexpected file in CLCHECK");
            auto size = fs::file_size(path);
            check(size <= 16 * 1024 * 1024 && (total += size) <= 40 * 1024 * 1024, "FF situation too large");
            stamps[path] = fs::last_write_time(path);
            Bytes data(size_t(size), '\0');
            std::ifstream stream(path, std::ios::binary);
            check(stream.good() && stream.read(data.data(), std::streamsize(size)) &&
                      stream.peek() == std::char_traits<char>::eof(),
                  "FF is saving. Try again");
            if (path.extension() == ".ini")
                data = local.replace(data, source, n == "failures.state.ini");
            files.emplace(n, std::move(data));
        }
        check(files.count("mcp.state.ini") && files.count("afds.state.ini") &&
                  files.count("failures.state.ini") && files.count("engines.state.ini"),
              "Incomplete CLCHECK situation");
        auto result = parse(files.at("failures.state.ini"));
        check(result.times == source && result.layout == expected, "FF timer verification failed");
        for (auto &it : stamps)
            check(fs::last_write_time(it.first) == it.second, "FF save changed. Try again");
        check(fs::create_directory(target), "Cannot create a new FF training copy");
        try {
            for (auto &it : files) {
                std::ofstream stream(target / it.first, std::ios::binary);
                stream.write(it.second.data(), std::streamsize(it.second.size()));
                stream.close();
                check(stream.good(), "Could not save FF training copy");
            }
            check(parse(FFCheck::readSaved(target / "failures.state.ini")).times == source,
                  "Verify FF training copy");
        } catch (...) {
            std::error_code ec;
            for (auto &it : files)
                fs::remove(target / it.first, ec);
            fs::remove(target, ec);
            throw;
        }
    }
};
// At most one bounded chunk per flight frame. Receipt never performs file I/O.
struct TimerShare {
    EnginePlan plan;
    Bytes layout;
    FFTimers::Times times;
    size_t index = 0, total = 0;
    double started = -100;
    string comparison;
    bool ready(double t) const { return total && times.size() == total && t >= started && t - started < 90; }
    void offer(const FFTimers &list, double t, EnginePlan proposal = {}) {
        check(proposal.valid(), "Check FF exercise");
        if (proposal.active())
            check(list.times.at(list.engineRow(proposal)) == proposal.time(), "Invalid engine exercise timing");
        check(t - started >= 3 && list.layout.size() == 32 && !list.times.empty() &&
                  list.times.size() <= FFCheck::maximum,
              "Check FF timers or wait 3 seconds");
        plan = proposal;
        comparison.clear();
        layout = list.layout;
        times = list.times;
        index = 0;
        total = times.size();
        started = t;
    }
    Bytes next(double t) {
        if (!ready(t) || index >= total)
            return {};
        Writer w;
        w.u8(8);
        w.u8(plan.event);
        w.u8(plan.minutes);
        w.b += layout;
        w.u16(uint16_t(total));
        w.u16(uint16_t(index));
        size_t end = std::min(total, index + 320);
        while (index < end)
            w.put(times[index++]);
        return w.b;
    }
    void accept(Reader &r, double t, bool eligible = true) {
        EnginePlan proposed{uint8_t(r.u8()), uint8_t(r.u8())};
        check(proposed.valid(), "Unknown engine exercise");
        auto key = r.bytes(32);
        auto n = r.u16(), pos = r.u16();
        check(n > 0 && n <= FFCheck::maximum && pos < n && pos % 320 == 0, "Invalid timer offset");
        if (eligible && pos == 0) {
            check(t - started >= 1, "FF timer rate exceeded");
            plan = proposed;
            layout = key;
            started = t;
            times.clear();
            total = n;
            comparison.clear();
        }
        // Cancellation can race chunks already on the wire. Validate the
        // entire record even when no part of this offer may be retained.
        const bool keep = eligible && plan == proposed && key == layout && total == n && pos == times.size() &&
                          t - started <= 3;
        if (!keep) {
            plan = {};
            times.clear();
            total = 0;
            comparison.clear();
        }
        for (size_t i = pos; i < std::min(size_t(pos) + 320, size_t(n)); ++i) {
            auto v = r.take<uint64_t>();
            check(v >= FFTimers::low && v <= FFTimers::high, "Invalid peer FF timer");
            if (keep)
                times.push_back(v);
        }
        r.end();
    }
};
} // namespace crew
