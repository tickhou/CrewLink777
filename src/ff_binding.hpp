#pragma once
#include "model.hpp"
#include <array>
#include <cmath>

// XPLMUtilities.h is supplied by sim.hpp. The profile test supplies a small
// in-memory command registry using the same find-only API.
namespace crew {
// FF's maintained pushbuttons can already be at 1 before an OFF click.
// Some builds show an extra stroke to 1.5. Others only show the changed
// endpoint. Consume one click for the whole stroke, never one per crossing.
struct FFLatchPress {
    int rest = -1, candidate = -1;
    double since = 0;
    bool fired = false;
    bool observe(double value, double t) {
        if (!(value >= 0 && value <= 1.51) || !std::isfinite(t)) {
            *this = {};
            return false;
        }
        if (value != 0 && value != 1) {
            candidate = -1;
            if (value > 1.12 && rest >= 0 && !fired)
                return fired = true;
            return false;
        }
        if (candidate != value || t < since) {
            since = t;
            candidate = int(value);
            return false;
        }
        if (t - since < .05)
            return false;
        bool pressed = !fired && rest >= 0 && rest != candidate;
        fired = false;
        rest = candidate;
        return pressed;
    }
};
struct FFDetents {
    // Only for a maintained, unguarded button with position feedback. A
    // single toggle serves both directions, with exactly one outstanding
    // press and a mandatory binary readback before any reversal.
    static FFDetents discoverLatch(const Datum &d) {
        if (!ffLatch(d.label) || d.guard || !d.discrete || d.lo != 0 || d.hi != 1 ||
            d.path != "1-sim/ckpt/" + d.label + "/stat" || !d.alternate.empty())
            return {};
        static constexpr FFSelector binary{"", 0, 1};
        auto prefix = "1-sim/command/" + d.label;
        auto off = XPLMFindCommand((prefix + "_set_0").c_str());
        auto on = XPLMFindCommand((prefix + "_set_1").c_str());
        FFDetents out;
        if (off && on && off != on) {
            out.commands[0] = off;
            out.commands[1] = on;
        } else {
            auto press = XPLMFindCommand((prefix + "_button").c_str());
            if (!press)
                press = XPLMFindCommand((prefix + "_trigger").c_str());
            if (!press || press == off || press == on)
                return {};
            out.plus = out.minus = press;
        }
        out.selector = &binary;
        return out;
    }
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

    // Fallback for a bounded selector exposing animation plus two step
    // commands. Never infer a cyclic or a continuous knob's position.
    static FFDetents discoverSteps(const Datum &d) {
        FFDetents out;
        auto spec = ffSelector(d.label);
        if (!spec || !spec->steps || !d.discrete || d.lo != spec->first || d.hi != spec->last ||
            d.path != "1-sim/ckpt/" + d.label + "/stat")
            return {};
        auto prefix = "1-sim/command/" + d.label + "_switch";
        auto plus = XPLMFindCommand((prefix + "+").c_str());
        auto minus = XPLMFindCommand((prefix + "-").c_str());
        if (!plus || !minus || plus == minus)
            return {};
        out.selector = spec;
        out.plus = plus;
        out.minus = minus;
        return out;
    }
    bool available() const { return selector != nullptr; }
    bool stepped() const { return plus != nullptr; }
    bool toggled() const { return stepped() && plus == minus; }
    bool busy() const { return pending; }
    void reset() { pending = waiting = sampling = false; }
    void request(float v, double t) {
        if (!stepped() || !valid(v))
            return;
        if (!pending) {
            // Allow one full sweep and a return, including on a two-position
            // switch. Successive requests cannot refill this movement budget.
            budget = 2 * (selector->last - selector->first);
            deadline = t + .55;
            waiting = false;
        }
        desired = v;
        pending = true;
    }
    // Only one physical click can be outstanding. Require the next stable
    // animation detent before sending another. A silent switch stops here.
    XPLMCommandRef advance(float v, bool stable, double t, bool &failed) {
        failed = false;
        if (!pending)
            return nullptr;
        auto stop = [&]() {
            pending = waiting = false;
            failed = true;
            return XPLMCommandRef{};
        };
        if (t > deadline)
            return stop();
        if (!stable || !valid(v))
            return nullptr;
        if (waiting) {
            // A reversal may target the old reading while the preceding
            // command is still in flight. Wait for that detent first.
            if (v == previous)
                return nullptr;
            if (v != expected)
                return stop();
        }
        if (v == desired) {
            pending = waiting = false;
            return nullptr;
        }
        if (!budget)
            return stop();
        --budget;
        waiting = true;
        previous = v;
        expected = v + (v < desired ? 1.f : -1.f);
        deadline = t + .55;
        return v < desired ? plus : minus;
    }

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
        if (stepped() || !valid(requested) || !(actual >= selector->first && actual <= selector->last) ||
            actual == requested)
            return nullptr;
        return commands[int(requested) - selector->first];
    }

  private:
    bool valid(float v) const {
        return selector && v >= selector->first && v <= selector->last && v == std::round(v);
    }
    XPLMCommandRef plus = nullptr, minus = nullptr;
    float desired = 0, previous = 0, expected = 0;
    double deadline = 0;
    int budget = 0;
    bool waiting = false, pending = false;
    const FFSelector *selector = nullptr;
    std::array<XPLMCommandRef, 8> commands{};
    float sample = 0;
    double since = 0;
    bool sampling = false;
};
} // namespace crew
