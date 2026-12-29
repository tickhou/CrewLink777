#pragma once
#include "link.hpp"

namespace crew {

// Read-only copy of ONE FF display over the ordered, authenticated crew connection.
// No write path to an FMC, CDU commands, clipboard or diagnostic log.
struct FmcMirror {
    static constexpr unsigned cols = 24, visible = 13 * cols, cells = 14 * cols;
    struct Page {
        std::array<char, cells> symbols{};
        std::array<uint8_t, cells> colors{}, sizes{}, effects{};
        Page() {
            symbols.fill(' ');
            colors.fill(1);
            sizes.fill(1);
        }
        bool operator==(const Page &b) const {
            return symbols == b.symbols && colors == b.colors && sizes == b.sizes && effects == b.effects;
        }
    };

  private:
    enum : uint8_t { Request, Status, Display };
    static constexpr double lease = 1.6;
    int local = -1, other = -1;
    bool changed = false, showing = false, sending = false;
    double lastPeer = -100, lastSent = -100, lastSample = -100, started = -100;
    Page page, sent;
    string pending;
    // Only the FO creates request numbers. Echoing them bounds the age of a
    // received frame using the FO's own clock, even after a transport stall.
    struct RequestTime {
        uint32_t id = 0;
        double at = -100;
    };
    std::array<RequestTime, 4> requests{};
    uint32_t serial = 0, echo = 0;
    double expires = -100;
    int mismatch = -1;
    double compared = -100;

    void hide() {
        page = {};
        pending.clear();
        showing = false;
        mismatch = -1;
    }
    static void readSymbols(Page &p, const char *symbols) {
        for (unsigned i = 0; i < visible; ++i) {
            char c = symbols[i];
            p.symbols[i] = !c ? ' ' : (c >= ' ' && c <= '~' ? c : '?');
        }
    }
    static string compact(const char *s, unsigned n) {
        string text;
        for (unsigned i = 0; i < n; ++i) {
            char c = s[i];
            if (c != ' ')
                text += c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
        }
        return text;
    }
    static bool digit(char c) { return c >= '0' && c <= '9'; }
    static bool allowed(const string &name) {
        for (auto exact : {"PERFINIT", "PROGRESS", "PROG", "LEGS", "VNAV", "TAKEOFF", "TAKEOFFREF",
                           "THRUSTLIM", "APPROACHREF", "FIXINFO", "HOLD", "RTE", "RTE1", "RTE2",
                           "RTE1LEGS", "RTE2LEGS", "RTE1HOLD", "RTE2HOLD", "DESFORECASTS", "DEP/ARRINDEX",
                           "INIT/REFINDEX", "INITREFINDEX", "RTE1DATA", "RTE2DATA", "RTEDATA",
                           "NAVRAD", "DESFORECAST", "DES_FORECASTS", "DESCENTFORECASTS"})
            if (name == exact)
                return true;
        if (name.size() >= 4 && (name.substr(4) == "DEPARTURES" || name.substr(4) == "ARRIVALS"))
            return std::all_of(name.begin(), name.begin() + 4, [](char c) { return c >= 'A' && c <= 'Z'; });
        if (name.size() < 3)
            return false;
        auto phase = name.substr(name.size() - 3);
        if (phase != "CLB" && phase != "CRZ" && phase != "DES")
            return false;
        auto speed = name.substr(0, name.size() - 3);
        if (speed.empty() || speed == "ECON" || speed == "LRC" || speed == "VNAV" || speed == "ECONPATH" ||
            speed == "PATH" || speed == "EO")
            return true;
        if (speed.size() > 2 && speed.substr(speed.size() - 2) == "KT")
            speed.resize(speed.size() - 2);
        return speed.size() <= 8 && std::any_of(speed.begin(), speed.end(), digit) &&
               speed.find_first_not_of("0123456789./") == string::npos;
    }
    // Filter both before serialization and after decoding. Unknown pages are
    // private. Accept only exact titles with optional ACT/MOD and page count.
    static bool filter(Page &p) {
        auto s = p.symbols.data();
        string name = compact(s, cols);
        size_t slash = name.rfind('/');
        if (slash != string::npos && slash + 1 < name.size() && name.size() - slash <= 3 &&
            std::all_of(name.begin() + slash + 1, name.end(), digit)) {
            size_t start = slash;
            while (start && digit(name[start - 1]))
                --start;
            // Whitespace compaction joins the route number to the page index.
            if (start >= 3 && name.compare(start - 3, 3, "RTE") == 0 && slash - start >= 2)
                ++start;
            if (start == slash || slash - start > 2)
                return false;
            name.resize(start);
        }
        if (name.rfind("ACT", 0) == 0 || name.rfind("MOD", 0) == 0)
            name.erase(0, 3);
        if (!allowed(name))
            return false;

        // The first RTE page can contain a flight number, company route
        // and request details. Keep only the labelled airport/runway cells.
        if ((name == "RTE" || name == "RTE1" || name == "RTE2") && compact(s + cols, cols) != "VIATO") {
            if (compact(s + cols, cols) != "ORIGINDEST")
                return false;
            bool runway = compact(s + 3 * cols, 10) == "RUNWAY";
            for (unsigned i = 2 * cols; i < visible; ++i) {
                unsigned row = i / cols, col = i % cols;
                if ((row == 2 && (col < 4 || col >= 20)) ||
                    (runway && ((row == 3 && col < 10) || (row == 4 && col < 4))))
                    continue;
                p.symbols[i] = ' ';
                p.colors[i] = p.sizes[i] = 1;
                p.effects[i] = 0;
            }
        }
        for (unsigned row = 1; row < 13; ++row) {
            auto line = compact(s + row * cols, cols);
            for (auto text : {"@", "PASSWORD", "PASSCODE", "USERNAME", "ACCOUNT", "LOGON", "LOGIN",
                              "ACARS", "DATALINK", "CPDLC", "MESSAGE", "FLTNO", "COROUTE", "USERID"})
                if (line.find(text) != string::npos)
                    return false;
        }
        return true;
    }

  public:
    void reset() {
        auto id = serial;
        *this = {};
        serial = id; // Don't reuse an in-flight request after pausing.
    }
    int selected() const { return local; }
    int peer(double t) const { return t >= lastPeer && t - lastPeer < lease ? other : -1; }
    bool wants(unsigned unit, double t) const {
        return unit < 3 && local == int(unit) && peer(t) == local;
    }
    void select(int unit) {
        if (unit < -1 || unit > 2)
            unit = -1;
        if (unit == local)
            return;
        local = unit;
        changed = true;
        requests = {};
        hide();
    }
    const Page *view(double t) const {
        return showing && wants(unsigned(local), t) && t >= lastSample && t < expires ? &page : nullptr;
    }
    // Only the difference mask survives this call. Two different pages are
    // legitimate for independent CDUs and do not imply a calculation error.
    void compare(unsigned unit, double t, const char *symbols) {
        if (unit != unsigned(local))
            return;
        mismatch = -1;
        if (!symbols || !view(t))
            return;
        Page own;
        readSymbols(own, symbols);
        if (!filter(own) || std::memcmp(own.symbols.data(), page.symbols.data(), cols))
            return;
        mismatch = 0;
        compared = t;
        for (unsigned i = 1; i < 13; ++i)
            if (std::memcmp(own.symbols.data() + i * cols, page.symbols.data() + i * cols, cols))
                mismatch |= 1 << i;
    }
    int differences(double t) const {
        return view(t) && t >= compared && t - compared < .45 ? mismatch : -1;
    }
    // Source arrays are FF's complete 14x24 symbols and optional attributes.
    // Never even read the 14th row (scratchpad). Short displays pass nullptr.
    void capture(unsigned unit, double t, const char *symbols, const int *colors = nullptr,
                 const int *sizes = nullptr, const int *effects = nullptr) {
        if (unit != unsigned(local))
            return;
        if (!symbols || !wants(unit, t))
            return hide();
        Page p;
        readSymbols(p, symbols);
        for (unsigned i = 0; i < visible; ++i) {
            if (colors && colors[i] >= 1 && colors[i] <= 6)
                p.colors[i] = uint8_t(colors[i]);
            if (sizes && sizes[i] == 2)
                p.sizes[i] = 2;
            if (effects && effects[i] >= 0 && effects[i] <= 2)
                p.effects[i] = uint8_t(effects[i]);
        }
        if (!filter(p))
            return hide();
        string title(p.symbols.data(), cols);
        if (pending != title || t < lastSample || t >= expires) {
            hide();
            pending = title;
            started = t;
        }
        lastSample = t;
        expires = t + .45;
        if (t - started >= .04) {
            page = p;
            showing = true;
        }
    }
    Bytes next(bool host, double t) {
        if (!std::isfinite(t) || (local < 0 && !changed))
            return {};
        const Page *out = host ? view(t) : nullptr;
        bool revoke = sending && !out;
        bool update = out && (!sending || !(*out == sent));
        if (!changed && !revoke && t - lastSent < (update ? .2 : .5))
            return {};
        Writer w;
        w.u8(16);
        w.u8(host ? (out ? Display : Status) : Request);
        w.u8(uint8_t(local + 1));
        if (!host) {
            if (!++serial)
                ++serial;
            requests[serial % requests.size()] = {serial, t};
            w.u32(serial);
        } else if (out) {
            w.u32(echo);
            w.b.append(out->symbols.data(), visible);
            for (unsigned i = 0; i < visible; ++i)
                w.u8(uint8_t(out->colors[i] | ((out->sizes[i] - 1) << 3) | (out->effects[i] << 4)));
        }
        sending = out != nullptr;
        sent = out ? *out : Page{};
        changed = false;
        lastSent = t;
        return w.b;
    }
    void receive(Reader &r, bool host, double t) {
        unsigned type = r.u8();
        int unit = int(r.u8()) - 1;
        check(std::isfinite(t) && unit <= 2 && (host ? type == Request : type == Status || type == Display),
              "Invalid FMC display role");
        uint32_t id = type == Status ? 0 : r.u32();
        check(type == Status || id);
        Page p;
        if (type == Display) {
            check(unit >= 0);
            for (unsigned i = 0; i < visible; ++i) {
                unsigned c = r.u8();
                check(c >= ' ' && c <= '~');
                p.symbols[i] = char(c);
            }
            for (unsigned i = 0; i < visible; ++i) {
                unsigned v = r.u8();
                check((v & 7) >= 1 && (v & 7) <= 6 && v < 48);
                p.colors[i] = uint8_t(v & 7);
                p.sizes[i] = uint8_t(1 + ((v >> 3) & 1));
                p.effects[i] = uint8_t(v >> 4);
            }
            Page filtered = p;
            check(filter(filtered) && filtered == p, "Invalid FMC display page");
        }
        r.end();
        if (type == Display) {
            auto request = requests[id % requests.size()];
            if (local != unit || request.id != id || t < request.at || t >= request.at + lease)
                return;
            if (!view(t) || !(p == page))
                mismatch = -1;
            page = p;
            lastSample = t;
            expires = request.at + lease;
            showing = true;
        } else if (!host || unit != peer(t)) {
            hide();
        }
        if (host)
            echo = id;
        other = unit;
        lastPeer = t;
    }
};
} // namespace crew
