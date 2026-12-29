#pragma once
#include "shared_systems.hpp"
#include <string_view>

namespace crew {
// Direct FF broken-component flags only. Targets are XP12 sensor effects,
// not FF setters. No aircraft-supplied path can become a write destination.
struct FFFaultFollow {
    struct Rule {
        unsigned first, last;
        const char *label;
        const char *xp;
    };
    static constexpr Rule rules[] = {
        {0, 0, "AOA L", "AOA"},
        {1, 1, "AOA R", "cop_AOA"},
        {2, 3, "Both ice detectors", "ice_detect"},
        {4, 4, "TAT pilot", "g_oat"},
        {4, 4, "TAT copilot", "tat_2"}
    };
    static_assert(std::string_view(damageNames[0]) == "AOABrokenL" &&
                  std::string_view(damageNames[1]) == "AOABrokenR" &&
                  std::string_view(damageNames[2]) == "IceDetectorBrokenL" &&
                  std::string_view(damageNames[3]) == "IceDetectorBrokenR" &&
                  std::string_view(damageNames[4]) == "TATBroken");
    static constexpr size_t count = std::size(rules);
    static int state(const Damage &d, const Rule &r) {
        if (!d.has(r.first) || !d.has(r.last)) return -1;
        return d.on(r.first) && d.on(r.last);
    }
    static constexpr size_t key(size_t i) {
        for (size_t j = 0; j < Failures::count; ++j)
            if (std::string_view(failureKeys[j]) == rules[i].xp) return j;
        return Failures::count;
    }
    struct Event {
        double since = -1;
        unsigned packets = 0;
    };
    std::array<Event, count> waiting{};
    std::array<bool, count> attempted{};
    Damage previous;
    bool paired = false;
    double packet = -1;
    unsigned writes = 0, skipped = 0;
    string message;
    void baseline() {
        previous = {};
        packet = -1;
        waiting = {};
    }
    // Called only after both opt in. Time is the local receive time of a
    // distinct motion frame. Drawing the same frame again cannot confirm it.
    template<class Apply>
    void sample(const Damage &src, const Damage &local, double received, Apply apply) {
        if (packet >= 0 && received == packet) return;
        if (packet < 0 || received < packet || received - packet >= .35) baseline();
        packet = received;
        unsigned rising = 0;
        for (const auto &r : rules)
            rising += state(previous,r) == 0 && state(src,r) == 1;
        if (rising > 2) {
            skipped += rising;
            waiting = {};
            previous = src;
            message = "Sensor burst ignored / check both aircraft";
            return;
        }
        for (size_t i = 0; i < count; ++i) {
            const auto &r = rules[i];
            auto &w = waiting[i];
            if (attempted[i] || state(src,r) != 1 || state(local,r) != 0 ||
                local.on(r.first) || local.on(r.last)) {
                w = {};
                continue;
            }
            if (state(previous,r) == 0) w = {received, 0};
            if (w.since < 0) continue;
            if (++w.packets < 3 || received - w.since < .5) continue;
            w = {};
            // Do not fight repairs or retry a rejected write. Rearm on the ground.
            attempted[i] = true;
            if (apply(key(i))) {
                ++writes;
                message = string("XP sensor effect / ") + r.label;
            } else {
                ++skipped;
                message = string("XP unchanged / check ") + r.label;
            }
        }
        previous = src;
    }
};
static_assert([] {
    for (size_t i = 0; i < FFFaultFollow::count; ++i)
        if (FFFaultFollow::key(i) == Failures::count) return false;
    return true;
}());
} // namespace crew
