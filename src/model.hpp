#pragma once
#include "mcp.hpp"
#include "shared_systems.hpp"
#include "ff_controls.hpp"
#include "identity.hpp"
#include "load.hpp"
#include <cstdio>
#include <deque>
#include <functional>
namespace crew {
struct Pilot {
    int mode = -1;
    string call;
    void encode(Writer &w) const {
        w.u8(uint8_t(mode + 1));
        w.str(call);
    }
    static Pilot read(Reader &r) {
        Pilot p{int(r.u8()) - 1, r.str()};
        check(p.mode >= -1 && p.mode <= 2 && p.call.size() <= 12 &&
              p.call.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == string::npos);
        return p;
    }
    string display() const {
        if (mode < 0)
            return "NO XPILOT";
        if (!mode)
            return "OFFLINE";
        return (call.empty() ? "HIDDEN" : call) + (mode == 1 ? " PILOT" : " OBS");
    }
};
inline string networkWarning(const Pilot &c, const Pilot &f) {
    if (f.mode == 1)
        return "FO: disconnect xPilot and select Observer";
    if (c.mode == 2)
        return "CAPT: use Pilot mode in xPilot";
    if (c.mode == 1 && f.mode == 2) {
        if (c.call.empty() || f.call.empty())
            return "Pilot + Observer / verify callsigns in xPilot";
        if (f.call.size() != c.call.size() + 1 || f.call.compare(0, c.call.size(), c.call) != 0 ||
            f.call.back() < 'A' || f.call.back() > 'Z')
            return "FO: use CAPT callsign plus a letter";
        return "Pilot + Observer / check voice locally";
    }
    if (c.mode == 1)
        return c.call.empty() ? "FO: select Observer in xPilot" : "FO: Observer mode / e.g. " + c.call + "A";
    if (f.mode == 2)
        return "CAPT: connect xPilot in Pilot mode";
    return "xPilot: CAPT Pilot / FO Observer";
}
// FF uses separate animation channels for each column and its reflection.
// Preserve the native animation units instead of assuming a stick-to-angle scale.
inline constexpr const char *columnPaths[] = {"leftYokePitch",  "leftYokeRoll",  "leftYokePitchRef",
                                              "rightYokePitch", "rightYokeRoll", "rightYokePitchRef"};
struct Columns {
    std::array<float, 6> value{};
    uint8_t mask = 0;
    void write(Writer &w) const {
        w.u8(mask);
        for (unsigned i = 0; i < value.size(); i++)
            if (mask & (1u << i))
                w.f(value[i]);
    }
    static Columns read(Reader &r) {
        Columns c;
        c.mask = uint8_t(r.u8());
        check(c.mask < 64);
        for (unsigned i = 0; i < c.value.size(); i++)
            if (c.mask & (1u << i))
                c.value[i] = r.f(-180, 180);
        return c;
    }
};
// Discrepancy checks for systems that FF calculates locally.
inline constexpr const char *systemLamps[] = {"batteryOFF",
                                              "apuGenOFF",
                                              "leftGenOFF",
                                              "rightGenOFF",
                                              "leftBackupGenOFF",
                                              "rightBackupGenOFF",
                                              "airLeftPackOFF",
                                              "airRightPackOFF",
                                              "airLeftEngOFF",
                                              "airRightEngOFF",
                                              "airApuOFF",
                                              "leftEngFAULT",
                                              "rightEngFAULT",
                                              "leftElecFAULT",
                                              "rightElecFAULT",
                                              "autostartOFF",
                                              "fuelLeftPumpAftPRESS",
                                              "fuelRightPumpAftPRESS",
                                              "fuelLeftPumpFwdPRESS",
                                              "fuelRightPumpFwdPRESS",
                                              "fuelCenterPumpLeftPRESS",
                                              "fuelCenterPumpRightPRESS"};
// Compare only stable, visible data on the corresponding FF display.
struct CduCheck {
    uint8_t power = unknown;
    uint32_t title = 0, scratch = 0, fixes = 0, fields = 0;
    // The high nibble identifies the layout. Zero means unavailable.
    enum Layout : uint32_t {
        limits = 0x40000000u, routeData = 0x80000000u, perfData = 0xc0000000u,
        identData = 0x10000000u, terminalData = 0x20000000u, vnavData = 0x30000000u,
        takeoffData = 0x50000000u, fixData = 0x60000000u, holdData = 0x70000000u,
        thrustData = 0x90000000u, approachData = 0xa0000000u
    };
    using Sizes = std::array<int, 14 * 24>;
    // Local snapshot only. Send the selected prompt with the physical key,
    // never the screen text. Slot order is L1..L6, R1..R6.
    std::array<uint32_t, 12> uplink{};
    bool execReadable = false;
    // Same CDU, same LEGS page only. 0 = unavailable, 1..5 = highlighted
    // identifier row, 6 = readable but none in magenta on this page.
    uint8_t magenta = 0;
    static string clean(const char *p, int length) {
        string value;
        for (int i = 0; i < length; i++) {
            char ch = p[i];
            if (ch >= 'a' && ch <= 'z')
                ch = char(ch - 'a' + 'A');
            if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))
                value += ch;
        }
        return value;
    }
    void digest(Layout kind, const string &list) {
        if (!list.empty())
            fields = kind | (checksum(list.data(), int(list.size())) & 0x0fffffffu);
    }
    // On a 24-column LEGS row ignore the <CTR> marker, keep Mach
    // decimals and A/B/S qualifiers, and treat absent predictions like blanks.
    static bool appendLimits(const char *line, const int *sizes, string &out) {
        int slash = 12;
        while (slash < 24 && line[slash] != '/')
            ++slash;
        if (slash == 24) {
            out += "/|";
            return true;
        }
        int start = slash;
        while (start > 8 && line[start - 1] == ' ')
            --start;
        while (start > 8 && ((line[start - 1] >= '0' && line[start - 1] <= '9') || line[start - 1] == '.'))
            --start;
        for (int j = start; j < 24; ++j) {
            char c = line[j];
            if (j == slash) {
                out += '/';
                continue;
            }
            if (c == ' ' || !c || c == '-')
                continue;
            if (((c < '0' || c > '9') && c != '.' && c != 'F' && c != 'L' && c != 'A' &&
                 c != 'B' && c != 'S') || (sizes[j] != 1 && sizes[j] != 2))
                return false;
            if (sizes[j] == 1)
                out += c;
        }
        out += '|';
        return true;
    }
    // Only called for complete 14 x 24 displays. Page number and ACT / MOD
    // remain part of the separate title check even when stripped for parsing.
    void readFmc(string page, const char *screen, const Sizes *size) {
        while (!page.empty() && page.back() >= '0' && page.back() <= '9')
            page.pop_back();
        auto ends = [&](const string &name) {
            return page.size() >= name.size() &&
                   page.compare(page.size() - name.size(), name.size(), name) == 0;
        };
        auto label = [&](int row, int col = 0, int n = 12) {
            return clean(screen + (row - 1) * 24 + col, n);
        };
        string values;
        // Keep positions and punctuation so swapped sides, decimal places
        // and runway offsets remain distinct. No text leaves this function.
        auto add = [&](int row, int col, int n, bool largeDigits = false) {
            values += char('A' + row);
            values += char('A' + col);
            for (int i = row * 24 + col; i < row * 24 + col + n; ++i) {
                char c = screen[i];
                if (largeDigits && (!size || (*size)[i] != 1 || c < '0' || c > '9'))
                    continue;
                if (c > ' ' && c <= '~')
                    values += c;
            }
            values += '|';
        };
        // The selection is marked inboard of the procedure or thrust name.
        // Ignore unselected choices, which can reappear on revisiting the page.
        auto selections = [&](int first) {
            for (int row = first; row <= 10; row += 2) {
                string line(screen + 24 * row, 24);
                for (int i = 0; i <= 19; ++i) {
                    if (line[i] != '<' || (line.compare(i, 5, "<SEL>") && line.compare(i, 5, "<ACT>") &&
                                           line.compare(i, 5, "<ARM>")))
                        continue;
                    values += i < 10 ? "L" : "R";
                    values.append(line, i, 5);
                    // The same selected entry can move to another row when
                    // FF relists all choices after the page is reopened.
                    int start = i < 10 ? 0 : i + 5;
                    int end = i < 10 ? i : 24;
                    for (int j = start; j < end; ++j)
                        if (line[j] > ' ' && line[j] <= '~')
                            values += line[j];
                    values += '|';
                }
            }
        };
        if (page == "IDENT") {
            // Deliberately exclude the inactive database and software IDs.
            for (int row : {2, 4, 6, 8, 10}) {
                if (label(row) == "NAVDATA")
                    add(row, 0, 11);
                if (label(row, 12) == "ACTIVE")
                    add(row, 11, 13);
            }
            digest(identData, values);
        } else if (page == "DEPARRINDEX") {
            for (int row : {2, 4, 6, 8})
                add(row, 0, 24);
            digest(terminalData, values);
        } else if (ends("DEPARTURES") || ends("ARRIVALS")) {
            auto header = label(2, 0, 24);
            if (header.find("SIDS") == string::npos && header.find("STARS") == string::npos &&
                header.find("RUNWAYS") == string::npos && header.find("APPROACHES") == string::npos &&
                header.find("TRANS") == string::npos)
                return;
            values = header.find("RTE1") != string::npos ? "1"
                     : header.find("RTE2") != string::npos ? "2"
                                                          : "-";
            selections(2);
            digest(terminalData, values);
        } else if (page == "FIXINFO" || page == "FIXINFORMATION") {
            if (label(2).rfind("FIX", 0) != 0)
                return;
            // Only the fix identifier and the three entered BRG/DIS pairs.
            // The adjacent bearing FROM the aircraft, ETA, DTG and ALT vary.
            int end = 0;
            while (end < 7 && screen[48 + end] == ' ')
                ++end;
            while (end < 7 && screen[48 + end] != ' ')
                ++end;
            add(2, 0, end);
            if (label(4).rfind("BRGDIS", 0) == 0)
                for (int row : {4, 6, 8}) {
                    const char *line = screen + 24 * row;
                    int endPair = 0;
                    while (endPair < 5 && line[endPair] != '/')
                        ++endPair;
                    if (endPair == 5)
                        continue;
                    int distance = ++endPair;
                    while (distance < 8 && line[distance] == ' ')
                        ++distance;
                    while (distance < 8 && line[distance] >= '0' && line[distance] <= '9')
                        ++distance;
                    // A neighbouring ETA may start in column eight. Never
                    // retain a partial time as the distance of a radial.
                    if (line[distance] == ' ' || line[distance] == 0)
                        endPair = distance;
                    add(row, 0, endPair);
                }
            digest(fixData, values);
        } else if (page == "RTE1HOLD" || page == "RTE2HOLD" || page == "HOLD") {
            for (int row : {2, 4, 6, 8, 10}) {
                auto left = label(row), right = label(row, 12);
                if (left == "FIX" || left == "PROCHOLD" || left == "HOLDAT" || left == "QUADRADIAL" ||
                    left == "INBDCRSDIR" || left == "LEGTIME" || left == "LEGDIST")
                    add(row, 0, 12);
                if (right == "SPDTGTALT" || right == "EFCTIME")
                    add(row, 12, 12);
            }
            digest(holdData, values);
        } else if (page == "TAKEOFFREF" || page == "TAKEOFFREFUPLINK") {
            for (int row : {2, 4, 6, 8, 10}) {
                auto left = label(row), right = label(row, 12);
                if (left.rfind("RWYPOS", 0) == 0)
                    add(row, 0, 8); // Exclude the adjacent live gross weight.
                else if (left == "FLAPS" || left == "THRUST" || left == "CG" || left == "CGTRIM" ||
                         left == "WIND" || left == "SLOPECOND" || left == "ALTNTHRUST")
                    add(row, 0, 12);
                if (right == "EOACCELHT" || right == "ACCELHT" || right == "THRREDUCTION")
                    add(row, 12, 12);
                // FF shows calculated reference speeds in small font.
                if (right == "V1" || right == "VR" || right == "V2" || right == "REFV1" ||
                    right == "REFVR" || right == "REFV2")
                    add(row, 18, 6, true);
            }
            digest(takeoffData, values);
        } else if (page == "THRUSTLIM") {
            if (label(2).rfind("SEL", 0) == 0)
                add(2, 0, 5); // Assumed temperature, excluding actual OAT and N1.
            selections(4);
            digest(thrustData, values);
        } else if (page == "APPROACHREF") {
            for (int row : {2, 4, 6, 8, 10})
                if (label(row, 12) == "FLAPSPEED")
                    add(row, 12, 12);
            digest(approachData, values);
        } else if (ends("CLB") || ends("CRZ") || ends("DES") || page == "VNAV") {
            // Avoid ECON predictions, step recommendations, fuel and ETAs.
            for (int row : {2, 4, 6, 8, 10}) {
                auto left = label(row), right = label(row, 12);
                if (left == "CRZALT" || left == "SELSPD" || left == "SPDRESTR" ||
                    left == "SPDTRANS" || left == "EDAT")
                    add(row, 0, 12);
                if (right == "TRANSALT" || right == "TRANSLVL")
                    add(row, 12, 12);
            }
            digest(vnavData, values);
        }
    }
    void readPrompts(const char *screen, int h, int w, bool center = false,
                     const Sizes *size = nullptr, const Sizes *colors = nullptr) {
        uplink = {};
        magenta = 0;
        execReadable = false;
        fixes = fields = 0;
        if (!screen || h != 14 || w < 20 || w > 64)
            return;
        auto page = clean(screen, w);
        execReadable = w == 24 && !page.empty();
        // Match the title, adjacent row label, and selected side of a service
        // line. Only this short tag crosses the wire, never the text itself.
        if (center && w == 24) {
            for (const char *tag : {"CABINT", "CABIN", "INTERPHONE", "COMM", "GROUND", "PURSER", "SERVIC",
                                    "DOOR", "MAINT", "PUSHBACK", "REFUEL", "BOARDING", "DEICE"}) {
                if (page.find(tag) == string::npos)
                    continue;
                for (int i = 0; i < 12; ++i) {
                    auto line = screen + w * (2 + 2 * (i % 6)) + (i / 6) * (w / 2);
                    auto choice = page + "|" + clean(line - w, w / 2) + "|" + clean(line, w / 2);
                    uplink[i] = 0x80000000u | checksum(choice.data(), int(choice.size()));
                }
                return;
            }
        }
        bool active = page.rfind("ACT", 0) == 0 || page.rfind("MOD", 0) == 0;
        if (active)
            page.erase(0, 3);
        unsigned route = page.rfind("RTE1", 0) == 0 ? 1 : page.rfind("RTE2", 0) == 0 ? 2 : 0;
        // FF displays constraints in normal type and predictions in small
        // type. A speed and an altitude on the same line can differ in size.
        if (w == 24 && (page.rfind("RTE1LEGS", 0) == 0 || page.rfind("RTE2LEGS", 0) == 0 ||
                        page.rfind("LEGS", 0) == 0)) {
            string list, constraints;
            bool sizesOK = size != nullptr;
            bool colorsOK = colors != nullptr, coloredFix = false;
            uint8_t marker = 6;
            int count = 0;
            for (int row : {2, 4, 6, 8, 10}) {
                const char *line = screen + row * w;
                auto discontinuity = [](const char *p) {
                    constexpr char marker[] = "DISCONTINUITY";
                    return std::search(p, p + 24, marker, marker + sizeof(marker) - 1) != p + 24;
                };
                if (discontinuity(line - w) || discontinuity(line)) {
                    list += "DISCONTINUITY";
                    count++;
                }
                int start = 0;
                while (start < 3 && (line[start] == ' ' || line[start] == '<' || line[start] == '>'))
                    ++start;
                int end = start;
                while (end < 10 &&
                       ((line[end] >= 'A' && line[end] <= 'Z') || (line[end] >= '0' && line[end] <= '9')))
                    ++end;
                if (line[start] == '(') {
                    while (end < 10 && line[end] != ')')
                        ++end;
                    if (end < 10 && end > start + 1) {
                        list.append(line + start, end - start + 1);
                        count++;
                    }
                } else if (end - start >= 2 && end - start <= 7 && (line[end] == ' ' || line[end] == 0)) {
                    list.append(line + start, end - start);
                    count++;
                    if (colorsOK) {
                        // FF cduDatarefs.txt defines MAGENTA = 2. Do not
                        // include predictions, adjacent arrows or constraints.
                        const int ink = (*colors)[row * w + start];
                        for (int col = start; col < end; ++col)
                            if (ink < 1 || ink > 6 || (*colors)[row * w + col] != ink)
                                colorsOK = false;
                        if (ink == 2) {
                            if (marker != 6)
                                colorsOK = false;
                            marker = uint8_t(row / 2);
                        }
                        coloredFix = true;
                    }
                }
                list += '|';
                if (sizesOK)
                    sizesOK = appendLimits(line, size->data() + row * w, constraints);
            }
            if (coloredFix && colorsOK)
                magenta = marker;
            if (count)
                fixes = checksum(list.data(), int(list.size()));
            if (sizesOK)
                digest(limits, constraints);
            return;
        }
        // Select fields by their visible labels. Ignore GR WT, fuel, ETA,
        // flight number, company route names and datalink status messages.
        auto half = [&](int row, int right) { return screen + row * w + right * 12; };
        auto cell = [&](int row, int right) {
            const char *p = half(row, right);
            string value;
            for (int i = 0; i < 12; ++i)
                if (p[i] > ' ' && p[i] <= '~')
                    value += p[i];
            return value + '|';
        };
        if (w == 24 && page.rfind("PERFINIT", 0) == 0 &&
            page.find_first_not_of("0123456789", 8) == string::npos) {
            string values;
            for (int row : {2, 4, 6, 8, 10})
                for (int right : {0, 1}) {
                    auto label = clean(half(row - 1, right), 12);
                    if (label == "CRZALT" || label == "COSTINDEX" || label == "ZFW" ||
                        label == "RESERVES" || label == "MINFUELTEMP" || label == "CRZCG" ||
                        label == "STEPSIZE")
                        values += label + "=" + cell(row, right);
                }
            if (!values.empty())
                digest(perfData, values);
            return;
        }
        if (w == 24 && (!route || page.find("HOLD") != string::npos)) {
            readFmc(page, screen, size);
            return;
        }
        if (!route || page.find("LEGS") != string::npos || page.find("DATA") != string::npos)
            return;
        if (w == 24 && page.find_first_not_of("0123456789", 4) == string::npos) {
            auto left = clean(half(1, 0), 12), right = clean(half(1, 1), 12);
            if (left == "ORIGIN" && (right == "DEST" || right == "DESTINATION")) {
                auto values = cell(2, 0) + cell(2, 1);
                if (clean(half(3, 0), 12) == "RUNWAY")
                    values += cell(4, 0);
                digest(routeData, values);
            } else if (left == "VIA" && right == "TO") {
                string values;
                for (int row : {2, 4, 6, 8, 10})
                    values += cell(row, 0) + cell(row, 1);
                digest(routeData, values);
            }
        }
        for (int i = 0; i < 12; i++) {
            auto value = clean(screen + w * (2 + 2 * (i % 6)) + (i / 6) * (w / 2), w / 2);
            int action = value == "REQUEST" || value == "RTEREQUEST" ? 1
                         : value == "LOAD" || value == "RTELOAD"     ? 2
                                                                     : 0;
            if (action)
                uplink[i] = uint8_t(active ? 5 : (route - 1) * 2 + action);
        }
    }
    static uint32_t checksum(const char *bytes, int width) {
        // Non-security checksum. Zero denotes a missing or partial read.
        uint32_t sum = 2166136261u;
        for (int i = 0; i < width; i++)
            sum = (sum ^ uint8_t(bytes[i])) * 16777619u;
        return sum ? sum : 1;
    }
    void write(Writer &w) const {
        w.u8(power);
        w.u32(title);
        w.u32(scratch);
        w.u32(fixes);
        w.u32(fields);
        w.u8(magenta);
    }
    static CduCheck read(Reader &r) {
        auto power = r.u8();
        check(power <= 1 || power == unknown, "Invalid CDU status");
        CduCheck result{uint8_t(power), r.u32(), r.u32(), r.u32(), r.u32()};
        auto marker = r.u8();
        check(!marker || (marker <= 6 && power == 1 && result.fixes), "Invalid LEGS marker");
        result.magenta = uint8_t(marker);
        return result;
    }
    // Snapshot the display BEFORE the local EXEC. The packet's next motion
    // sample may already say ACT instead of MOD.
    uint32_t execPrompt() const {
        if (power != 1 || !execReadable || !title || !scratch)
            return 0;
        Writer snapshot;
        write(snapshot);
        return checksum(snapshot.b.data(), int(snapshot.b.size()));
    }
    string compare(const CduCheck &p) const {
        if (power == unknown || p.power == unknown)
            return {};
        if (power != p.power)
            return "POWER";
        if (!power)
            return {};
        if (title && p.title && title != p.title)
            return "PAGE";
        if (fixes && p.fixes && fixes != p.fixes)
            return "LEGS FIXES";
        if (magenta && p.magenta && magenta != p.magenta)
            return "LEGS MAGENTA";
        if (fields && p.fields && fields != p.fields) {
            switch (fields & 0xf0000000u) {
            case limits: return "LEGS LIMITS";
            case routeData: return "ROUTE";
            case perfData: return "PERF INIT";
            case identData: return "IDENT";
            case terminalData: return "DEP ARR";
            case vnavData: return "VNAV";
            case takeoffData: return "TAKEOFF";
            case fixData: return "FIX INFO";
            case holdData: return "HOLD";
            case thrustData: return "THRUST LIM";
            case approachData: return "APPROACH REF";
            default: return "PAGE";
            }
        }
        if (scratch && p.scratch && scratch != p.scratch)
            return "SCRATCHPAD";
        return {};
    }
};
struct Systems {
    std::array<CduCheck, 3> cdu{};
    uint32_t lamps = 0, available = 0;
    std::array<float, 2> n1{-1, -1};
    float fuel = -1;
    void write(Writer &w) const {
        w.u32(lamps);
        w.u32(available);
        for (auto n : n1)
            w.f(n);
        w.f(fuel);
        for (auto &c : cdu)
            c.write(w);
    }
    static Systems read(Reader &r) {
        Systems x;
        x.lamps = r.u32();
        x.available = r.u32();
        check(x.available < (1u << std::size(systemLamps)) && !(x.lamps & ~x.available),
              "Invalid systems status");
        for (auto &n : x.n1)
            n = r.f(-1, 200);
        x.fuel = r.f(-1, 300000);
        for (auto &c : x.cdu)
            c = CduCheck::read(r);
        return x;
    }
    string compare(const Systems &other) const {
        unsigned mismatches = (lamps ^ other.lamps) & available & other.available;
        for (unsigned i = 0; i < std::size(systemLamps); i++)
            if (mismatches & (1u << i))
                return systemLamps[i];
        for (unsigned i = 0; i < 2; i++)
            if (n1[i] >= 0 && other.n1[i] >= 0 && std::abs(n1[i] - other.n1[i]) > 8)
                return i ? "RIGHT ENGINE N1" : "LEFT ENGINE N1";
        if (fuel >= 0 && other.fuel >= 0 && std::abs(fuel - other.fuel) > 500)
            return "FUEL / >500 KG";
        for (unsigned i = 0; i < cdu.size(); i++) {
            auto issue = cdu[i].compare(other.cdu[i]);
            if (!issue.empty())
                return string("CDU ") + "LRC"[i] + " " + issue;
        }
        return {};
    }
};
struct Motion {
    Load load;
    Systems systems;
    ExtraSystems extra;
    Columns columns;
    double lat = 0, lon = 0, alt = 0;
    std::array<float, 3> vel{}, rates{}, stick{};
    std::array<float, 4> q{1, 0, 0, 0};
    std::array<float, 4> thrust{};
    std::array<float, 2> brakes{};
    // Keep the original two slots on existing profiles. Extra slots are
    // determined by the validated, identical local ACF on both sides.
    static int thrustSlots(int engines) {
        check(engines >= 1 && engines <= 4, "Invalid engine count");
        return std::max(2, engines);
    }
    Deck deck;
    std::array<float, 4> dials{};
    float trim = 0, mass = 0;
    bool ground = true, paused = false;
    void write(Writer &w, int engines = 2) const {
        const int slots = thrustSlots(engines);
        w.d(lat);
        w.d(lon);
        w.d(alt);
        for (auto x : vel)
            w.f(x);
        for (auto x : rates)
            w.f(x);
        for (auto x : q)
            w.f(x);
        for (auto x : stick)
            w.f(x);
        for (int i = 0; i < slots; ++i)
            w.f(thrust[i]);
        for (auto x : brakes)
            w.f(x);
        for (auto x : dials)
            w.f(x);
        load.write(w);
        systems.write(w);
        extra.write(w);
        columns.write(w);
        deck.write(w);
        w.f(trim);
        w.f(mass);
        w.u8(ground);
        w.u8(paused);
    }
    static Motion read(Reader &r, int engines = 2) {
        const int slots = thrustSlots(engines);
        Motion m;
        m.lat = r.d(-90, 90);
        m.lon = r.d(-180, 180);
        m.alt = r.d(-1000, 25000);
        for (auto &x : m.vel)
            x = r.f(-650, 650);
        for (auto &x : m.rates)
            x = r.f(-360, 360);
        float norm = 0;
        for (auto &x : m.q) {
            x = r.f(-1.01f, 1.01f);
            norm += x * x;
        }
        check(norm > .98 && norm < 1.02, "Bad attitude");
        for (auto &x : m.q)
            x /= std::sqrt(norm);
        for (auto &x : m.stick)
            x = r.f(-1, 1);
        for (int i = 0; i < slots; ++i)
            m.thrust[i] = r.f(-1, 1.5);
        for (auto &x : m.brakes)
            x = r.f(0, 1);
        for (auto &x : m.dials)
            x = r.f(-100000, 100000);
        m.load = Load::read(r);
        m.systems = Systems::read(r);
        m.extra.read(r);
        m.columns = Columns::read(r);
        m.deck = Deck::read(r);
        m.trim = r.f(-1, 1);
        m.mass = r.f(0, 600000);
        unsigned ground = r.u8(), paused = r.u8();
        check(ground <= 1 && paused <= 1, "Invalid motion flags");
        m.ground = ground;
        m.paused = paused;
        return m;
    }
    double distance(const Motion &other) const {
        const double k = 3.141592653589793 / 180;
        double dx = std::remainder(lon - other.lon, 360) * cos(lat * k) * 111320;
        return std::hypot(dx, (lat - other.lat) * 111320, alt - other.alt);
    }
    void checkDistance(const Motion &p, bool start) const {
        check(distance(p) < (start ? 45 : 350),
              start ? "Start at the same stand (within 45 m)" : "Position gap too large. Link stopped");
        if (start)
            check(ground && p.ground && std::hypot(vel[0], vel[2]) < 1.5 &&
                      std::hypot(p.vel[0], p.vel[2]) < 1.5,
                  "Pair while parked");
    }
};
// A change is sent once on reliable TCP. The Captain wins concurrent edits
// of one value. Independent changes on different controls never conflict.
struct Datum {
    string label, path, alternate;
    float lo, hi, eps;
    bool discrete;
    enum : uint8_t { Normal, Cover, Protected };
    uint8_t guard = Normal;
    bool valid(float v) const {
        if (!(v >= lo && v <= hi) || (discrete && std::round(v) != v))
            return false;
        if (label == "SQUAWK") {
            int code = int(v);
            for (int i = 0; i < 4; i++, code /= 10)
                if (code % 10 > 7)
                    return false;
        }
        return true;
    }
};
inline std::vector<Datum> fields() {
    std::vector<Datum> v;
    auto radio = [&](string label, string path, int lo, int hi) {
        v.push_back({label, "sim/cockpit2/radios/actuators/" + path, "", float(lo), float(hi), 0, true});
    };
    radio("COM1", "com1_frequency_hz_833", 118000, 136990);
    radio("COM1 STBY", "com1_standby_frequency_hz_833", 118000, 136990);
    radio("COM2", "com2_frequency_hz_833", 118000, 136990);
    radio("COM2 STBY", "com2_standby_frequency_hz_833", 118000, 136990);
    radio("SQUAWK", "transponder_code", 0, 7777);
    string ctrl = "sim/cockpit2/controls/";
    v.push_back({"GEAR", ctrl + "gear_handle_down", "", 0, 1, 0, true});
    v.push_back({"FLAPS", "1-sim/ckpt/flapLever/stat", "", 0, 6, .01f, false});
    v.push_back({"SPOILER", "1-sim/ckpt/spoilerLever/stat", "", 0, 2, .005f, false});
    v.push_back({"FLAPS XP", ctrl + "flap_handle_request_ratio", ctrl + "flap_ratio", 0, 1, .005f, false});
    v.push_back({"SPOILER XP", ctrl + "speedbrake_ratio", "", -.5f, 1, .005f, false});
    v.push_back({"PARK BRAKE", ctrl + "parking_brake_ratio", "", 0, 1, .02f, false});
    auto panel = [&](const string &name, float hi = 1, bool discrete = false, float lo = 0) {
        if (auto selector = ffSelector(name)) {
            lo = float(selector->first);
            hi = float(selector->last);
            discrete = true;
        }
        v.push_back({name, "1-sim/ckpt/" + name + "/stat", "", lo, hi, discrete ? 0.f : .002f, discrete});
    };
    auto overhead = [&](const string &name) {
        // Direct-only controls include spring returns and guarded switches.
        bool three = name == "apuSwitch" || name == "eecStartLeftSwitch" || name == "eecStartRightSwitch" ||
                     name == "standbyPowerSwitch" || name == "indLightTestSwitch";
        panel(name, three ? 2 : 1, true);
    };
    for (auto name : {"landingLightLeftSwitch",
                      "landingLightNoseSwitch",
                      "landingLightRightSwitch",
                      "taxiLightSwitch",
                      "strobeLightSwitch",
                      "beaconLightSwitch",
                      "navLightSwitch",
                      "wingLightSwitch",
                      "logoLightSwitch",
                      "runwayTurnoffLeftSwitch",
                      "runwayTurnoffRightSwitch",
                      "passSignsSeatbeltsSwitch",
                      "mcpFdLSwitch",
                      "mcpFdRSwitch",
                      "mcpAtSwitchL",
                      "mcpAtSwitchR",
                      "mcpApDiscSwitch",
                      "mcpBankAngleSwitch",
                      "mcpAltModeSwitch",
                      "autobrakeSwitch",
                      "leftWiperSwitch",
                      "rightWiperSwitch",
                      "antiiceEngLeftSwitch",
                      "antiiceEngRightSwitch",
                      "antiiceWingsSwitch",
                      "apuSwitch",
                      "eecStartLeftSwitch",
                      "eecStartRightSwitch",
                      "fuelCenterLPumpSwitch",
                      "fuelCenterRPumpSwitch",
                      "fuelLeftFwdPumpSwitch",
                      "fuelLeftAftPumpSwitch",
                      "fuelRightFwdPumpSwitch",
                      "fuelRightAftPumpSwitch",
                      "cutoffLeftLever",
                      "cutoffRightLever"})
        overhead(name);
    // Only use those selectors that the running FF build exposes. Skip
    // guarded emergency actions, services, account operations and local audio.
    for (auto name : {"adiruSwitch",
                      "hydAirC1Switch",
                      "hydAirC2Switch",
                      "hydElecLeftSwitch",
                      "hydElecRightSwitch",
                      "fuelAuxPumpSwitch",
                      "fuelCenterCrossAftSwitch",
                      "fuelCenterCrossFwdSwitch",
                      "startAutostartSwitch",
                      "windowFwdLeftSwitch",
                      "windowFwdRightSwitch",
                      "windowSideLeftSwitch",
                      "windowSideRightSwitch",
                      "passSignsNosmockingSwitch",
                      "stormLightSwitch",
                      "floorLgtSwitch",
                      "indLightTestSwitch",
                      "cargoTempSelLSwitch",
                      "cargoTempSelRSwitch",
                      "standbyPowerSwitch",
                      "fmcModeSwitch",
                      "xpndrAltSourceSwitch",
                      "xpndrActiveSwitch",
                      "xpndrLtcasAirspaceSwitch",
                      "xpndrLtcasRefSwitch",
                      "xpndrRtcasAirspaceSwitch",
                      "xpndrRtcasRefSwitch"}) {
        overhead(name);
    }
    for (auto side : {"cpt", "fo"}) {
        for (auto part : {"HsiModeSwitch", "HsiRangeSwitch", "HsiVorLSwitch", "HsiVorRSwitch",
                          "InbrdDspNormSwitch", "TimerRunSwitch", "TimerDateSwitch"}) {
            string base = string(side) + part;
            panel(base, std::string_view(part) == "TimerRunSwitch" ? 3 : 1, true);
        }
        const bool right = string(side) == "fo";
        string suffix = right ? "copilot" : "pilot", label = right ? "FO " : "CAPT ";
        string gauge = "sim/cockpit2/gauges/actuators/";
        v.push_back({label + "BARO", gauge + "barometer_setting_in_hg_" + suffix, "", 22, 33, .0005f, false});
        v.push_back(
            {label + "RA MIN", gauge + "radio_altimeter_bug_ft_" + suffix, "", -100, 5000, .1f, false});
        string efis = "sim/cockpit2/EFIS/";
        v.push_back({label + "MAP MODE", efis + "map_mode" + (right ? "_copilot" : ""), "", 0, 4, 0, true});
        v.push_back({label + "MAP RANGE", efis + "map_range" + (right ? "_copilot" : ""), "", 1, 6, 0, true});
    }
    for (auto name :
         {"domeLightRotary", "ovhdLightRotary", "glareshieldFloodRotary", "glareshieldPanelRotary",
          "aisleStandFloodRotary", "aisleStandPnlRotary", "masterBrightLightRotary", "lwrDspBrtLargeRotary",
          "lwrDspBrtSmallRotary", "uprDsplBrtRotary", "wxrFoTiltRotary", "wxrCptTiltRotary",
          "wxrFoGearRotary", "wxrCptGearRotary", "cptHsiBaroModeRotary", "foHsiBaroModeRotary",
          "cptHsiMinsModeRotary", "foHsiMinsModeRotary"}) {
        panel(name, 360, false, -360);
    }
    for (auto side : {"cpt", "fo"}) {
        for (auto part : {"Flood", "Pnl", "InbdDspl", "OutbdDspl", "Wxr"}) {
            string base = string(side) + "FwdPanelBrt" + part + "Rotary";
            panel(base, 360, false, -360);
        }
    }
    v.push_back({"RUDDER TRIM", ctrl + "rudder_trim", "", -1, 1, .001f, false});
    v.push_back({"AILERON TRIM", ctrl + "aileron_trim", "", -1, 1, .001f, false});
    for (auto name : ffPanelRotaries)
        panel(name);
    for (auto side : {"cpt", "fo"}) {
        panel(string(side) + "HeaterFootRotary", 2, true);
        panel(string(side) + "TimerSetSwitch", 2, true);
        panel(string(side) + "MapLightPush", 1, true);
    }
    // The window tracks have different animation scales in XP11/12.
    // Mirror only the lock handles, never an inferred window position.
    for (auto name : {"windowHandleLeft", "windowHandleRight", "landAltPull", "cameraLtsSwitch"})
        panel(name, 1, true);
    for (auto name : {"leftMapLightX", "leftMapLightY", "rightMapLightX", "rightMapLightY", "leftVentX",
                      "leftVentY", "rightVentX", "rightVentY"})
        panel(name);
    for (auto name : ffTemperatures)
        panel(name, 360);
    for (auto name : ffLatches)
        if (!ffSelector(name)) // Fuel latches already occupy their original selector slots.
            panel(name, 1, true);
    for (auto name : {"efisCtrlSwitchL", "efisCtrlSwitchR", "atcAntSwitch", "mdFlowSwitch"})
        panel(name, 1, true);
    for (auto name : {"windowFLshield", "windowFRshield", "windowLFshield",
                      "windowLLshield", "windowRFshield", "windowRRshield"})
        panel(name, .5f, false, -.5f);
    for (auto name : {"smallTableLeft", "smallTableRight", "leftPaperHolder", "rightPaperHolder",
                      "stowage1Right", "stowage2Right", "stowageBack", "stowageLeft",
                      "stowageUpper1Left", "stowageUpper1Right", "stowageUpper2Left", "stowageUpper2Right",
                      "stowageUpperBack", "phonePanel", "printerCover", "door"})
        panel(name);
    for (const auto &item : ffGuards) {
        panel(item.cover, 1, true);
        v.back().guard = Datum::Cover;
        panel(item.selector, float(item.hi), true);
        v.back().guard = Datum::Protected;
    }
    const string gauge = "sim/cockpit2/gauges/actuators/";
    v.push_back({"STBY BARO", gauge + "barometer_setting_in_hg_stby", "", 22, 33, .0005f, false});
    v.push_back({"CAPT BARO MIN", gauge + "baro_altimeter_bug_ft_pilot", "", -1000, 16000, .1f, false});
    v.push_back({"FO BARO MIN", gauge + "baro_altimeter_bug_ft_copilot", "", -1000, 16000, .1f, false});
    for (auto name :
         {"beacon_on", "navigation_lights_on", "strobe_lights_on", "taxi_light_on", "fasten_seat_belts"})
        v.push_back({name, string("sim/cockpit2/switches/") + name, "", 0, 1, 0, true});
    return v;
}
struct Action {
    string label, path, button;
    bool groundHold = false, efbNav = false, efbAction = false;
};
// FF's backup keypad uses B for the centre display (C).
inline int cduExecUnit(const string &label) {
    if (label.size() != 10 || label.compare(0, 4, "CDU ") || label.compare(5, 5, " exec"))
        return -1;
    return label[4] == 'L' ? 0 : label[4] == 'R' ? 1 : label[4] == 'B' ? 2 : -1;
}
inline int cduSlot(const string &label) {
    if (label.size() != 9 || label.compare(0, 4, "CDU ") || label[5] != ' ' || label[7] != 'K' ||
        label[8] < '1' || label[8] > '6')
        return -1;
    auto unit = string("LRB").find(label[4]);
    if (unit == string::npos || (label[6] != 'L' && label[6] != 'R'))
        return -1;
    return int(unit) * 12 + (label[6] == 'R' ? 6 : 0) + int(label[8] - '1');
}
inline std::vector<Action> actions() {
    std::vector<Action> v;
    auto push = [&](string label, string base) {
        v.push_back({label, "1-sim/command/" + base + "_button", "1-sim/ckpt/" + base + "/anim"});
    };
    for (auto name : {"Lnav", "Vnav", "Flch", "Loc", "App", "AltHold", "ApL", "ApR", "At", "Clb", "HdgCel",
                      "HdgHold", "HdgTrk", "IasMach", "Vs", "VsFpa"})
        push(string("MCP ") + name, string("mcp") + name + "Button");
    for (auto name : {"Hdg", "Alt", "Spd", "Vs"})
        for (auto dir : {"+", "-"})
            v.push_back({string("MCP ") + name + " " + dir,
                         string("1-sim/command/mcp") + name + "Rotary_rotary" + dir, ""});
    for (auto name :
         {"battery",     "apuGen",    "primExtPwr",  "seconExtPwr",  "leftGen",       "rightGen",
          "leftPack",    "rightPack", "apuEngBleed", "leftEngBleed", "rightEngBleed", "hydEngLeft",
          "hydEngRight", "hydElecC1", "hydElecC2",   "togaLeft",     "togaRight",     "apDiscLeft",
          "apDiscRight", "cptMaster", "foMaster"})
        push(name, string(name) + "Button");
    push("Alternate ventilation", "altnVentButton");
    // The two sets have separate permission gates on capture and receipt.
    for (auto side : {"Left", "Right"})
        for (auto key : ffNavKeys) {
            push(string("EFB ") + side + " " + key, string("efb") + side + key + "Button");
            v.back().efbNav = true;
        }
    for (auto side : {"Left", "Right"})
        for (auto key : ffEfbActions) {
            push(string("EFB ") + side + " " + key, string("efb") + side + key + "Button");
            v.back().efbAction = v.back().efbNav = true;
        }
    push("MCP speed intervention", "mcpSpdPush");
    push("MCP altitude intervention", "mcpAltPush");
    for (auto side : {"L", "R", "B"}) {
        string prefix = string("cdu") + side, label = string("CDU ") + side + " ";
        for (auto key :
             {"altn", "clr", "dep",  "del", "dot",  "exec", "fix", "fmcComm", "hold", "init", "legs",
              "menu", "nav", "next", "pm",  "prev", "prog", "rte", "slash",   "sp",   "vnav"})
            push(label + key, prefix + key + "Button");
        for (char key : string("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"))
            push(label + key, prefix + key + "Button");
        for (auto col : {"LK", "RK"})
            for (char n = '1'; n <= '6'; n++)
                push(label + col + n, prefix + col + n);
    }
    for (auto side : {"L", "R", "B"})
        for (auto dir : {"+", "-"})
            v.push_back({string("BRIGHTNESS CDU ") + side + " " + dir,
                         string("1-sim/command/cdu") + side + "BrtRotary_rotary" + dir, ""});
    for (auto base : {"leftBackupGenButton",   "rightBackupGenButton",    "leftBusTieButton",
                      "rightBusTieButton",     "leftBleedIslnButton",     "rightBleedIslnButton",
                      "centerBleedIslnButton", "leftTrimAirButton",       "rightTrimAirButton",
                      "recircFansButton",      "recircFansLowerButton",   "gasperButton",
                      "humidButton",           "equipCoolButton",         "aftOutflowButton",
                      "fwdOutflowButton",      "cabinPassButton",         "cabinUtilButton",
                      "thrustAsymCompButton",  "masterBrightLightButton", "rudderTrimCancleButton",
                      "stbyAppButton",         "stbyHpInButton",          "stbyMinusButton",
                      "stbyPlusButton",        "stbyRstButton",           "bottomDsplCtrlButton",
                      "mfdCContButton",        "mfdLContButton",          "mfdRContButton",
                      "mfdRclButton",          "wxrAutoButton",           "wxrLrButton",
                      "wxrTestButton",         "padLInbdButton",          "padLLwrCtrButton",
                      "padRInbdButton",        "padRLwrCtrButton"})
        push(base, base);
    for (auto page :
         {"Air", "Cam", "Chkl", "Comm", "Door", "Elec", "Eng", "Fctl", "Fuel", "Gear", "Hyd", "Nav", "Stat"})
        push(string("MFD ") + page, string("mfdPage") + page + "Buttom");
    for (auto side : {"cpt", "fo"}) {
        for (auto function :
             {"Arpt", "Ctr", "Data", "Fpv", "Mtrs", "Pos", "Rst", "Sta", "Std", "Terr", "Tfc", "Wpt", "Wxr"})
            push(string(side) + " EFIS " + function, string(side) + "Hsi" + function + "Button");
        for (auto function : {"AirData", "Clock", "DsplCtrl", "Nav", "TimerChr"})
            push(string(side) + " " + function, string(side) + function + "Button");
    }
    for (auto side : {"Cpt", "Fo"})
        for (auto function : {"Gc", "Map", "Tfr", "Wx", "Wxt"})
            push(string(side) + " WXR " + function, string("wxr") + side + function + "Button");
    for (auto side : {"L", "R", "B"})
        for (auto key : {"Cvhf", "Lhf", "Lvhf", "Rhf", "Rvhf", "am", "off"})
            push(string("RAD ") + side + " " + key, string("rad") + side + key + "Button");
    push("CAPT YOKE AP DISC", "leftYokeApDiscButton");
    push("FO YOKE AP DISC", "rightYokeApDiscButton");
    push("AIR COND RESET", "airCondReset");
    for (auto name : ffLatches)
        if (ffSelector(name))
            push(name, name);
    auto rotaryPush = [&](string label, string name, string anim) {
        v.push_back({label, "1-sim/command/" + name + "_push", "1-sim/ckpt/" + anim + "/anim"});
    };
    rotaryPush("MCP SPD INTV", "mcpSpdRotary", "mcpSpdPush");
    rotaryPush("MCP ALT INTV", "mcpAltRotary", "mcpAltPush");
    rotaryPush("STBY ALT STD", "stbyAltRotary", "stbyAltRotaryStd");
    rotaryPush("STBY ASI PUSH", "stbyAsiRotary", "stbyAsiRotaryPush");
    for (auto side : {"cpt", "fo"})
        rotaryPush(string(side) + " CLOCK DATE", string(side) + "TimerDateSwitch",
                   string(side) + "TimerDatePush");
    ffStepPairs([&](const string &name, const char *kind, const string &, const string &) {
        for (auto dir : {"+", "-"})
            v.push_back({name + " " + dir, "1-sim/command/" + name + kind + dir, ""});
    });
    // Published FF hold commands only. Do not derive deployment from a
    // transitional animation or from a negative throttle value.
    v.push_back({"REV L IDLE", "1-sim/comm/thrustReverseHoldRegular1", "", true});
    v.push_back({"REV R IDLE", "1-sim/comm/thrustReverseHoldRegular2", "", true});
    return v;
}
struct Register {
    uint32_t revision = 0;
    float observed = 0;
    double quietUntil = 0;
    bool initialized = false;
    bool awaitingFeedback(float value, double t, const Datum &d) const {
        // Direct COM writes have an exact integer readback. Once it matches,
        // the next sample may already be a crew retune. Animated selectors
        // can pass through their target and still need the full guard.
        if (t >= quietUntil)
            return false;
        return value != observed ||
               (d.label != "COM1" && d.label != "COM1 STBY" && d.label != "COM2" && d.label != "COM2 STBY");
    }
    bool edit(bool host, float value, double t, const Datum &d) {
        if (!d.valid(value) || awaitingFeedback(value, t, d))
            return false;
        if (quietUntil > 0) {
            // The first settled sample is a baseline, never a new edit.
            observed = value;
            quietUntil = 0;
            return false;
        }
        bool changed = initialized && std::abs(value - observed) > d.eps;
        if (!initialized || changed)
            observed = value;
        initialized = true;
        if (!changed)
            return false;
        revision = ((revision >> 1) + 1) * 2 + unsigned(host);
        return true;
    }
    bool receive(uint32_t stamp, float value, double t) {
        if (stamp <= revision)
            return false;
        revision = stamp;
        observed = value;
        initialized = true;
        quietUntil = t + .28;
        return true;
    }
};
struct Authority {
    bool fo = false;
    uint32_t epoch = 0;
    double requestedUntil = 0;
    bool flying(bool host) const { return host != fo; }
    void request(double t) { requestedUntil = t + 12; }
    void transfer(bool toFO, double t) {
        check(toFO != fo && (!toFO || requestedUntil > t), "FO must request control first");
        fo = toFO;
        epoch++;
        requestedUntil = 0;
    }
    void observe(bool toFO, uint32_t next) {
        check((next == epoch && toFO == fo) || (next == epoch + 1 && toFO != fo),
              "Control handoff out of sync");
        if (next != epoch)
            requestedUntil = 0;
        epoch = next;
        fo = toFO;
    }
};
struct Timing {
    double last = -1, rtt = 0, jitter = 0, remoteTime = -1, minOffset = 1e30, lag = 0;
    void sample(double t, double sent, double echo) {
        check(sent >= 0 && sent > remoteTime && echo <= t + .001, "Clock out of sequence");
        if (echo > 0) {
            double observed = t - echo;
            check(observed < 2, "VPN delay too high");
            jitter = .88 * jitter + .12 * std::abs(observed - (rtt ? rtt : observed));
            rtt = rtt ? .85 * rtt + .15 * observed : observed;
        }
        minOffset = std::min(t - sent, minOffset + .00006);
        lag = std::max(0., t - sent - minOffset);
        check(lag < .8, "Stale packets. Re-pair");
        last = t;
        remoteTime = sent;
    }
    bool fresh(double t) const { return last >= 0 && t - last + lag < .35 && rtt < .65; }
};
} // namespace crew
