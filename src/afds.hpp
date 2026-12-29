#pragma once
#include "link.hpp"
#include <cstdio>

namespace crew {
// These are X-Plane indications, not a reconstruction of FlightFactor's
// internal FMA. All are sampled read-only, including nominally writable refs.
inline constexpr const char *afdsNames[] = {"FD L PITCH", "FD L ROLL", "FD R PITCH", "FD R ROLL",
                                            "A/T MODE", "HOLD TARGET", "VNAV TARGET", "XP TRK/FPA",
                                            "SERVOS 2", "SERVOS 3", "FD L MASTER", "FD R MASTER"};
inline constexpr const char *afdsPaths[] = {
    "flight_director_pitch_deg", "flight_director_roll_deg", "flight_director2_pitch_deg",
    "flight_director2_roll_deg", "autothrottle_enabled", "altitude_hold_ft", "altitude_vnav_ft",
    "trk_fpa", "servos2_on", "servos3_on", "flight_director_master_pilot", "flight_director_master_copilot"};
struct AFDS {
    enum Channel { PitchL, RollL, PitchR, RollR, Throttle, Hold, Vnav, TrkFpa, Servo2, Servo3, MasterL, MasterR };
    static constexpr size_t count = std::size(afdsNames);
    static constexpr size_t wireBytes = count * 2;
    static_assert(count == std::size(afdsPaths) && wireBytes == 24);

  private:
    // Zero means unavailable, including hidden FD bars and inactive targets.
    std::array<uint16_t, count> codes{};
    static constexpr int lower(size_t i) {
        return i < Throttle ? (i % 2 ? -1800 : -900) : i == Throttle ? -1 : i <= Vnav ? -2000 : 0;
    }
    static constexpr int upper(size_t i) {
        return i < Throttle ? -lower(i) : i == Throttle ? 3 : i <= Vnav ? 60000 : 1;
    }
    int value(size_t i) const { return int(codes[i]) + lower(i) - 1; }

  public:
    bool has(size_t i) const { return i < count && codes[i]; }
    bool xpFpa() const { return has(TrkFpa) && value(TrkFpa) == 1; }
    void observe(size_t i, double v) {
        check(i < count);
        codes[i] = 0;
        if (i < Throttle)
            v *= 10;
        if (!std::isfinite(v) || v < lower(i) || v > upper(i) ||
            ((i == Throttle || i >= TrkFpa) && v != std::floor(v)))
            return;
        codes[i] = uint16_t(std::lround(v) - lower(i) + 1);
    }
    string text(size_t i) const {
        if (!has(i))
            return "--";
        int n = value(i);
        if (i < Throttle) {
            char buf[24];
            std::snprintf(buf, sizeof buf, "%.1f deg", n / 10.);
            return buf;
        }
        if (i == Throttle) {
            constexpr const char *modes[] = {"OFF", "FREE", "SPEED", "N1", "RETARD"};
            return modes[n + 1];
        }
        if (i <= Vnav)
            return std::to_string(n) + " ft";
        return n ? "ON" : "OFF";
    }
    bool differs(size_t i, const AFDS &peer) const {
        if (!has(i) || !peer.has(i))
            return false;
        int limit = i < Throttle ? (i % 2 ? 40 : 20) : i == Hold || i == Vnav ? 200 : 0;
        return std::abs(value(i) - peer.value(i)) > limit;
    }
    bool modeConflict(const AFDS &peer) const {
        for (size_t i : {Throttle, TrkFpa, Servo2, Servo3, MasterL, MasterR})
            if (differs(i, peer))
                return true;
        return false;
    }
    void write(Writer &w) const {
        for (auto v : codes)
            w.u16(v);
    }
    void read(Reader &r) {
        AFDS next;
        for (size_t i = 0; i < count; ++i) {
            auto v = r.u16();
            check(v <= unsigned(upper(i) - lower(i) + 1), "Invalid XP guidance indication");
            next.codes[i] = uint16_t(v);
        }
        *this = next;
    }
};

// Keep inactive target registers and hidden command bars out of comparisons.
// Older XP11 builds do not provide command bar visibility. In that case the
// corresponding FD mode must still be on before its guidance is reported.
template <class Ref> struct AFDSSource {
    std::array<Ref, AFDS::count> refs{};
    Ref fpa;
    void bind() {
        const string prefix = "sim/cockpit2/autopilot/";
        for (size_t i = 0; i < refs.size(); ++i)
            refs[i] = Ref(prefix + afdsPaths[i]);
        fpa = Ref(prefix + "fpa");
    }
    template <class Panel> void sample(Panel &d, float &verticalTarget) const {
        d.afds = {};
        for (size_t i = 0; i < refs.size(); ++i) {
            if (!refs[i].scalar())
                continue;
            if (i < AFDS::Throttle) {
                bool right = i >= AFDS::PitchR;
                auto fd = d.modes[right ? 28 : 1], bars = d.modes[right ? 31 : 30];
                if ((fd != 1 && fd != 2) || (bars != 1 && bars != 255))
                    continue;
            }
            if (i == AFDS::Hold && d.modes[25] != 2)
                continue;
            if (i == AFDS::Vnav && d.modes[6] != 2 && d.modes[26] != 2)
                continue;
            d.afds.observe(i, refs[i].get());
        }
        if (!d.fpa())
            return;
        // No stale V/S value can be treated as degrees, even for a zero target.
        d.dials &= uint8_t(~8u);
        verticalTarget = 0;
        if (d.confirmedFpa() && fpa.scalar()) {
            float degrees = float(fpa.get());
            if (d.targetValid(3, degrees)) {
                verticalTarget = degrees;
                d.dials |= 8;
            }
        }
    }
};
} // namespace crew
