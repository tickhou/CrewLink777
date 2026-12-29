#include "../src/ff_state_fields.hpp"
#include <cassert>
#include <iostream>

using namespace crew;
using Fields = FFStateFields;
using Files = Fields::Files;

template <class F> static void rejects(F fn) {
    try {
        fn();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Expected incompatible FF fields to be rejected");
}

static void rejectApply(Files local, const Bytes &wire) {
    const auto before = local;
    rejects([&] { Fields::apply(local, wire); });
    assert(local == before);
}

static void change(string &s, const string &before, const string &after) {
    auto pos = s.find(before);
    assert(pos != string::npos);
    s.replace(pos, before.size(), after);
}

static string record(const string &label, int state, const string &time) {
    return "class>num=1.000000\ninfo>str=" + label + "\nstate>num=" + std::to_string(state) +
           ".000000\ntime>num=" + time + "\n";
}

static Files sample(bool captain) {
    auto mcp = record("MCP failure", captain ? 6 : 0, captain ? "-0.000001" : "215.993001");
    auto cb = record("CB short circuit example", captain ? 1 : 0, captain ? "0.000000" : "117.000000");
    auto spare = record("Separate alarm", 0, captain ? "11235388753.948370" : "30.000001");
    Files f;
    f["failures.state.ini"] = "; native save\n[failList]\n[failList/1]\n" + (captain ? cb : mcp) +
                              "[failList/2]\n" + (captain ? mcp : cb) + "[failList/3]\n" + spare;
    f["mcp.state.ini"] = (captain ? "ap>bool=1\n[mcp]\nalt>num=40000.000000\n"
                                  : "ap>bool=0\n[mcp]\nalt>num=900.000000\n") +
                         string("[mcp/fail]\n") + mcp;
    f["electrical.state.ini"] = string("[cb/example]\nstate>num=") + (captain ? "1.000000" : "0.000000") +
                                "\n[cb/example/fault]\n" + cb;
    f["interaction.state.ini"] = string("[ckpt]\nmcpFdLSwitch>num=") + (captain ? "1.000000" : "0.000000") +
                                 "\nlocal>num=77.000000\n[private]\npassword>str=local-secret\n";
    if (!captain)
        for (auto &item : f) {
            string crlf;
            for (char c : item.second)
                crlf += c == '\n' ? "\r\n" : string(1, c);
            item.second.swap(crlf);
        }
    f["BoeingFmc.state.ini"] = "local only";
    f["afds.state.ini"] = "other module";
    f["unknown_cpp.txt"] = "local private text";
    return f;
}

static void exerciseLoadAndSystems() {
    auto source = sample(true), local = sample(false);
    for (auto f : {&source, &local}) {
        const bool cap = f == &source;
        const string bit = cap ? "1" : "0", count = cap ? "2" : "1";
        auto &load = (*f)["gedw.state.ini"];
        load = "[seats]\necon>num=2.000000\n[seat/1]\nheight>num=" + bit + ".000000\n"
               "[pax]\necon>num=" + count + ".000000\n[pax/wgtEcon]\n; local comment " + bit +
               "\n1>num=178.000000\n" + (cap ? "2>num=212.000000\n" : "") +
               "[data/ld3Map]\n" + (cap ? "7>num=0.500000\n" : "2>num=1.000000\n") +
               "[door/L1]\nstatus>num=" + bit + ".000000\nmotion>num=0.000000\n"
               "[data]\nZFW>num=400000.000000\nfuel>num=10000.000000\ntotal>num=410000.000000\n"
               "[loaded]\npax>num=1.000000\n[paxConfig]\nmale>num=21" + bit + ".000000\n";
        if (!cap) {
            auto raw = load;
            load.clear();
            for (char c : raw)
                load += c == '\n' ? "\r\n" : string(1, c);
        }
        (*f)["tmcs.state.ini"] = "[AT]\nmode>num=" + count + ".000000\ntarget>num=0.300000\n";
        (*f)["cduModule.state.ini"] = "[cdu1]\nfmcConnectionStatus>num=" + count +
                                      ".000000\nactivePage>str=page-" + bit + "\n";
        (*f)["sensors.state.ini"] = "[sensors/pitotLeft]\nmechFail>bool=" + bit + "\nID>num=" + count +
                                    ".000000\n";
        (*f)["warning.state.ini"] = "[weu/isFailed/1]\n1>bool=" + bit +
                                    "\n[inhibit/landing]\nstate>bool=" + bit + "\n";
        (*f)["electrical.state.ini"] += "[battery/main]\ncharge>num=5" + bit +
                                         ".000000\nrequestToken>num=876" + bit + ".000000\n";
        (*f)["service.state.ini"] = "[service/fuel]\nstatus>bool=0\ncallMade>bool=0\n"
                                    "[service/fuel/current]\n1>num=900" + bit + ".000000\n";
        (*f)["transponder.state.ini"] = "[xpndr/1]\nalt>num=32" + bit + ".000000\ncode>num=210" +
                                        bit + ".000000\nmodeXP>num=" + count + ".000000\n";
        (*f)["radios.state.ini"] = "[vhfTransceiver1]\n1>num=121" + bit +
                                   "00.000000\n4>bool=" + bit + "\n";
        for (auto name : {"camera", "options", "audioPanels", "navigraph", "cpdlc", "crew"})
            (*f)[string(name) + ".state.ini"] = "private local setting " + bit;
    }
    auto original = local;
    auto wire = Fields::encode(source);
    auto s = Fields::apply(local, wire);
    assert(s.changedValues > 10 && Fields::encode(local) == wire);
    auto &loaded = local.at("gedw.state.ini");
    assert(loaded.find("height>num=0.000000\r\n") != string::npos);
    assert(loaded.find("male>num=210.000000\r\n") != string::npos);
    assert(loaded.find("; local comment 0\r\n") != string::npos);
    assert(loaded.find("2>num=212.000000\r\n") != string::npos);
    assert(loaded.find("7>num=0.500000\r\n") != string::npos);
    assert(loaded.find("2>num=1.000000") == string::npos);
    assert(local.at("cduModule.state.ini").find("activePage>str=page-0") != string::npos);
    assert(local.at("sensors.state.ini").find("mechFail>bool=1\nID>num=1.000000") != string::npos);
    assert(local.at("warning.state.ini").find("[inhibit/landing]\nstate>bool=0") != string::npos);
    assert(local.at("electrical.state.ini").find("51.000000\nrequestToken>num=8760") != string::npos);
    assert(local.at("transponder.state.ini").find("321.000000\ncode>num=2100.000000\nmodeXP>num=1") !=
           string::npos);
    assert(local.at("radios.state.ini").find("121100.000000\n4>bool=0") != string::npos);
    for (auto name : {"camera", "options", "audioPanels", "navigraph", "cpdlc", "crew"}) {
        auto file = string(name) + ".state.ini";
        assert(local.at(file) == original.at(file));
    }
    assert(!Fields::apply(local, wire).changedValues);
    Fields::apply(local, Fields::encode(original));
    assert(Fields::encode(local) == Fields::encode(original));
    for (auto pair : {std::pair{"motion>num=0", "motion>num=1"}, {"410000", "460000"},
                      {"pax>num=1.000000", "pax>num=0.500000"}, {"2>num=212", "3>num=212"},
                      {"7>num=0.500000", "0>num=0.500000"}, {"7>num=0.500000", "7>num=0.500000\n7>num=1.000000"},
                      {"2>num=212", "2>num=9999"}, {"econ>num=2", "econ>num=1"}}) {
        auto copy = source;
        change(copy["gedw.state.ini"], pair.first, pair.second);
        rejects([&] { Fields::encode(copy); });
        rejectApply(copy, wire);
    }
    auto disabled = original;
    change(disabled["service.state.ini"], "callMade>bool=0", "callMade>bool=1");
    rejectApply(disabled, wire);
    auto differentCabin = original;
    change(differentCabin["gedw.state.ini"], "econ>num=2", "econ>num=3");
    rejectApply(differentCabin, wire);
    rejectApply(original, wire.substr(0, wire.size() - 1));
    auto malformed = wire;
    int64_t invalid = 1000000000;
    std::memcpy(malformed.data() + malformed.size() - sizeof(invalid), &invalid, sizeof(invalid));
    rejectApply(original, malformed);
    std::cout << "FF load tables, fuel and weight checks, avionics, service isolation and rollback passed\n";
}

static void synthetic() {
    auto source = sample(true), local = sample(false);
    auto wire = Fields::encode(source);
    auto stats = Fields::inspect(wire);
    assert(stats.failures == 3 && stats.active == 2 && stats.aliases == 2 && stats.values == 4 &&
           stats.modules == 4);
    for (auto text : {"MCP failure", "failure", "private", "local-secret", ".ini", "example"})
        assert(wire.find(text) == string::npos);
    auto begin = local;
    auto before = Fields::encode(local);
    assert(Fields::inspect(before).active == 0 && wire != before);
    change(local["interaction.state.ini"], "77.000000", "31.000000");
    change(local["interaction.state.ini"], "local-secret", "stays-local");
    local["unknown_cpp.txt"] = "not a transmitted file";
    assert(Fields::encode(local) == before);
    Fields::apply(local, wire);
    assert(Fields::encode(local) == wire);
    assert(local.at("failures.state.ini").find("[failList/1]\r\nclass>num=1.000000\r\ninfo>str=MCP") !=
           string::npos);
    assert(local.at("mcp.state.ini").find("state>num=6.000000\r\ntime>num=-0.000001\r\n") != string::npos);
    assert(local.at("electrical.state.ini").find("time>num=0.000000\r\n") != string::npos);
    assert(local.at("mcp.state.ini").find("alt>num=40000.000000\r\n") != string::npos);
    assert(local.at("interaction.state.ini").find("local>num=31.000000") != string::npos);
    assert(local.at("interaction.state.ini").find("stays-local") != string::npos);
    assert(local.at("unknown_cpp.txt") == "not a transmitted file");
    auto applied = local;
    Fields::apply(local, wire);
    assert(applied == local);
    Fields::apply(local, before);
    assert(Fields::encode(local) == before && local.at("mcp.state.ini") == begin.at("mcp.state.ini"));

    for (size_t len = 0; len < wire.size(); ++len)
        rejectApply(begin, wire.substr(0, len));
    rejectApply(begin, wire + "extra");
    auto mutant = wire;
    mutant[10] ^= 1; // different schema
    rejectApply(begin, mutant);
    int64_t outside = 2000000; // selector permits exactly 0 or 1
    mutant = wire;
    std::memcpy(mutant.data() + mutant.size() - sizeof(outside), &outside, sizeof(outside));
    rejectApply(begin, mutant);
    outside = 500000; // a switch cannot be half a detent
    std::memcpy(mutant.data() + mutant.size() - sizeof(outside), &outside, sizeof(outside));
    rejectApply(begin, mutant);
    mutant = wire;
    outside = INT64_MIN;
    std::memcpy(mutant.data() + 42, &outside, sizeof(outside)); // invalid first timer
    rejectApply(begin, mutant);
    auto other = begin;
    other.erase("interaction.state.ini");
    rejectApply(other, wire);
    other = begin;
    change(other["failures.state.ini"], "Separate alarm", "Unknown alarm");
    rejectApply(other, wire);
    other = begin;
    change(other["mcp.state.ini"], "215.993001", "215.993002");
    rejects([&] { Fields::encode(other); });
    other = begin;
    change(other["mcp.state.ini"], "[mcp/fail]", "[local/options]");
    rejects([&] { Fields::encode(other); });
    other = source;
    change(other["failures.state.ini"], "Separate alarm", "MCP failure");
    rejects([&] { Fields::encode(other); });
    other = source;
    change(other["mcp.state.ini"], "ap>bool=1", "ap>bool=2");
    rejects([&] { Fields::encode(other); });
    other = source;
    change(other["mcp.state.ini"], "40000.000000", "40000.000000\nalt>num=40000.000000");
    rejects([&] { Fields::encode(other); });
    for (auto bad : {"1e100000", "nan", "1.00000x", "1.000000\rhidden", "9000000000000.000001",
                     "1.000.00", "1.0000001", "-.000000", ""}) {
        auto f = source;
        change(f["failures.state.ini"], "11235388753.948370", bad);
        rejects([&] { Fields::encode(f); });
    }
    // A ground snapshot must leave unrelated private, mechanical and
    // third-party fields local even when a peer sends different data.
    auto capt = sample(true), fo = sample(false);
    for (auto p : {&capt, &fo}) {
        bool remote = p == &capt;
        string bit = remote ? "1" : "0";
        (*p)["service.state.ini"] =
            "[ground/chocks]\nmotion>num=0.000000\noverride>bool=0\nstatus>num=" + bit +
            ".000000\nname>str=personal-" + bit + "\n[ground/gpu2Avail]\nmotion>num=0.000000\n"
            "override>bool=0\nuse3dparty>bool=1\nstatus>num=" + bit +
            ".000000\n[service/fuel]\nstatus>bool=0\n";
        (*p)["efb.state.ini"] = "efb1Brt>num=0.500000\nefb1pageKey>str=secret-" + bit +
                               "\n[efb1State]\non>bool=" + bit + "\n";
        (*p)["pushback.state.ini"] = "local tug " + bit;
    }
    auto extended = Fields::encode(capt);
    assert(extended.find("personal") == string::npos && extended.find("secret-") == string::npos);
    Fields::apply(fo, extended);
    auto &service = fo.at("service.state.ini");
    assert(service.find("status>num=1.000000\nname>str=personal-0") != string::npos);
    assert(service.find("use3dparty>bool=1\nstatus>num=0.000000") != string::npos);
    assert(fo.at("pushback.state.ini") == "local tug 0" &&
           fo.at("efb.state.ini").find("secret-0\n[efb1State]\non>bool=1") != string::npos);
    for (auto pair : {std::pair{"motion>num=0", "motion>num=1"}, {"status>bool=0", "status>bool=1"},
                      {"status>num=1", "status>num=2"}, {"override>bool=0", "override>bool=2"}}) {
        auto edited = capt;
        change(edited["service.state.ini"], pair.first, pair.second);
        rejects([&] { Fields::encode(edited); });
        rejectApply(edited, extended);
    }
    std::cout << "Ground and EFB whitelist, private state, motion and active service guards passed\n";
    for (auto &n : Fields::names())
        assert(n.find_first_of("/\\") == string::npos && n.find("BoeingFmc") == string::npos &&
               n.find("afds") == string::npos && n.find("_cpp") == string::npos);
}

// Flip the first alarm in each native alias table, in memory only. Each
// subsystem and its master must agree again after applying and then undoing.
static void exerciseNativeAliases(const Files &original) {
    auto source = original;
    for (auto name : {"mcp.state.ini", "electrical.state.ini", "hydraulics.state.ini"}) {
        auto &sub = source.at(name);
        auto pos = sub.find("\ninfo>str=");
        assert(pos != string::npos);
        auto label = sub.substr(pos, sub.find_first_of("\r\n", pos + 1) - pos);
        // Hydraulic heat exchangers can reference one master twice.
        for (auto data : {&sub, &source.at("failures.state.ini")}) {
            auto info = data->find(label);
            assert(info != string::npos);
            for (; info != string::npos; info = data->find(label, info + 1)) {
                if (data->find_first_of("\r\n", info + 1) != info + label.size())
                    continue;
                auto state = data->find("\nstate>num=", info), timer = data->find("\ntime>num=", info);
                assert(state < timer && timer < data->find("\n[", info));
                auto timeStart = timer + string("\ntime>num=").size();
                data->replace(timeStart, data->find_first_of("\r\n", timeStart) - timeStart, "-0.500000");
                auto stateStart = state + string("\nstate>num=").size();
                data->replace(stateStart, data->find_first_of("\r\n", stateStart) - stateStart, "1.000000");
            }
        }
    }
    auto wire = Fields::encode(source);
    assert(Fields::inspect(wire).active >= 3);
    auto copy = original;
    Fields::apply(copy, wire);
    assert(copy == source);
    Fields::apply(copy, Fields::encode(original));
    assert(copy == original);
}

// Optional arguments are read-only paths to the two supported native saves.
// No FF files are shipped with these tests or written to the original folder.
int main(int argc, char **argv) {
    synthetic();
    exerciseLoadAndSystems();
    std::map<size_t, Files> previous;
    for (int i = 1; i < argc; ++i) {
        Files local;
        for (auto &name : Fields::names())
            local.emplace(name, FFCheck::readSaved(std::filesystem::path(argv[i]) / name));
        auto wire = Fields::encode(local);
        auto s = Fields::inspect(wire);
        assert((s.failures == 1217 || s.failures == 1225 || s.failures == 1226) && s.aliases == 150 &&
               s.modules == Fields::names().size() && s.values >= 2600 && wire.size() < 65536);
        auto original = local;
        Fields::apply(local, wire);
        assert(local == original);
        exerciseNativeAliases(original);
        for (auto &other : previous) {
            if (other.first == s.failures) {
                auto copy = other.second;
                Fields::apply(copy, wire);
                assert(Fields::encode(copy) == wire);
                auto reverse = original;
                auto otherWire = Fields::encode(other.second);
                Fields::apply(reverse, otherWire);
                assert(Fields::encode(reverse) == otherWire);
                std::cout << "Cross-save verified, same FF model\n";
            } else {
                rejectApply(other.second, wire);
                std::cout << "Different model rejected\n";
            }
        }
        previous.emplace(s.failures, original);
        std::cout << s.failures << " failures, " << s.aliases << " aliases, " << s.values << " values, "
                  << s.modules << " modules, " << wire.size() << " bytes\n";
    }
    std::cout << "FF state fields OK\n";
}
