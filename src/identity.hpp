#pragma once
#include "link.hpp"
#include <filesystem>
#include <fstream>
#include <optional>
#include <string_view>

namespace crew {
inline Bytes fingerprint(const Bytes &input) {
    Bytes result(32, 0);
    crypto_blake2b(reinterpret_cast<uint8_t *>(result.data()), result.size(), octets(input), input.size());
    return result;
}

inline bool genericModel(const string &model) {
    // Keep the entire 777 family out of the fallback, even for other vendors.
    return model.size() >= 2 && model.size() <= 4 && model != "ZZZZ" &&
           model.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == string::npos &&
           model.rfind("B77", 0) != 0 && model.rfind("777", 0) != 0;
}

struct Identity {
    string model, version;
    int xp = 0;
    bool ff() const { return model == "B772" || model == "B77W"; }
    bool generic() const {
        return !ff() && version.size() == 19 && version[0] == 'G' && version[1] >= '1' &&
               version[1] <= '4' && version[2] == '-';
    }
    string versionLabel() const {
        validate();
        if (!ff())
            return version;
        auto part = [&](size_t i) { return std::to_string(std::stoi(version.substr(i, 2))); };
        return part(0) + "." + part(2) + "." + part(4);
    }
    string panelLabel() const {
        if (generic()) {
            validate();
            return model + "    /    XP 12    /    Generic / " + std::to_string(engineCount()) +
                   (engineCount() == 1 ? " engine" : " engines");
        }
        return model + "    /    XP " + std::to_string(xp) +
               (ff() ? "    /    FlightFactor " : "    /    ") + versionLabel();
    }
    bool glass() const { return model == "C172" && version.rfind("C172G-", 0) == 0; }
    bool stockGlassSingle() const { return !generic() && (model == "SR22" || model == "RV10"); }
    bool checkXPNav() const { return generic() || stockGlassSingle(); }
    int engineCount() const {
        if (generic()) return version[1] - '0';
        return (model == "C172" || stockGlassSingle()) ? 1 : 2;
    }
    void validate() const {
        check(xp == 11 || xp == 12, "Requires XP11.50+ or XP12");
        if (ff()) {
            check(model == "B772" || xp == 12, "FF 77W requires XP12");
            check(version.size() == 6 && version[0] == '0' && version[1] == '2' &&
                      version.find_first_not_of("0123456789") == string::npos,
                  "FF777 v2 version unavailable");
            return;
        }
        if (generic()) {
            check(xp == 12 && genericModel(model) &&
                      version.find_first_not_of("0123456789ABCDEF", 3) == string::npos,
                  "Invalid generic aircraft profile");
            return;
        }
        check(model == "B738" || (model == "A333" && xp == 12) || model == "C172" || model == "BE58" ||
                  model == "A321" || (xp == 12 && stockGlassSingle()),
              "No profile for this aircraft");
        const string prefix = model == "C172" ? (glass() ? "C172G-" : "C172S-") : model + "-";
        check(version.rfind(prefix, 0) == 0 && version.size() == prefix.size() + 16 &&
                  version.find_first_not_of("0123456789ABCDEF", prefix.size()) == string::npos,
              "Invalid aircraft build ID");
    }
    void compatible(const Identity &peer) const {
        validate();
        peer.validate();
        if (model != peer.model)
            throw std::runtime_error("Match model / local " + model + " / peer " + peer.model);
        check(ff() || xp == peer.xp, "Use the same XP major version");
        check(generic() == peer.generic(), "Match the aircraft profile on both computers");
        if (ff() && version != peer.version)
            throw std::runtime_error("Match FF / local " + versionLabel() + " / peer " + peer.versionLabel());
        check(version == peer.version, "Match aircraft build and avionics");
    }
};

// Fingerprint only the local aircraft definition, excluding OS-specific line
// endings. No filenames, paths, livery, or aircraft content go to the other seat.
inline string definitionId(const std::filesystem::path &path, string *normalized = nullptr) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    std::streamoff remaining = file.tellg();
    check(file && remaining > 0 && remaining <= 32 * 1024 * 1024, "Cannot read aircraft definition");
    file.seekg(0);
    if (normalized) {
        normalized->clear();
        normalized->reserve(size_t(remaining));
    }
    crypto_blake2b_ctx ctx;
    crypto_blake2b_init(&ctx, 32);
    std::array<uint8_t, 16384> buf;
    while (remaining > 0) {
        const auto n = std::min<std::streamoff>(remaining, buf.size());
        check(bool(file.read(reinterpret_cast<char *>(buf.data()), n)), "Incomplete aircraft definition");
        auto end = std::remove(buf.begin(), buf.begin() + n, uint8_t('\r'));
        crypto_blake2b_update(&ctx, buf.data(), size_t(end - buf.begin()));
        if (normalized)
            normalized->append(reinterpret_cast<const char *>(buf.data()), size_t(end - buf.begin()));
        remaining -= n;
    }
    std::array<uint8_t, 32> hash;
    crypto_blake2b_final(&ctx, hash.data());
    string id;
    for (size_t i = 0; i < 8; ++i) {
        unsigned char c = hash[i];
        constexpr char hex[] = "0123456789ABCDEF";
        id += hex[c >> 4];
        id += hex[c & 15];
    }
    return id;
}
inline std::optional<Identity> tryIdentifyOther(const std::filesystem::path &acf, const string &model,
                                               const string &author, int xp) {
    auto folder = acf.parent_path();
    auto file = acf.filename().u8string();
    auto dir = folder.filename().u8string();
    const bool stock = folder.parent_path().filename() == "Laminar Research" &&
                       folder.parent_path().parent_path().filename() == "Aircraft";
    string variant;
    if (stock && model == "B738" && author == "Alex Unruh" && file == "b738.acf" &&
        dir == (xp == 11 ? "Boeing B737-800" : "Boeing 737-800"))
        variant = "B738";
    if (stock && model == "A333" && author.rfind("Alex Unruh,", 0) == 0 && xp == 12 && file == "A330.acf" &&
        dir == "Airbus A330-300")
        variant = "A333";
    if (stock && model == "BE58" && author == "Tom Kyler/Jim Gregory" && file == "Baron_58.acf" &&
        dir == (xp == 11 ? "Baron B58" : "Beechcraft Baron 58"))
        variant = "BE58";
    if (stock && model == "C172" && author == "Laminar Research - dmax3d.com" &&
        dir == (xp == 11 ? "Cessna 172SP" : "Cessna 172 SP")) {
        if (file == "Cessna_172SP.acf")
            variant = "C172S";
        if (file == "Cessna_172SP_G1000.acf")
            variant = "C172G";
    }
    if (stock && xp == 12 && model == "SR22" && dir == "Cirrus SR22" && file == "Cirrus SR22.acf" &&
        author == "Rodrigo Fernandez P., Alex Unruh, Austin Meyer")
        variant = "SR22";
    if (stock && xp == 12 && model == "RV10" && dir == "Van's Aircraft RV-10" && file == "RV-10.acf" &&
        author == "Rodrigo Fernandez")
        variant = "RV10";
    if (model == "A321" && author == "Gliding Kiwi") {
        string stem = xp == 11 ? "a321_XP11" : "a321";
        if ((file == stem + ".acf" || file == stem + "_StdDef.acf") &&
            std::filesystem::is_regular_file(folder / "smartcopilot.cfg"))
            variant = "A321";
    }
    if (variant.empty())
        return std::nullopt;
    Identity id{model, variant + "-" + definitionId(acf), xp};
    id.validate();
    return id;
}
inline Identity identifyOther(const std::filesystem::path &acf, const string &model, const string &author,
                              int xp) {
    auto id = tryIdentifyOther(acf, model, author, xp);
    check(bool(id), "Unsupported aircraft or variant / see aircraft guide");
    return *id;
}

// Read the same normalized bytes used for the pairing fingerprint. Only the
// loaded local ACF can select a profile. No properties become dataref paths.
inline Identity identifyGeneric(const std::filesystem::path &acf, const string &model, int xp, int engines) {
    using View = std::string_view;
    check(xp == 12 && genericModel(model), "Generic mode requires XP12 and a supported aircraft ICAO");
    check(engines >= 1 && engines <= 4, "Generic mode needs 1 to 4 engines");
    std::error_code error;
    check((acf.extension() == ".acf" || acf.extension() == ".ACF") &&
              std::filesystem::is_regular_file(acf, error), "Missing aircraft definition");
    string bytes;
    const auto build = definitionId(acf, &bytes);
    View data(bytes);
    check(data.size() >= 20 && (data[0] == 'I' || data[0] == 'A') && data.substr(1, 3) == "\n12" &&
              data.substr(4, 2).find_first_not_of("0123456789") == View::npos &&
              data.substr(6, 13) == " Version\nACF\n", "Use an XP12 aircraft definition");
    data.remove_prefix(19);
    if (!data.empty() && data.front() == '\n')
        data.remove_prefix(1);
    constexpr View begin = "PROPERTIES_BEGIN\n", end = "\nPROPERTIES_END";
    auto stop = data.find(end);
    check(data.substr(0, begin.size()) == begin && stop != View::npos &&
              (stop + end.size() == data.size() || data[stop + end.size()] == '\n') &&
              data.find('\0') == View::npos, "Invalid aircraft properties");
    data = data.substr(0, stop + 1);
    auto property = [&](const string &name) -> View {
        const auto key = "\nP " + name + " ";
        auto first = data.find(key);
        check(first != View::npos, "Incomplete aircraft properties");
        first += key.size();
        check(data.find(key, first) == View::npos, "Duplicate aircraft property");
        return data.substr(first, data.find('\n', first) - first);
    };
    check(property("acf/_ICAO") == model && property("acf/_num_engn") == std::to_string(engines),
          "Wait for aircraft and engines to match the ACF");
    check(property("acf/_user_can_fly") == "1" && property("acf/_is_helicopter") == "0" &&
              property("acf/_is_glider") == "0" && property("acf/_is_seaplane") == "0" &&
              property("acf/_is_vtol") == "0", "Generic mode requires a flyable land airplane");
    for (int i = 0; i < engines; ++i) {
        auto type = property("_engn/" + std::to_string(i) + "/_type");
        check(type == "RCP_CRB" || type == "RCP_INJ" || type == "TRB_FRE" || type == "TRB_FIX" ||
                  type == "JET" || type == "JET_1SPOOL" || type == "JET_2SPOOL" || type == "JET_3SPOOL",
              "Unsupported engine type for generic mode");
    }
    Identity id{model, "G" + std::to_string(engines) + "-" + build, xp};
    id.validate();
    return id;
}
} // namespace crew
