#include "../src/model.hpp"
#include <iostream>
#include <limits>
#include <set>
#include <unordered_map>

// Simulate XPLM lookup without installing an SDK, loading FF or launching XP.
using XPLMCommandRef = const int *;
static std::unordered_map<std::string, XPLMCommandRef> registry;
static XPLMCommandRef XPLMFindCommand(const char *name) {
    auto it = registry.find(name);
    return it == registry.end() ? nullptr : it->second;
}
#include "../src/ff_binding.hpp"

using namespace crew;
static void expect(bool ok, const char *what) {
    if (!ok)
        throw std::runtime_error(what);
}

int main() {
    const auto states = fields();
    const auto keys = actions();
    const size_t total = states.size() + keys.size();
    std::unordered_map<string, size_t> id;
    std::set<string> unique;
    for (size_t i = 0; i < states.size(); ++i) {
        const auto &d = states[i];
        expect(id.emplace(d.label, i).second && unique.insert(d.path).second, "duplicate state");
        expect(d.lo <= d.hi && d.valid(d.lo) && d.valid(d.hi), "invalid state bounds");
    }
    for (size_t i = 0; i < keys.size(); ++i) {
        const auto &key = keys[i];
        expect(id.emplace(key.path, states.size() + i).second, "duplicate key");
        expect(key.path.find("_set_") == string::npos, "no event hook on absolute targets");
        for (auto unsafe : {"xpndrIdent", "xpndrMode", "Fire", "Erase", "Jetisson", "Mic", "efb", "aud"})
            expect(key.path.find(unsafe) == string::npos, "unexpected remote action");
    }
    expect(states.size() < 256 && states[6].label == "FLAPS" && states[7].label == "SPOILER" &&
               states[8].label == "FLAPS XP" && states[9].label == "SPOILER XP" &&
               states[states.size() - 5].label == "beacon_on" && states.back().label == "fasten_seat_belts",
           "stable FF state slots and snapshot budget");
    expect(keys[0].label == "MCP Lnav" && keys[15].label == "MCP VsFpa" && keys[16].label == "MCP Hdg +" &&
               keys[23].label == "MCP Vs -",
           "stable MCP button slots");

    const string prefix = "1-sim/command/";
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    int handles[8]{};
    size_t nTargets = 0;
    std::set<string> selectors;
    for (const auto &s : ffSelectors) {
        expect(selectors.insert(s.name).second, "unique selector mapping");
        const auto &d = states.at(id.at(s.name));
        expect(d.discrete && d.lo == s.first && d.hi == s.last && !d.valid(s.first - 1) &&
                   !d.valid(s.last + 1) && !d.valid(s.first + .5f),
               "wire range must match allowed detents");
        expect(s.last > s.first && s.last - s.first < 8, "selector size");
        auto command = [&](int i) { return prefix + s.name + "_set_" + std::to_string(i); };
        registry.clear();
        expect(!FFDetents::discover(d).available(), "empty set of commands");
        for (int i = s.first; i <= s.last; ++i)
            registry[command(i)] = &handles[i - s.first];
        auto bound = FFDetents::discover(d);
        expect(bound.available(), "complete set of commands");
        for (int i = s.first; i <= s.last; ++i) {
            const int other = i == s.first ? s.last : s.first;
            expect(!bound.target(i, i), "no duplicate command");
            expect(bound.target(other, i) == &handles[i - s.first], "exact signed position");
            registry.erase(command(i));
            expect(!FFDetents::discover(d).available(), "hole in set");
            registry[command(i)] = &handles[i - s.first];
            nTargets++;
        }
        registry[command(s.first)] = registry[command(s.last)];
        expect(!FFDetents::discover(d).available(), "aliased commands");
        for (auto bad : {float(s.last + 1), float(s.first - 1), infinity, -infinity, nan}) {
            expect(!bound.target(s.first, bad) && !bound.target(bad, s.first), "invalid target or feedback");
            expect(!bound.observe(bad, 1), "invalid sample");
        }
        expect(!bound.target(s.first, s.first + .5f), "never round an incoming target");
        expect(!bound.observe(s.first, 2) && !bound.observe(s.first, 2.03) &&
                   !bound.observe(s.first + .5f, 2.04) && !bound.observe(s.first, 2.07) &&
                   bound.observe(s.first, 2.13),
               "reject transient detents, including the initial reading");
        expect(!bound.observe(s.last, 2.15) && bound.observe(s.last, 2.21) && !bound.observe(s.last, 1.0) &&
                   !bound.observe(s.last, nan),
               "stable readback and time discontinuity");
    }
    expect(!FFDetents{}.target(0, 1) && !FFDetents{}.observe(1, 1), "unbound selector");
    for (auto name : {"apuSwitch", "cutoffLeftLever", "eecStartRightSwitch", "standbyPowerSwitch", "FO BARO",
                      "windowHandleLeft", "cptMapLightRotary"})
        expect(!ffSelector(name), "never infer detents for momentary, gated or unrelated controls");

    auto mask = [&](std::initializer_list<string> available) {
        Bytes common(total, 0);
        for (const auto &key : available)
            common.at(id.at(key)) = 1;
        preferFFControls(states, keys, common);
        return common;
    };
    auto active = [&](const Bytes &common, const string &key) { return bool(common.at(id.at(key))); };
    Bytes all(total, 1);
    preferFFControls(states, keys, all);
    auto again = all;
    preferFFControls(states, keys, again);
    expect(all == again, "idempotent filtering");
    std::set<string> animations;
    for (size_t i = 0; i < keys.size(); ++i)
        if (all[states.size() + i] && !keys[i].button.empty())
            expect(animations.insert(keys[i].button).second, "one press per animation");
    for (auto &s : ffSelectors)
        expect(active(all, s.name) && (!*s.xp || !active(all, s.xp)), "FF state preferred over XP");
    size_t nPairs = 0;
    ffStepPairs([&](const string &base, const char *kind, const string &primary, const string &secondary) {
        auto plus = prefix + base + kind + "+", minus = prefix + base + kind + "-";
        auto justPlus = mask({plus});
        auto both = mask({plus, minus});
        expect(!active(justPlus, plus) && active(both, plus) && active(both, minus),
               "require both directions");
        for (const auto &state : {primary, secondary}) {
            if (state.empty())
                continue;
            auto absolute = mask({plus, minus, state});
            expect(active(absolute, state) && !active(absolute, plus) && !active(absolute, minus),
                   "state suppresses relative keys on both sides");
        }
        nPairs++;
    });
    for (auto part : {"Alt", "Spd"}) {
        auto legacy = prefix + "mcp" + part + "Push_button", native = prefix + "mcp" + part + "Rotary_push";
        expect(!active(all, legacy) && active(all, native) && active(mask({legacy}), legacy),
               "one speed/altitude intervention");
    }
    auto leftOnly = mask({"cptHsiModeSwitch", "CAPT MAP MODE", "FO MAP MODE"});
    expect(!active(leftOnly, "CAPT MAP MODE") && active(leftOnly, "FO MAP MODE"), "independent seats");
    std::cout << "FF profiles: " << states.size() << " states, " << keys.size() << " commands, "
              << selectors.size() << " detent candidates, " << nTargets << " targets, " << nPairs
              << " directional pairs. Mocked bindings and control masks passed.\n";
}
