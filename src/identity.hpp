#pragma once
#include "link.hpp"
#include <filesystem>
#include <fstream>

namespace crew {
inline Bytes fingerprint(const Bytes &input) {
    Bytes result(32, 0);
    crypto_blake2b(reinterpret_cast<uint8_t *>(result.data()), result.size(), octets(input), input.size());
    return result;
}

struct Identity {
    string model, version;
    int xp = 0;
    bool ff() const { return model == "B772" || model == "B77W"; }
    bool glass() const { return model == "C172" && version.rfind("C172G-", 0) == 0; }
    int engineCount() const { return model == "C172" ? 1 : 2; }
    void validate() const {
        check(xp == 11 || xp == 12, "Requires XP11.50+ or XP12");
        if (ff()) {
            check(model == "B772" || xp == 12, "FF 77W requires XP12");
            check(version.size() == 6 && version[0] == '0' && version[1] == '2' &&
                      version.find_first_not_of("0123456789") == string::npos,
                  "FF777 v2 version unavailable");
            return;
        }
        check(model == "B738" || (model == "A333" && xp == 12) || model == "C172" || model == "BE58" ||
                  model == "A321",
              "No profile for this aircraft");
        const string prefix = model == "C172" ? (glass() ? "C172G-" : "C172S-") : model + "-";
        check(version.rfind(prefix, 0) == 0 && version.size() == prefix.size() + 16 &&
                  version.find_first_not_of("0123456789ABCDEF", prefix.size()) == string::npos,
              "Invalid aircraft build ID");
    }
    void compatible(const Identity &peer) const {
        validate();
        peer.validate();
        check(model == peer.model, "Select the same aircraft");
        check(ff() || xp == peer.xp, "Use the same XP major version");
        check(version == peer.version, "Match aircraft build and avionics");
    }
};

// Fingerprint only the local aircraft definition, excluding OS-specific line
// endings. No filenames, paths, livery, or aircraft content go to the other seat.
inline string definitionId(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    std::streamoff remaining = file.tellg();
    check(file && remaining > 0 && remaining <= 32 * 1024 * 1024, "Cannot read aircraft definition");
    file.seekg(0);
    crypto_blake2b_ctx ctx;
    crypto_blake2b_init(&ctx, 32);
    std::array<uint8_t, 16384> buf;
    while (remaining > 0) {
        const auto n = std::min<std::streamoff>(remaining, buf.size());
        check(bool(file.read(reinterpret_cast<char *>(buf.data()), n)), "Incomplete aircraft definition");
        auto end = std::remove(buf.begin(), buf.begin() + n, uint8_t('\r'));
        crypto_blake2b_update(&ctx, buf.data(), size_t(end - buf.begin()));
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
inline Identity identifyOther(const std::filesystem::path &acf, const string &model, const string &author,
                              int xp) {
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
    if (model == "A321" && author == "Gliding Kiwi") {
        string stem = xp == 11 ? "a321_XP11" : "a321";
        if ((file == stem + ".acf" || file == stem + "_StdDef.acf") &&
            std::filesystem::is_regular_file(folder / "smartcopilot.cfg"))
            variant = "A321";
    }
    check(!variant.empty(), "Unsupported aircraft or variant / see aircraft guide");
    Identity id{model, variant + "-" + definitionId(acf), xp};
    id.validate();
    return id;
}
} // namespace crew
