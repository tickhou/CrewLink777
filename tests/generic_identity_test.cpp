#include "../src/identity.hpp"
#include <cassert>
#include <iostream>

using namespace crew;
namespace fs = std::filesystem;

template <class F> static void reject(F attempt) {
    try {
        attempt();
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("Incompatible generic aircraft accepted");
}

static string testAcf(const string &icao, int engines, const string &type = "JET_2SPOOL") {
    string data = "I\n1200 Version\nACF\n\nPROPERTIES_BEGIN\nP acf/_ICAO " + icao +
                  "\nP acf/_num_engn " + std::to_string(engines) +
                  "\nP acf/_user_can_fly 1\nP acf/_is_glider 0\nP acf/_is_helicopter 0\n"
                  "P acf/_is_seaplane 0\nP acf/_is_vtol 0\n";
    for (int i = 0; i < engines; ++i)
        data += "P _engn/" + std::to_string(i) + "/_type " + type + "\n";
    return data + "PROPERTIES_END\n";
}

static void testProfiles(const fs::path &dir) {
    auto acf = dir / "b738.acf";
    auto write = [&](const string &s) { std::ofstream(acf, std::ios::binary) << s; };
    auto read = [&] { return identifyGeneric(acf, "B738", 12, 2); };
    reject(read);
    const string twin = testAcf("B738", 2);
    write(twin);
    const auto id = read();
    assert(id.generic() && !id.ff() && id.version == "G2-" + definitionId(acf));
    assert(id.panelLabel().find("Generic / 2 engines") != string::npos);
    assert(!tryIdentifyOther(acf, "B738", "Other vendor", 12));
    reject([&] { identifyOther(acf, "B738", "Other vendor", 12); });
    auto stock = dir / "Aircraft" / "Laminar Research" / "Boeing 737-800" / "b738.acf";
    fs::create_directories(stock.parent_path());
    reject([&] { tryIdentifyOther(stock, "B738", "Alex Unruh", 12); });
    fs::copy_file(acf, stock);
    auto named = tryIdentifyOther(stock, "B738", "Alex Unruh", 12);
    assert(named && !named->generic());
    for (string model : {"SR22", "RV10"}) {
        const bool rv = model == "RV10";
        const auto folder = dir / "Aircraft" / "Laminar Research" /
                            (rv ? "Van's Aircraft RV-10" : "Cirrus SR22");
        const auto path = folder / (rv ? "RV-10.acf" : "Cirrus SR22.acf");
        const string author = rv ? "Rodrigo Fernandez" : "Rodrigo Fernandez P., Alex Unruh, Austin Meyer";
        fs::create_directories(folder);
        std::ofstream(path) << testAcf(model, 1, "RCP_INJ");
        auto plane = identifyOther(path, model, author, 12);
        assert(plane.stockGlassSingle() && plane.engineCount() == 1 && plane.checkXPNav());
        assert(!tryIdentifyOther(path, model, author, 11));
        assert(!tryIdentifyOther(path, model, "Other vendor", 12));
        assert(!tryIdentifyOther(path.parent_path() / "variant.acf", model, author, 12));
        reject([&] { Identity{model, plane.version, 11}.validate(); });
        reject([&] { plane.compatible(identifyGeneric(path, model, 12, 1)); });
    }
    reject([&] { id.compatible(*named); });
    reject([&] { named->compatible(id); });
    reject([&] { identifyGeneric(acf, "B737", 12, 2); });
    reject([&] { identifyGeneric(acf, "B738", 11, 2); });
    for (int n : {-1, 0, 1, 3, 4, 5})
        reject([&] { identifyGeneric(acf, "B738", 12, n); });
    for (auto icao : {"", "A", "B7378", "b738", "ZZZZ", "AA/B", "B77W", "B772", "B77L", "B77F", "777"})
        reject([&] { Identity{icao, id.version, 12}.validate(); });
    for (auto version : {"G0-0123456789ABCDEF", "G5-0123456789ABCDEF", "G2-0123456789abcdef",
                         "G2-0123456789ABCDE", "G2-0123456789ABCDEFF", "G2:0123456789ABCDEF"})
        reject([&] { Identity{"B738", version, 12}.validate(); });
    reject([&] { Identity{"B738", id.version, 11}.validate(); });
    reject([&] { id.compatible({"B738", "G1-" + definitionId(acf), 12}); });
    reject([&] { id.compatible({"B739", id.version, 12}); });
    // Both platforms use the same normalized identity, including across the read boundary.
    string longFile = twin + string(16383 - twin.size(), 'a') + "\n";
    write(longFile);
    auto lf = read();
    string crlf;
    for (auto c : longFile) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    write(crlf);
    lf.compatible(read());
    reject([&] { id.compatible(read()); });
    auto invalid = [&](const string &from, const string &to) {
        auto s = twin;
        s.replace(s.find(from), from.size(), to);
        write(s);
        reject(read);
    };
    invalid("1200", "1100");
    invalid("ACF", "OBJ");
    invalid("PROPERTIES_BEGIN", "");
    invalid("PROPERTIES_END", "");
    invalid("_num_engn 2", "_num_engn 2.0");
    invalid("_ICAO B738", "_ICAO B738\nP acf/_ICAO C172");
    invalid("_user_can_fly 1", "_user_can_fly 0");
    invalid("_is_helicopter 0", "_is_helicopter 1");
    invalid("_is_glider 0", "_is_glider 1");
    invalid("_is_vtol 0", "_is_vtol 1");
    invalid("_is_seaplane 0", "_is_seaplane 1");
    invalid("_engn/1/_type", "_engn/2/_type");
    invalid("_engn/1/_type JET_2SPOOL", "_engn/1/_type ELE");
    invalid("JET_2SPOOL", "JET_2SPOOL_extra");
    invalid("_user_can_fly 1", string(1, '\0'));
    for (auto item : {std::make_pair("L5", "RCP_CRB"), {"SR22", "RCP_INJ"}, {"BE9L", "TRB_FRE"},
                      {"SF50", "JET_2SPOOL"}, {"MD11", "JET_2SPOOL"}, {"B742", "JET_2SPOOL"}}) {
        string model = item.first;
        int count = model == "B742" ? 4 : model == "MD11" ? 3 : model == "BE9L" ? 2 : 1;
        write(testAcf(model, count, item.second));
        auto profile = identifyGeneric(acf, model, 12, count);
        assert(profile.generic() && !profile.ff() && profile.engineCount() == count);
        assert(profile.version == "G" + std::to_string(count) + "-" + definitionId(acf));
    }
}

int main() {
    auto dir = fs::temp_directory_path() / ("crewlink-generic-" + newCode());
    check(fs::create_directory(dir), "Cannot create identity test fixture");
    try {
        testProfiles(dir);
    } catch (...) {
        fs::remove_all(dir);
        throw;
    }
    fs::remove_all(dir);
    std::cout << "Generic XP12 ACF, 1-4 engines, CRLF, named profiles and unsupported variants passed\n";
}
