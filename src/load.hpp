#pragma once
#include "link.hpp"
#include <numeric>
namespace crew {
using Slots = std::array<float, 9>;
inline float sumKg(const Slots &v) {
    return std::accumulate(v.begin(), v.end(), 0.f);
}
inline float maximumGap(const Slots &a, const Slots &b) {
    float d = 0;
    for (unsigned i = 0; i < a.size(); ++i)
        d = std::max(d, std::abs(a[i] - b[i]));
    return d;
}
struct Load {
    bool valid = false, parked = false, stationMode = false;
    float empty = 0, payload = 0, cg = 0, mac = -1;
    Slots tanks{}, stations{};
    uint32_t layout = 0;
    void write(Writer &w) const {
        w.u8(valid);
        if (!valid)
            return;
        w.u8(parked);
        w.u8(stationMode);
        w.u32(layout);
        for (auto v : {empty, payload, cg, mac})
            w.f(v);
        for (auto v : tanks)
            w.f(v);
        if (stationMode)
            for (auto v : stations)
                w.f(v);
    }
    static Load read(Reader &r) {
        Load x;
        auto flag = [&]() {
            auto b = r.u8();
            check(b <= 1, "Invalid load flag");
            return b != 0;
        };
        x.valid = flag();
        if (!x.valid)
            return x;
        x.parked = flag();
        x.stationMode = flag();
        x.layout = r.u32();
        x.empty = r.f(75000, 230000);
        x.payload = r.f(0, 160000);
        x.cg = r.f(-5, 5);
        x.mac = r.f(-1, 100);
        for (auto &v : x.tanks)
            v = r.f(0, 160000);
        if (x.stationMode)
            for (auto &v : x.stations)
                v = r.f(0, 160000);
        return x;
    }
    bool consistent(float gross, float fuel) const {
        if (!valid ||
            !(empty >= 75000 && empty <= 230000 && payload >= 0 && payload <= 160000 && std::abs(cg) <= 5))
            return false;
        if (!(fuel >= 0 && fuel <= 170000 && std::abs(gross - empty - payload - fuel) < 100 &&
              std::abs(fuel - sumKg(tanks)) < 5))
            return false;
        if (stationMode && !(std::abs(payload - sumKg(stations)) < 5))
            return false;
        for (auto v : tanks)
            if (!(v >= 0 && v <= 160000))
                return false;
        for (auto v : stations)
            if (!(v >= 0 && v <= 160000))
                return false;
        return true;
    }
};
struct LoadLimits {
    float gross = 0;
    Slots tanks{}, stations{};
    uint32_t layoutId() const {
        if (!(gross > 0))
            return 0;
        // Equal totals can hide a different tank or station layout.
        // Fingerprint capacities in tenths of a kg, in simulator slot order.
        uint32_t id = 2166136261u;
        for (auto slots : {&tanks, &stations})
            for (float v : *slots)
                id = (id ^ uint32_t(std::lround(v * 10))) * 16777619u;
        return id ? id : 1;
    }
    bool accepts(const Load &x, float total, bool perStation) const {
        if (!(gross > 0 && total <= gross && std::abs(x.cg) <= 3.0f))
            return false;
        for (unsigned i = 0; i < tanks.size(); i++) {
            if (!(x.tanks[i] <= tanks[i] + .25f))
                return false;
            if (perStation && !(x.stations[i] <= stations[i] + .25f))
                return false;
        }
        return true;
    }
};
} // namespace crew
