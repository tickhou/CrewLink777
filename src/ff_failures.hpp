#pragma once
#include "identity.hpp"
#include <sstream>
#include <map>

namespace crew {
// Manual comparisons of user-saved FF snapshots. No screen parsing, arbitrary
// paths, reloads, writes to the aircraft, or simulated failures from a lamp.
struct FFCheck {
    enum Kind : uint8_t { Snapshot = 5, Scenario = 6, SavedFmc = 15 };
    static constexpr size_t maximum = 2048;
    Bytes id, states;
    std::vector<string> names;
    static unsigned natural(const string &v, unsigned maximum) {
        check(!v.empty() && v.size() <= 6, "Unrecognized FF failure ID");
        unsigned n = 0;
        for (char c : v) {
            check(c >= '0' && c <= '9', "Unrecognized FF failure ID");
            n = n * 10 + unsigned(c - '0');
            check(n <= maximum, "Unsupported FF failure list");
        }
        return n;
    }
    static FFCheck parseSnapshot(const Bytes &data) {
        check(!data.empty() && data.size() <= 2 * 1024 * 1024, "Invalid FF failure file");
        FFCheck result;
        Writer labels;
        std::istringstream input(data);
        string line, title;
        bool row = false, haveState = false;
        unsigned state = 0;
        auto close = [&] {
            if (!row)
                return;
            check(haveState && !title.empty() && title.size() <= 160, "Incomplete FF failure record");
            result.names.push_back(title);
            labels.str(title);
            result.states.push_back(char(state));
            haveState = row = false;
            title.clear();
        };
        while (std::getline(input, line)) {
            check(line.size() < 2048 && line.find('\0') == string::npos, "Bad FF failure data");
            while (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || line.front() == ';')
                continue;
            if (line.front() == '[') {
                close();
                if (line.rfind("[failList/", 0) == 0 && line.back() == ']' &&
                    line.find('/', 10) == string::npos) {
                    unsigned key = natural(line.substr(10, line.size() - 11), maximum);
                    check(key == result.names.size() + 1, "Different FF failure ordering");
                    row = true;
                }
            } else if (row && line.rfind("info>str=", 0) == 0) {
                check(title.empty(), "Duplicate FF label");
                title = line.substr(9);
                check(title.find_first_of("\t\r\n") == string::npos, "Unsupported FF label");
            } else if (row && line.rfind("state>num=", 0) == 0) {
                auto value = line.substr(10);
                auto point = value.find('.');
                check(!haveState && (point == string::npos ||
                                     (point + 1 < value.size() &&
                                      value.find_first_not_of('0', point + 1) == string::npos)),
                      "Unrecognized FF failure state");
                state = natural(value.substr(0, point), 255);
                haveState = true;
            }
        }
        close();
        check(!result.states.empty(), "FF failure list missing");
        result.id = fingerprint(labels.b);
        return result;
    }
    static Bytes readSaved(const std::filesystem::path &p, bool current = false) {
        namespace fs = std::filesystem;
        check(fs::is_regular_file(fs::symlink_status(p)), "Save the FF file first");
        auto before = fs::last_write_time(p);
        if (current) {
            auto age = fs::file_time_type::clock::now() - before;
            check(age >= -std::chrono::seconds(10) && age < std::chrono::minutes(5),
                  "Save a fresh CLCHECK situation");
        }
        auto bytes = fs::file_size(p);
        check(bytes <= 2 * 1024 * 1024, "FF file exceeds 2 MiB");
        Bytes raw(size_t(bytes), '\0');
        std::ifstream stream(p, std::ios::binary);
        check(stream.good() && stream.read(raw.data(), std::streamsize(raw.size())) &&
                  stream.peek() == std::char_traits<char>::eof() && fs::last_write_time(p) == before,
              "FF is still saving. Try again");
        return raw;
    }
    // FF can reorder uniquely named breakers when it writes a situation.
    // Leave raw parsing in native order for the timer and field adapters.
    // Duplicate labels must still occupy the same original slots.
    static FFCheck comparable(const Bytes &raw) {
        auto source = parseSnapshot(raw);
        std::map<string, std::vector<size_t>> indices;
        for (size_t i = 0; i < source.names.size(); ++i)
            indices[source.names[i]].push_back(i);
        FFCheck normalized;
        Writer labels;
        for (const auto &item : indices)
            for (auto i : item.second) {
                labels.str(item.first);
                if (item.second.size() > 1) {
                    labels.u8(0);
                    labels.u16(uint16_t(i));
                }
                normalized.names.push_back(item.first);
                normalized.states += source.states[i];
            }
        normalized.id = fingerprint(labels.b);
        return normalized;
    }
    static FFCheck snapshot(const std::filesystem::path &aircraft, const Identity &plane) {
        check(plane.ff(), "FF777 required");
        auto model = aircraft / "data" / "states" / ("xp" + std::to_string(plane.xp)) /
                     (plane.model == "B77W" ? "777-300ER" : "777-200ER");
        for (auto name : {"CLCHECK", "clcheck", "Clcheck"}) {
            auto folder = model / name;
            if (std::filesystem::is_directory(std::filesystem::symlink_status(folder)))
                return comparable(readSaved(folder / "failures.state.ini", true));
        }
        throw std::runtime_error("Save FF situation CLCHECK first");
    }
    static FFCheck scenarios(const std::filesystem::path &aircraft) {
        // Compare the saved definitions only. FF's processedScenario.txt
        // changes during play and cannot prove what is currently armed.
        Writer normalized;
        bool populated = false;
        for (auto name : {"createdFailureScenarios.txt", "savedScenarios.txt"}) {
            auto text = readSaved(aircraft / "data" / "scenarios" / name);
            std::istringstream data(text);
            string line, body;
            while (std::getline(data, line)) {
                while (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (line.empty() || line.front() == ';')
                    continue;
                if (line.find_first_not_of(" \t") == string::npos)
                    continue;
                if (line.find_first_not_of(" \t[]{}") != string::npos)
                    populated = true;
                body += line + '\n';
            }
            normalized.u32(uint32_t(body.size()));
            normalized.b += body;
        }
        check(populated, "Save a native FF failure scenario first");
        FFCheck result;
        result.id = fingerprint(normalized.b);
        return result;
    }
    bool ready() const { return id.size() == 32; }
    Bytes encode(Kind kind) const {
        check(ready() && states.size() <= maximum && ((kind != Snapshot) == states.empty()));
        Writer w;
        w.u8(kind);
        w.b += id;
        w.u16(uint16_t(states.size()));
        w.b += states;
        return w.b;
    }
    static FFCheck read(Reader &r, Kind kind) {
        FFCheck value;
        value.id = r.bytes(32);
        auto count = r.u16();
        check(count <= maximum && ((kind != Snapshot) == (count == 0)), "Invalid FF comparison");
        value.states = r.bytes(count);
        r.end();
        return value;
    }
};
struct FFReview {
    FFCheck local, peer;
    double sent = -100, received = -100;
    bool pending = false;
    void share(FFCheck value, double t) {
        check(t - sent >= 1, "Wait before another FF check");
        local = std::move(value);
        sent = t;
        pending = true;
    }
    void accept(Reader &r, FFCheck::Kind kind, double t) {
        check(t - received >= .15, "FF comparison rate exceeded");
        peer = FFCheck::read(r, kind);
        received = t;
    }
    bool fresh(double t) const {
        return local.ready() && peer.ready() && t >= sent && t >= received && t - sent < 90 &&
               t - received < 90;
    }
    string result(FFCheck::Kind kind, double t) const {
        if (kind == FFCheck::SavedFmc) {
            if (!fresh(t) || std::abs(sent - received) > 30)
                return "Both check fresh FMC saves within 30 s";
            return local.id == peer.id ? "Saved FMC and equipment agree" : "Check saved FMC or equipment";
        }
        bool snapshot = kind == FFCheck::Snapshot;
        if (!fresh(t))
            return snapshot ? "Both save CLCHECK and compare" : "Both compare saved scenarios";
        if (local.id != peer.id || local.states.size() != peer.states.size())
            return snapshot ? "FF failure lists differ" : "FF scenario files differ";
        if (!snapshot)
            return "Saved files match / check selected event";
        unsigned differences = 0;
        size_t first = 0;
        for (size_t i = 0; i < local.states.size(); ++i) {
            if (local.states[i] != peer.states[i]) {
                if (!differences)
                    first = i;
                ++differences;
            }
        }
        if (!differences)
            return std::to_string(local.states.size()) + " saved states match";
        return std::to_string(differences) + (differences == 1 ? " mismatch / " : " mismatches / ") +
               local.names.at(first);
    }
};
} // namespace crew
