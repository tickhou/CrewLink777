#pragma once
#include "ff_state_fields.hpp"
#include <set>
#include <memory>
#include <string_view>
#if defined(__APPLE__)
#include <stdio.h>
#endif

namespace crew {
// Only the first officer's explicit Save may publish a new situation. No peer
// file names, directories, generic settings or arbitrary INIs enter this codec.
struct FFCheckpoint {
    using Files = FFStateFields::Files;
    using Path = std::filesystem::path;
    using Stamp = std::filesystem::file_time_type;
    enum Scope : uint8_t { Fmc = 1, Systems = 2, Both = 3, Faults = 4 };
    static FFStateFields::Mode fieldMode(unsigned scope) {
        return scope == Faults ? FFStateFields::Mode::Faults : FFStateFields::Mode::Systems;
    }
    static constexpr size_t maxPayload = 2 * 1024 * 1024;
    static constexpr const char *target = "CLCREW";
    struct Summary {
        unsigned scope = 0;
        Bytes reviewedSource;
        size_t changes = 0;
        size_t faults = 0, active = 0, modules = 0, values = 0;
        size_t aliases = 0, cleared = 0;
        size_t changedValues = 0, changedTimers = 0;
        bool fmcDiffers = false, afdsDiffers = false;
        bool differs() const {
            return fmcDiffers || afdsDiffers || changedValues || changedTimers || changes;
        }
        string label() const {
            if (scope == Faults)
                return "Faults only  /  " + std::to_string(faults) + " codes  /  " +
                       std::to_string(active) + " nonzero  /  " + std::to_string(cleared) + " cleared";
            string out;
            if (scope & Fmc)
                out = fmcDiffers ? "FMC differs" : "FMC matches";
            if (scope & Systems) {
                if (!out.empty())
                    out += "   /   ";
                out += afdsDiffers ? "AFDS differs" : "AFDS matches";
                out += "   /   " + std::to_string(active) + " nonzero fault codes";
            }
            return out;
        }
    };
    struct Input {
        Path folder;
        Files files;
        std::map<string, std::pair<Stamp, uintmax_t>> stamps;
        void verify() const {
            namespace fs = std::filesystem;
            check(fs::is_directory(fs::symlink_status(folder)), "CLCHECK is unavailable");
            for (const auto &entry : stamps) {
                const auto path = folder / entry.first;
                check(fs::is_regular_file(fs::symlink_status(path)) &&
                          fs::last_write_time(path) == entry.second.first &&
                          fs::file_size(path) == entry.second.second,
                      "CLCHECK changed. Save again");
            }
        }
    };
    // Temporary output stays outside the model's list of situations. The
    // flight loop commits it only if the original session is still eligible.
    struct Pending {
        Path temporary, destination;
        std::vector<Path> written;
        Pending() = default;
        Pending(const Pending &) = delete;
        Pending &operator=(const Pending &) = delete;
        ~Pending() {
            if (temporary.empty())
                return;
            std::error_code ec;
            for (const auto &file : written)
                std::filesystem::remove(file, ec);
            std::filesystem::remove(temporary, ec);
        }
        void publish() {
            check(!temporary.empty() &&
                      !std::filesystem::exists(std::filesystem::symlink_status(destination)),
                  "CLCREW already exists. Keep or rename it first");
#ifdef _WIN32
            bool ok = MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
#elif defined(__APPLE__)
            bool ok = renamex_np(temporary.c_str(), destination.c_str(), RENAME_EXCL) == 0;
#else
            bool ok = false;
#endif
            check(ok, "Cannot publish CLCREW. Check access or name conflict");
            temporary.clear();
        }
    };
    static Bytes canonical(const Bytes &raw) {
        Bytes out;
        out.reserve(raw.size());
        for (size_t i = 0; i < raw.size(); ++i) {
            if (raw[i] == '\r') {
                check(i + 1 < raw.size() && raw[i + 1] == '\n', "Unexpected FF line endings");
                continue;
            }
            out += raw[i];
        }
        return out;
    }
    static Bytes localLines(const Bytes &src, const Bytes &example) {
        if (example.find("\r\n") == string::npos)
            return src;
        Bytes adjusted;
        for (char c : src) {
            if (c == '\n')
                adjusted += '\r';
            adjusted += c;
        }
        return adjusted;
    }
    // Preserve the local comment header. Only numbered layout sections, never
    // arbitrary text values, are allowed in the small companion files.
    static Bytes layout(const Bytes &raw, bool fmc) {
        auto body = canonical(raw);
        check(body.size() <= 8192, "Unknown FF layout");
        auto start = body.find("version=0\n");
        check(start != string::npos && start < 256, "Unknown FF situation version");
        body.erase(0, start);
        std::istringstream stream(body.substr(10));
        string line;
        size_t n = 0;
        bool left = false, right = false;
        while (std::getline(stream, line)) {
            if (line.empty())
                continue;
            check(++n <= 160 && line.size() >= 3 && line.size() <= 96 && line.front() == '[' &&
                      line.back() == ']' && line[1] >= '0' && line[1] <= '9' &&
                      line.substr(1, line.size() - 2)
                              .find_first_not_of(
                                  "0123456789_/ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") ==
                          string::npos,
                  "Unsupported FF section layout");
            if (line == "[15_Fmc_Left]")
                left = true;
            if (line == "[16_Fmc_Right]")
                right = true;
        }
        check(fmc ? left && right : n == 3 && body.find("[1/0]") != string::npos, "Missing FF sections");
        return body;
    }
    // Inspect the bounded text envelope without deserializing FF objects.
    // A successful shape check cannot establish the meaning of FF internals.
    static std::set<string> validateArchive(const Bytes &b, bool fmc) {
        const string header = fmc ? "22 serialization::archive 19 0 1 " : "22 serialization::archive 19 0 0 ";
        check(b.size() >= (fmc ? 1024u : 256u) && b.size() <= (fmc ? 1536u : 128u) * 1024 &&
                  b.rfind(header, 0) == 0 && b.back() == '\n',
              "Incomplete or unknown FF archive");
        static constexpr std::string_view chars =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_+-.():? ";
        const std::string_view data(b);
        std::set<string> types;
        size_t first = 0, row = 0;
        while (first < data.size()) {
            auto last = data.find('\n', first);
            auto line = data.substr(first, last - first);
            check(!line.empty() && line.find_first_not_of(chars) == std::string_view::npos,
                  "Unsupported characters in FF archive");
            if (row) {
                check(fmc && row < 65536 && line.substr(0, line.find(' ')) == std::to_string(row - 1),
                      "Invalid FF record order");
            }
            ++row;
            for (size_t i = first ? 0 : header.size(); i < line.size();) {
                auto next = line.find(' ', i);
                auto word = line.substr(i, next - i);
                check(word.size() <= 96, "Unexpected FF record length");
                if (word.find(':') != std::string_view::npos) {
                    check(fmc && word.find("stsff::navigation::") == 0 && types.size() < 160,
                          "Unknown FF object type");
                    types.emplace(word);
                } else if (!fmc)
                    check(word.find_first_not_of("0123456789+-.eE") == std::string_view::npos,
                          "Expected numeric AFDS state");
                if (next == std::string_view::npos)
                    break;
                i = next + 1;
            }
            first = last + 1;
        }
        check(fmc ? row >= 2 && !types.empty() : row == 1, "Incomplete FF state records");
        return types;
    }
    static const Bytes &required(const Files &files, const string &name) {
        auto it = files.find(name);
        check(it != files.end() && !it->second.empty(), "Incomplete CLCHECK. Save again in FF");
        return it->second;
    }
    static Bytes signature(const Identity &plane, const Files &files) {
        plane.validate();
        check(plane.ff(), "FF777 required");
        Writer w;
        w.str(plane.model);
        w.str(plane.version);
        w.u8(uint8_t(plane.xp));
        for (auto name : {"!engine_type.txt", "!aux_tank.txt"}) {
            auto v = canonical(required(files, name));
            check(v.size() <= 64, "Unknown FF equipment");
            if (v.back() == '\n')
                v.pop_back();
            w.str(v);
        }
        return fingerprint(w.b);
    }
    static void add(Writer &w, const Bytes &v) {
        check(!v.empty() && v.size() <= maxPayload && w.b.size() + 4 + v.size() <= maxPayload,
              "FF state too large. Try a single group");
        w.u32(uint32_t(v.size()));
        w.b += v;
    }
    static Bytes encode(const Files &files, const Identity &plane, unsigned scope) {
        check(scope >= Fmc && scope <= Faults, "Select FF state to share");
        check(scope != Faults || plane.xp == 12, "FF faults only requires XP12");
        Writer w;
        w.u8(uint8_t(scope));
        w.b += signature(plane, files);
        for (unsigned group : {Fmc, Systems}) {
            if (!(scope & group))
                continue;
            const string base = group == Fmc ? "BoeingFmc" : "afds";
            add(w, layout(required(files, base + ".state.ini"), group == Fmc));
            auto archive = canonical(required(files, base + "_cpp.txt"));
            validateArchive(archive, group == Fmc);
            add(w, archive);
        }
        if (scope & (Systems | Faults))
            add(w, FFStateFields::encode(files, fieldMode(scope)));
        return w.b;
    }
    static Summary applyToCopy(Files &copy, const Identity &plane, const Bytes &payload) {
        check(payload.size() <= maxPayload, "FF state too large");
        Reader r{payload};
        Summary summary;
        summary.scope = r.u8();
        check(summary.scope != Faults || plane.xp == 12, "FF faults only requires XP12");
        check(summary.scope >= Fmc && summary.scope <= Faults && r.bytes(32) == signature(plane, copy),
              "Match XP, FF, engine and auxiliary tanks");
        for (unsigned group : {Fmc, Systems}) {
            if (!(summary.scope & group))
                continue;
            const string base = group == Fmc ? "BoeingFmc" : "afds";
            const auto ini = base + ".state.ini", cpp = base + "_cpp.txt";
            auto layoutIn = r.bytes(r.u32()), archiveIn = r.bytes(r.u32());
            const auto &local = required(copy, ini);
            const auto &archive = required(copy, cpp);
            const auto localLayout = layout(local, group == Fmc);
            const auto localArchive = canonical(archive);
            check(layout(layoutIn, group == Fmc) == layoutIn &&
                      validateArchive(archiveIn, group == Fmc) ==
                          validateArchive(localArchive, group == Fmc),
                  "FF archive types differ. Match builds and navdata");
            // Only compare the saved sections, ignoring local comments and line endings.
            auto &differs = group == Fmc ? summary.fmcDiffers : summary.afdsDiffers;
            differs = localLayout != layoutIn || localArchive != archiveIn;
            auto prefix = local.substr(0, local.find("version=0"));
            copy.at(ini) = prefix + localLines(layoutIn, local);
            copy.at(cpp) = localLines(archiveIn, archive);
        }
        if (summary.scope & (Systems | Faults)) {
            auto fields = r.bytes(r.u32());
            auto before = FFCheck::comparable(required(copy, "failures.state.ini"));
            r.end();
            const auto stats = FFStateFields::apply(copy, fields, fieldMode(summary.scope));
            auto after = FFCheck::comparable(required(copy, "failures.state.ini"));
            check(before.id == after.id && before.states.size() == after.states.size(),
                  "FF fault list changed");
            for (size_t i = 0; i < before.states.size(); ++i) {
                summary.changes += before.states[i] != after.states[i];
                summary.cleared += before.states[i] && !after.states[i];
            }
            summary.aliases = stats.aliases;
            summary.changedTimers = stats.changedTimers;
            summary.changedValues = stats.changedValues;
            summary.faults = stats.failures;
            summary.active = stats.active;
            summary.values = stats.values;
            summary.modules = stats.modules;
        }
        r.end();
        check(encode(copy, plane, summary.scope) == payload, "FF copy verification failed");
        return summary;
    }
    static std::set<string> selection(unsigned scope) {
        check(scope >= Fmc && scope <= Faults, "Invalid FF state group");
        std::set<string> selected{"!engine_type.txt", "!aux_tank.txt"};
        if (scope & Fmc)
            selected.insert({"BoeingFmc.state.ini", "BoeingFmc_cpp.txt"});
        if (scope & Systems)
            selected.insert({"afds.state.ini", "afds_cpp.txt"});
        if (scope & (Systems | Faults))
            for (auto &n : FFStateFields::names(fieldMode(scope)))
                selected.insert(n);
        return selected;
    }
    static Bytes revision(const Input &source, unsigned scope) {
        Writer w;
        for (const auto &name : selection(scope))
            w.b += fingerprint(required(source.files, name));
        return fingerprint(w.b);
    }
    static Input read(const Path &root, const Identity &plane, unsigned scope, bool forCopy) {
        namespace fs = std::filesystem;
        using namespace std::chrono;
        Input in;
        in.folder = FFTimers::folder(root, plane);
        const auto selected = selection(scope);
        size_t total = 0, count = 0;
        for (auto &entry : fs::directory_iterator(in.folder)) {
            const auto p = entry.path();
            const auto name = p.filename().u8string();
            if (name == ".DS_Store" && fs::is_regular_file(entry.symlink_status()))
                continue;
            check(++count <= 160 && fs::is_regular_file(entry.symlink_status()) &&
                      (p.extension() == ".ini" || p.extension() == ".txt") &&
                      name.find_first_not_of(
                          "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!.-_ ") ==
                          string::npos,
                  "Unexpected CLCHECK file");
            if (!forCopy && !selected.count(name))
                continue;
            auto stamp = fs::last_write_time(p);
            auto size = fs::file_size(p);
            if (selected.count(name) && name.front() != '!') {
                auto age = fs::file_time_type::clock::now() - stamp;
                check(age >= -seconds(10) && age <= minutes(5), "Save a fresh CLCHECK in FF Situations");
            }
            check(size <= 16 * 1024 * 1024 && (total += size) <= 40 * 1024 * 1024,
                  "CLCHECK exceeds size limits");
            in.stamps.emplace(name, std::make_pair(stamp, size));
            Bytes b(size_t(size), '\0');
            std::ifstream stream(p, std::ios::binary);
            check(stream.good() && stream.read(b.data(), std::streamsize(b.size())) &&
                      stream.peek() == std::char_traits<char>::eof(),
                  "FF is saving. Try again");
            in.files.emplace(name, std::move(b));
        }
        for (const auto &name : selected)
            required(in.files, name);
        in.verify();
        return in;
    }
    static Bytes capture(const Path &root, const Identity &plane, unsigned scope) {
        auto input = read(root, plane, scope, false);
        return encode(input.files, plane, scope);
    }
    static Summary review(const Path &root, const Identity &plane, const Bytes &payload) {
        check(!payload.empty(), "Missing FF checkpoint");
        auto in = read(root, plane, uint8_t(payload[0]), false);
        auto prior = revision(in, uint8_t(payload[0]));
        auto info = applyToCopy(in.files, plane, payload);
        info.reviewedSource = std::move(prior);
        return info;
    }
    static std::unique_ptr<Pending> stage(const Path &root, const Identity &plane, const Bytes &payload,
                                          const Bytes &reviewedSource) {
        namespace fs = std::filesystem;
        check(!payload.empty(), "Missing FF checkpoint");
        auto in = read(root, plane, uint8_t(payload[0]), true);
        check(reviewedSource == revision(in, uint8_t(payload[0])), "CLCHECK changed. Review again");
        auto work = std::make_unique<Pending>();
        work->destination = in.folder.parent_path() / target;
        check(!fs::exists(fs::symlink_status(work->destination)), "CLCREW exists. Keep or rename it first");
        for (auto name : {"BoeingFmc_cpp.txt", "afds_cpp.txt", "failures.state.ini", "mcp.state.ini",
                          "engines.state.ini", "electrical.state.ini"})
            required(in.files, name);
        applyToCopy(in.files, plane, payload);
        const auto temp = in.folder.parent_path().parent_path() / (".crewlink-" + newCode());
        check(fs::create_directory(temp), "Cannot create a temporary FF situation");
        work->temporary = temp;
        for (const auto &it : in.files) {
            auto out = temp / it.first;
            work->written.push_back(out);
            std::ofstream file(out, std::ios::binary);
            file.write(it.second.data(), std::streamsize(it.second.size()));
            file.close();
            check(file.good(), "Could not write CLCREW");
            std::ifstream readback(out, std::ios::binary);
            Bytes b(it.second.size(), '\0');
            check(readback.good() && readback.read(b.data(), std::streamsize(b.size())) &&
                      readback.peek() == std::char_traits<char>::eof() && b == it.second,
                  "CLCREW disk verification failed");
        }
        in.verify();
        return work;
    }
};
} // namespace crew
