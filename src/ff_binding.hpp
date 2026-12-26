#pragma once
#include "model.hpp"
#include <array>
#include <cmath>

// XPLMUtilities.h is supplied by sim.hpp. The profile test supplies a small
// in-memory command registry using the same find-only API.
namespace crew {
struct FFDetents {
    static FFDetents discover(const Datum &d) {
        auto spec = ffSelector(d.label);
        if (!spec || !d.discrete || d.lo != spec->first || d.hi != spec->last ||
            d.path != "1-sim/ckpt/" + d.label + "/stat")
            return {};
        FFDetents out;
        int count = spec->last - spec->first + 1;
        if (count < 2 || count > int(out.commands.size()))
            return {};
        auto prefix = "1-sim/command/" + d.label + "_set_";
        for (int i = 0; i < count; ++i) {
            auto cmd = XPLMFindCommand((prefix + std::to_string(spec->first + i)).c_str());
            if (!cmd)
                return {};
            for (int j = 0; j < i; ++j)
                if (cmd == out.commands[j])
                    return {};
            out.commands[i] = cmd;
        }
        out.selector = spec;
        return out;
    }

    bool available() const { return selector != nullptr; }

    // Never turn a fractional animation sample into a detent. A click can
    // cross several exact positions before the lever settles.
    bool observe(float value, double t) {
        if (!valid(value) || !std::isfinite(t)) {
            sampling = false;
            return false;
        }
        if (!sampling || sample != value || t < since) {
            sample = value;
            since = t;
            sampling = true;
            return false;
        }
        return t - since >= .05;
    }

    // Absolute requests can supersede an earlier movement in progress. A
    // bad readback or out-of-range remote value cannot index the table.
    XPLMCommandRef target(double actual, float requested) const {
        if (!valid(requested) || !(actual >= selector->first && actual <= selector->last) ||
            actual == requested)
            return nullptr;
        return commands[int(requested) - selector->first];
    }

  private:
    bool valid(float v) const {
        return selector && v >= selector->first && v <= selector->last && v == std::round(v);
    }
    const FFSelector *selector = nullptr;
    std::array<XPLMCommandRef, 8> commands{};
    float sample = 0;
    double since = 0;
    bool sampling = false;
};
} // namespace crew
