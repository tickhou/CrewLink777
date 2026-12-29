#pragma once
#include "link.hpp"

namespace crew {

// Read-only observations. X-Plane's stock FMS can be empty or completely
// independent of the FF route. Never use it to authorise a CDU command.
struct FmcLive {
    static constexpr unsigned maxPages = 99, maxAge = 120, maxEntries = 100;
    struct Series {
        // RTE or LEGS x inactive, ACT or MOD x route 1 or 2. One per CDU.
        uint8_t kind = 0, total = 0, seen = 0, age = 0;
        uint32_t indices = 0;
        uint64_t content = 0;
        uint32_t limits = 0;
        bool legs() const { return kind > 6; }
        string label() const {
            if (!kind)
                return {};
            const char *phase[] = {"", "ACT ", "MOD "};
            return string(phase[((kind - 1) % 6) / 2]) + (kind % 2 ? "RTE1" : "RTE2") +
                   (legs() ? " LEGS " : " ");
        }
        string difference(const Series &p) const {
            if (!kind || kind != p.kind)
                return {};
            if (total != p.total)
                return "page count";
            // A different subset is not evidence that the routes differ.
            if (seen != p.seen || indices != p.indices)
                return {};
            if (content != p.content)
                return legs() ? "fixes" : "segments";
            if (limits && p.limits && limits != p.limits)
                return "limits";
            return {};
        }
    };
    struct Native {
        uint16_t count = 0, to = 0; // One-based TO index. Zero means unknown.
        uint64_t route = 0, altitudes = 0;
    };
    std::array<Series, 3> cdu{};
    Native xp;
    static constexpr unsigned wireSize = 80;
    void write(Writer &w) const {
        for (auto &s : cdu) {
            w.u8(s.kind);
            w.u8(s.total);
            w.u8(s.seen);
            w.u8(s.age);
            w.u32(s.indices);
            w.put(s.content);
            w.u32(s.limits);
        }
        w.u16(xp.count);
        w.u16(xp.to);
        w.put(xp.route);
        w.put(xp.altitudes);
    }
    void read(Reader &r) {
        for (auto &s : cdu) {
            s.kind = uint8_t(r.u8());
            s.total = uint8_t(r.u8());
            s.seen = uint8_t(r.u8());
            s.age = uint8_t(r.u8());
            s.indices = r.u32();
            s.content = r.take<uint64_t>();
            s.limits = r.u32();
            check(s.kind ? s.kind <= 12 && s.total <= maxPages && s.seen && s.seen <= s.total &&
                               s.age <= maxAge && s.indices && s.content && (s.legs() || !s.limits)
                         : !s.total && !s.seen && !s.age && !s.indices && !s.content && !s.limits,
                  "Invalid FF page coverage");
        }
        xp.count = uint16_t(r.u16());
        xp.to = uint16_t(r.u16());
        xp.route = r.take<uint64_t>();
        xp.altitudes = r.take<uint64_t>();
        check(xp.count <= maxEntries && xp.to <= xp.count &&
                  (xp.count ? xp.route && xp.altitudes : !xp.route && !xp.altitudes),
              "Invalid XP FMS summary");
    }
    string diff(const FmcLive &p) const {
        for (unsigned i = 0; i < cdu.size(); ++i) {
            auto issue = cdu[i].difference(p.cdu[i]);
            if (!issue.empty())
                return string("CDU ") + "LRC"[i] + " " + cdu[i].label() + issue;
        }
        return {};
    }
    string ffStatus(const FmcLive &p, unsigned unit) const {
        if (unit >= cdu.size() || !cdu[unit].kind)
            return "View numbered RTE or LEGS";
        auto &a = cdu[unit], &b = p.cdu[unit];
        string text = a.label() + std::to_string(a.seen) + "/" + std::to_string(a.total);
        if (!b.kind)
            return text + " seen / peer pending";
        if (a.kind != b.kind)
            return text + " / other series";
        auto issue = a.difference(b);
        if (!issue.empty())
            return text + " / check " + issue;
        if (a.seen != b.seen || a.indices != b.indices)
            return text + " / review same pages";
        if (!a.legs())
            text += " fields agree";
        else
            text += a.limits && b.limits ? " fixes+limits agree" : " fixes agree";
        return text + " / " + std::to_string(std::max(a.age, b.age)) + "s";
    }
    string xpStatus(const FmcLive &p) const {
        if (!xp.count || !p.xp.count)
            return "XP FMS / no paired plan";
        if (xp.count != p.xp.count)
            return "XP FMS / waypoint counts differ";
        auto text = "XP FMS / " + std::to_string(xp.count);
        if (xp.route != p.xp.route)
            return text + " / waypoints differ";
        if (xp.altitudes != p.xp.altitudes)
            return text + " / altitudes differ";
        if (!xp.to || !p.xp.to)
            return text + " entries agree / TO unknown";
        if (xp.to != p.xp.to)
            return text + " / TO index differs";
        return text + " entries agree / TO " + std::to_string(xp.to);
    }
};

struct FmcMonitor {
    // The existing authenticated channel carries only summaries, never native
    // identifiers, coordinates, altitude values or the FF display text.
    template <typename T> static T hash(const Bytes &bytes) {
        T value = 0;
        crypto_blake2b(reinterpret_cast<uint8_t *>(&value), sizeof value, octets(bytes), bytes.size());
        return value ? value : 1;
    }
    struct Page {
        uint32_t content = 0, limits = 0;
        double at = 0;
    };
    struct Collection {
        FmcLive::Series summary;
        std::array<Page, FmcLive::maxPages + 1> pages{};
        Page pending;
        unsigned pendingIndex = 0;
        bool dirty = false, suspended = false;
        double last = 0;
        void interrupted(double t) {
            // A title can refresh before the rows. Hide the result during
            // this gap but tolerate a brief redraw between successive pages.
            if (t < last || t - last > .5)
                *this = {};
            else {
                pendingIndex = 0;
                suspended = true;
            }
        }
        void observe(unsigned kind, unsigned index, unsigned total, uint32_t value, uint32_t limits,
                     double t) {
            if (summary.kind != kind || summary.total != total || t < last || t - last > (suspended ? .5 : 10))
                *this = {};
            auto &page = pages[index];
            bool changed = page.content && (page.content != value || page.limits != limits);
            last = t;
            summary.kind = uint8_t(kind);
            summary.total = uint8_t(total);
            if (pendingIndex != index || pending.content != value || pending.limits != limits) {
                pendingIndex = index;
                pending = {value, limits, t};
                suspended |= changed;
            } else if (t - pending.at >= .05) {
                if (changed)
                    pages = {}; // A confirmed route edit invalidates the other pages in this review.
                suspended = false;
                dirty |= !page.content;
                page = {value, limits, t};
            }
        }
        FmcLive::Series sample(double t) {
            if (!summary.kind)
                return {};
            if (t < last || t - last > (suspended ? .5 : 10)) {
                *this = {};
                return {};
            }
            if (suspended)
                return {};
            double oldest = t;
            for (unsigned i = 1; i <= summary.total; ++i) {
                auto &entry = pages[i];
                if (!entry.content)
                    continue;
                if (t - entry.at >= FmcLive::maxAge) {
                    entry = {};
                    dirty = true;
                } else
                    oldest = std::min(oldest, entry.at);
            }
            if (dirty) {
                Writer indices, content, constraints;
                bool haveLimits = summary.legs();
                for (unsigned i = 1; i <= summary.total; ++i) {
                    auto &entry = pages[i];
                    if (!entry.content)
                        continue;
                    indices.u8(uint8_t(i));
                    content.u8(uint8_t(i));
                    content.u32(entry.content);
                    constraints.u32(entry.limits);
                    haveLimits &= entry.limits != 0;
                }
                summary.seen = uint8_t(indices.b.size());
                summary.indices = hash<uint32_t>(indices.b);
                summary.content = hash<uint64_t>(content.b);
                summary.limits = haveLimits ? hash<uint32_t>(constraints.b) : 0;
                dirty = false;
            }
            summary.age = uint8_t(t - oldest);
            return summary.seen ? summary : FmcLive::Series{};
        }
    };
    std::array<Collection, 3> units{};
    void resetPages() { units = {}; }

    // Parse only explicit numbered FF RTE / LEGS titles, never guess which
    // route a bare "LEGS" page belongs to. Use CduCheck's stable fields.
    void observe(unsigned unit, double t, const char *screen, int h, int w, uint32_t fixes, uint32_t fields) {
        if (unit >= units.size())
            return;
        auto &series = units[unit];
        if (!std::isfinite(t) || !screen || h != 14 || w != 24) {
            series = {};
            return;
        }
        string title;
        for (int i = 0; i < w; ++i) {
            char c = screen[i];
            if (c && c != ' ')
                title += c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
        }
        unsigned phase = title.rfind("ACT", 0) == 0 ? 1 : title.rfind("MOD", 0) == 0 ? 2 : 0;
        if (phase)
            title.erase(0, 3);
        if (title.empty()) {
            series.interrupted(t);
            return;
        }
        if (title.size() < 4 || title.compare(0, 3, "RTE") || (title[3] != '1' && title[3] != '2')) {
            series.pendingIndex = 0;
            return;
        }
        bool legs = title.compare(4, 4, "LEGS") == 0;
        unsigned kind = (legs ? 6u : 0u) + 2 * phase + unsigned(title[3] - '0');
        size_t pos = legs ? 8 : 4;
        auto number = [&] {
            unsigned value = 0;
            while (pos < title.size() && title[pos] >= '0' && title[pos] <= '9') {
                value = 10 * value + unsigned(title[pos++] - '0');
                if (value > FmcLive::maxPages)
                    return 0u;
            }
            return value;
        };
        unsigned index = number();
        if (!index || pos == title.size() || title[pos++] != '/') {
            series.pendingIndex = 0;
            return;
        }
        unsigned total = number();
        // Blank origin/destination boxes and an empty VIA/TO list have a
        // legitimate CduCheck digest but are not evidence of a loaded route.
        bool populated = legs ? fixes != 0 : std::any_of(screen + 48, screen + 72, [](char c) {
            return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        });
        if (pos != title.size() || index > total || !populated || (!legs && (fields >> 28) != 8)) {
            series.interrupted(t);
            return;
        }
        series.observe(kind, index, total, legs ? fixes : fields,
                       legs && (fields >> 28) == 4 ? fields : 0, t);
    }

    // Use only the original XPLMNavigation read functions shared by XP11/12.
    // The SDK documents 100 contiguous entries and an ID buffer of >=256.
    template <class Count, class Destination, class Info>
    static FmcLive::Native readNative(Count count, Destination destination, Info info) {
        int n = count();
        if (n <= 0 || n > int(FmcLive::maxEntries))
            return {};
        int to = destination();
        Writer route, altitudes;
        for (int i = 0; i < n; ++i) {
            char id[256]{};
            int type = 0, ref = -1, altitude = -999999;
            float lat = NAN, lon = NAN;
            info(i, &type, id, &ref, &altitude, &lat, &lon);
            // The SDK fills ref asynchronously and it is local to a simulator.
            auto end = std::find(id, id + sizeof id, '\0');
            if (end == id + sizeof id || (end == id && type != 2048) || type <= 0 || type > 4096 ||
                (type & (type - 1)) || !(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180) ||
                altitude < -2000 || altitude > 100000)
                return {};
            route.u16(uint16_t(type));
            route.str(string(id, end));
            route.u32(uint32_t(std::lround(double(lat) * 10000)));
            route.u32(uint32_t(std::lround(double(lon) * 10000)));
            altitudes.u32(uint32_t(altitude));
        }
        if (count() != n || destination() != to)
            return {};
        return {uint16_t(n), uint16_t(to >= 0 && to < n ? to + 1 : 0), hash<uint64_t>(route.b),
                hash<uint64_t>(altitudes.b)};
    }
    FmcLive::Native native;
    double scanned = -1;
    template <class Count, class Destination, class Info>
    FmcLive sample(double t, Count count, Destination destination, Info info) {
        FmcLive result;
        if (!std::isfinite(t)) {
            *this = {};
            return result;
        }
        if (scanned < 0 || t < scanned || t - scanned >= 1) {
            native = readNative(count, destination, info);
            scanned = t;
        }
        result.xp = native;
        for (unsigned i = 0; i < units.size(); ++i)
            result.cdu[i] = units[i].sample(t);
        return result;
    }
};
} // namespace crew
