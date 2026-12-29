#pragma once
#include "link.hpp"
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>
#include <set>
#include <cctype>

namespace crew {
namespace fs = std::filesystem;
// X-Plane 1100 airport-to-airport routes only. Never transmit path names,
// custom filenames or account data. Only local user gestures touch files.
struct Route {
    static constexpr size_t maxBytes = 96 * 1024;
    string text, id, from, to, cycle, digest;
    unsigned legs = 0;
    bool ready() const { return !digest.empty(); }
    string summary() const {
        return from + "-" + to + " / " + cycle + " / " + std::to_string(legs) + " fixes";
    }
    static bool token(const string &s, size_t max, bool simple = false) {
        return !s.empty() && s.size() <= max &&
               s.find_first_not_of(simple ? "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
                                          : "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+-.") == string::npos &&
               s.find("..") == string::npos;
    }
    static double number(const string &s, double limit) {
        check(s.size() <= 16 && s.find_first_not_of("0123456789+-.") == string::npos, "Invalid FMS number");
        std::istringstream in(s);
        in.imbue(std::locale::classic());
        double val = 0;
        check(bool(in >> val) && in.eof() && std::isfinite(val) && std::abs(val) <= limit,
              "Invalid FMS coordinate");
        return val;
    }
    static Route parse(const string &source) {
        check(!source.empty() && source.size() <= maxBytes, "Empty file or over 96 KiB");
        for (unsigned char c : source)
            check(c == '\r' || c == '\n' || c == '\t' || (c >= 32 && c <= 126), "Non-text FMS file");
        Route r;
        std::istringstream lines(source);
        std::set<string> fields;
        string line;
        unsigned index = 0, count = 0;
        while (std::getline(lines, line)) {
            check(line.size() <= 180, "Long FMS line");
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            check(line.find('\r') == string::npos, "Invalid FMS line break");
            std::istringstream words(line);
            words.imbue(std::locale::classic());
            std::vector<string> part;
            for (string word; words >> word;)
                part.push_back(word);
            if (part.empty())
                continue;
            auto &key = part.front();
            if (index == 0)
                check(part.size() == 1 && (key == "I" || key == "A"), "Choose an X-Plane .fms file");
            else if (index == 1)
                check(part.size() == 2 && key == "1100" && part[1] == "Version",
                      "Use X-Plane 11/12 FMS 1100");
            else if (!r.legs) {
                check(part.size() == 2 && fields.insert(key).second, "Invalid FMS header");
                auto &value = part[1];
                if (key == "CYCLE") {
                    check(index == 2 && value.size() == 4 &&
                              value.find_first_not_of("0123456789") == string::npos,
                          "Missing AIRAC");
                    r.cycle = value;
                } else if (key == "ADEP" || key == "ADES") {
                    check(value.size() == 4 && token(value, 4, true), "Invalid airport");
                    (key == "ADEP" ? r.from : r.to) = value;
                } else if (key == "NUMENR") {
                    check(!r.cycle.empty() && !r.from.empty() && !r.to.empty() && value.size() <= 3 &&
                              value.find_first_not_of("0123456789") == string::npos,
                          "Incomplete FMS file");
                    r.legs = unsigned(std::stoi(value));
                    check(r.legs >= 2 && r.legs <= 800, "FMS point count out of range");
                } else {
                    check((key == "DEPRWY" || key == "SID" || key == "SIDTRANS" || key == "DESRWY" ||
                           key == "STAR" || key == "STARTRANS" || key == "APP" || key == "APPTRANS") &&
                              token(value, 12, true),
                          "Unsupported FMS procedure");
                }
            } else {
                check(++count <= r.legs && part.size() == 6 &&
                          (key == "1" || key == "2" || key == "3" || key == "11" || key == "28") &&
                          token(part[1], 32) && token(part[2], 12, true),
                      "Invalid FMS waypoint");
                check(number(part[3], 65000) >= -2000, "Invalid FMS altitude");
                number(part[4], 90);
                number(part[5], 180);
                if (count == 1 || count == r.legs)
                    check(key == "1" && part[1] == (count == 1 ? r.from : r.to) &&
                              part[2] == (count == 1 ? "ADEP" : "ADES"),
                          "Mismatched FMS endpoints");
            }
            for (unsigned i = 0; i < part.size(); i++) {
                if (i)
                    r.text += ' ';
                r.text += part[i];
            }
            r.text += '\n';
            ++index;
        }
        check(r.legs && count == r.legs && r.text.size() <= maxBytes, "Truncated FMS file");
        r.digest.resize(32);
        crypto_blake2b(reinterpret_cast<uint8_t *>(r.digest.data()), 32, octets(r.text), r.text.size());
        r.id = "CL";
        for (int i = 0; i < 4; i++) {
            unsigned char b = uint8_t(r.digest[i]);
            r.id += "0123456789ABCDEF"[b >> 4];
            r.id += "0123456789ABCDEF"[b & 15];
        }
        return r;
    }
    static void safeFolder(const fs::path &dir) {
        check(fs::is_directory(fs::symlink_status(dir)) &&
                  fs::is_directory(fs::symlink_status(dir.parent_path())),
              "Check local Output/FMS plans folder");
    }
    static Route read(const fs::path &file) {
        check(fs::is_regular_file(fs::symlink_status(file)) && fs::file_size(file) <= maxBytes,
              "Invalid route file");
        std::ifstream input(file, std::ios::binary);
        check(bool(input), "Cannot open route");
        string source(maxBytes + 1, 0);
        input.read(source.data(), std::streamsize(source.size()));
        check(input.eof() && !input.bad(), "Cannot read route");
        source.resize(size_t(input.gcount()));
        return parse(source);
    }
    static Route latest(const fs::path &dir) {
        safeFolder(dir);
        fs::path chosen;
        auto time = fs::file_time_type::min();
        size_t scanned = 0;
        for (const auto &file : fs::directory_iterator(dir)) {
            check(++scanned <= 4096, "Too many FMS files");
            if (!fs::is_regular_file(file.symlink_status()))
                continue;
            auto name = file.path().filename().u8string();
            for (auto &c : name)
                if (c >= 'a' && c <= 'z')
                    c = char(c - 'a' + 'A');
            if (name.size() < 5 || name.substr(name.size() - 4) != ".FMS")
                continue;
            if (name.size() == 14 && name.rfind("CL", 0) == 0 &&
                name.substr(2, 8).find_first_not_of("0123456789ABCDEF") == string::npos)
                continue;
            auto stamp = file.last_write_time();
            if (stamp > time) {
                chosen = file.path();
                time = stamp;
            }
        }
        check(!chosen.empty(), "Export SimBrief .fms to Output/FMS plans");
        return read(chosen);
    }
    void save(const fs::path &dir) const {
        safeFolder(dir);
        check(ready() && id.size() == 10 && token(id, 10, true) && id == parse(text).id,
              "Invalid company route");
        auto file = dir / (id + ".fms");
        if (fs::exists(fs::symlink_status(file))) {
            check(read(file).text == text, "CO ROUTE file already exists with different data");
            return;
        }
        bool done = false;
#ifdef _WIN32
        HANDLE h =
            CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        check(h != INVALID_HANDLE_VALUE, "Cannot create new company route");
        DWORD n = 0;
        done = WriteFile(h, text.data(), DWORD(text.size()), &n, nullptr) && size_t(n) == text.size();
        done = CloseHandle(h) && done;
#else
        int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
        check(fd >= 0, "Cannot create new company route");
        done = ::write(fd, text.data(), text.size()) == ssize_t(text.size());
        done = (::close(fd) == 0) && done;
#endif
        check(done, "Incomplete .fms file. Check local storage");
    }
};
struct Transfer {
    static constexpr double interval = 4.;
    static constexpr double arrivalSlack = .5;
    Route plan;
    string buffer, notice;
    size_t sent = 0;
    unsigned total = 0;
    bool sending = false, ack = false, confirmed = false;
    double last = -10;
    void offer(Route route, double t, const fs::path &saveTo = {}) {
        check(route.ready() && !sending && t - last >= interval, "Wait before sharing another route");
        // Refuse a premature share before creating any local CO ROUTE file.
        // A failed save also leaves the previous offer intact.
        if (!saveTo.empty())
            route.save(saveTo);
        plan = std::move(route);
        sent = 0;
        sending = true;
        confirmed = false;
        last = t;
    }
    void accept(const fs::path &folder) {
        check(plan.ready() && !total, "No route waiting");
        plan.save(folder);
        ack = true;
        confirmed = true;
    }
    Bytes next(bool host) {
        Writer w;
        if (host && sending) {
            w.u8(3);
            w.u32(unsigned(plan.text.size()));
            w.u32(unsigned(sent));
            auto part = plan.text.substr(sent, 1024);
            w.b += part;
            sent += part.size();
            if (sent == plan.text.size())
                sending = false;
        } else if (!host && ack) {
            w.u8(4);
            w.b += plan.digest;
            ack = false;
        }
        return w.b;
    }
    void receive(unsigned kind, Reader &r, bool host, double t) {
        if (kind == 4) {
            check(host && plan.ready(), "Unexpected CO ROUTE acknowledgement");
            auto data = r.bytes(32);
            r.end();
            if (data == plan.digest && !confirmed) {
                confirmed = true;
                notice = "Both saved / CO ROUTE " + plan.id;
            }
            return;
        }
        check(!host && kind == 3, "Captain shares routes only");
        unsigned size = r.u32(), offset = r.u32();
        check(size > 0 && size <= Route::maxBytes && offset < size && offset == buffer.size(),
              "Invalid route size");
        if (!offset) {
            // Only arrival time is known here. Let a faster second delivery
            // borrow a bounded amount of time, without granting it every turn.
            const double next = last + interval;
            check(t + arrivalSlack >= next, "Route rate exceeded");
            total = size;
            plan = {};
            ack = confirmed = false;
            last = std::max(t, next);
        }
        check(size == total, "Route length changed");
        auto chunk = r.bytes(std::min(1024u, total - offset));
        r.end();
        buffer += chunk;
        if (buffer.size() == total) {
            plan = Route::parse(buffer);
            buffer.clear();
            total = 0;
            notice = plan.from + "-" + plan.to + " / Save shared route in menu";
        }
    }
};
} // namespace crew
