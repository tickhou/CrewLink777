#pragma once
#include "link.hpp"
#include <fstream>
#include <filesystem>

namespace crew {
// FF remote instrumentation manual. The host explicitly opts in to sending
// only the start port. The address always comes from the existing link.
// No HTTP request, URL handler or listener is opened by this plugin.
struct FFDevice {
    const char *label, *suffix;
    int offset;
};
inline constexpr FFDevice ffDevices[] = {
    {"Left EFB", "/device/efb-1", 3}, {"Right EFB", "/device/efb-2", 3},
    {"CAPT outer", "/device/cptOutbd", 3}, {"CAPT inner", "/device/cptInbd", 3},
    {"Upper center", "/device/cUpr", 3}, {"Lower center", "/device/cLwr", 3},
    {"FO inner", "/device/foInbd", 3}, {"FO outer", "/device/foOutbd", 3},
    {"Left CDU", "", 0}, {"Right CDU", "", 1}, {"Center CDU", "", 2}};
inline uint16_t ffWebPort(const std::filesystem::path &plane) {
    // Read only the one numeric key from the general section, on request.
    std::ifstream stream(plane / "data" / "settings.ini", std::ios::binary);
    bool general = false;
    unsigned port = 0;
    char buf[1024];
    for (int n = 0; n < 256 && stream.getline(buf, sizeof buf); ++n) {
        string line(buf);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty() && line.front() == '[') {
            if (general)
                break;
            general = line == "[general]";
        }
        if (!general || line.rfind("port>num=", 0) != 0)
            continue;
        auto value = line.substr(9);
        const auto dot = value.find('.');
        if (dot != string::npos) {
            check(value.find_first_not_of('0', dot + 1) == string::npos, "Check FF web port");
            value.resize(dot);
        }
        check(port == 0 && value.size() >= 4 && value.size() <= 5 &&
                  value.find_first_not_of("0123456789") == string::npos, "Check FF web port");
        port = unsigned(std::stoi(value));
        check(port >= 1024 && port <= 65532, "Check FF web port");
    }
    check(port && !stream.bad() && !(stream.fail() && !stream.eof()), "Check FF web instrument settings");
    return uint16_t(port);
}
inline string ffDeviceAddress(const string &ip, uint16_t base, size_t device) {
    check(base >= 1024 && base <= 65532 && device < std::size(ffDevices), "Ask CAPT to share FF links");
    check(!ip.empty() && ip.size() <= 15 && ip.find_first_not_of("0123456789.") == string::npos,
          "Check CAPT private address");
    auto host = address(ip);
    check((ntohl(host.sin_addr.s_addr) >> 24) != 127, "Choose CAPT LAN or VPN address");
    const auto &dev = ffDevices[device];
    return "http://" + ip + ":" + std::to_string(base + dev.offset) + dev.suffix;
}
} // namespace crew
