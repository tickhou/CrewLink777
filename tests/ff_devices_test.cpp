#include "../src/ff_devices.hpp"
#include <iostream>
using namespace crew;
namespace fs = std::filesystem;
template <class F> void rejected(F f) {
    try { f(); } catch (const std::exception &) { return; }
    throw std::runtime_error("expected device rejection");
}
int main(int argc, char **argv) {
    if (argc == 2) {
        auto base = ffWebPort(fs::u8path(argv[1]));
        std::cout << "FF instrument settings parsed, configured EFB port " << base + 3 << "\n";
        return 0;
    }
    auto dir = fs::temp_directory_path() / ("crew-devices-" + newCode());
    check(fs::create_directory(dir) && fs::create_directory(dir / "data"));
    auto file = dir / "data" / "settings.ini";
    auto write = [&](string value) {
        std::ofstream out(file, std::ios::binary);
        out << "[general]\r\npilotName>str=PRIVATE_USER\r\nport>num=" << value
            << "\r\n[other]\r\nport>num=22222\r\n";
    };
    write("18387.000000");
    auto base = ffWebPort(dir);
    check(base == 18387 && std::size(ffDevices) == 11);
    string ip = "192.168.10.12";
    check(ffDeviceAddress(ip, base, 0) == "http://192.168.10.12:18390/device/efb-1");
    check(ffDeviceAddress("100.64.1.5", 21000, 1) == "http://100.64.1.5:21003/device/efb-2");
    check(ffDeviceAddress(ip, base, 10) == "http://192.168.10.12:18389");
    for (size_t i = 0; i < std::size(ffDevices); ++i)
        check(ffDeviceAddress(ip, base, i).find("PRIVATE") == string::npos);
    for (auto value : {"", "999", "65533", "18387.1", "18387:80", "10000\nport>num=19000"}) {
        write(value);
        rejected([&]{ ffWebPort(dir); });
    }
    for (auto value : {"127.0.0.1", "8.8.8.8", "host", "10.0.0.1/other", "10.0.0.1:5000"})
        rejected([&]{ ffDeviceAddress(value, base, 0); });
    rejected([&]{ ffDeviceAddress(ip, 0, 0); });
    rejected([&]{ ffDeviceAddress(ip, 65533, 0); });
    rejected([&]{ ffDeviceAddress(ip, base, 11); });
    fs::remove_all(dir);
    std::cout << "FF instrument URL allowlist, settings, privacy and private address checks passed\n";
}
