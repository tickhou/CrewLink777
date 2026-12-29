#pragma once
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <bcrypt.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <CommonCrypto/CommonHMAC.h>
#endif
#include "../third_party/monocypher/monocypher.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

namespace crew {
using Bytes = std::string;
using std::string;
constexpr int Port = 49777;
inline double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}
inline void check(bool okay, const char *message = "Invalid frame") {
    if (!okay)
        throw std::runtime_error(message);
}
// Both platform targets use little-endian IEEE-754. No structs or pointers go on the wire.
struct Writer {
    Bytes b;
    template <class T> void put(T v) { b.append(reinterpret_cast<const char *>(&v), sizeof v); }
    void u8(uint8_t n) { put(n); }
    void u16(uint16_t n) { put(n); }
    void u32(uint32_t n) { put(n); }
    void f(float x) {
        check(std::isfinite(x));
        put(x);
    }
    void d(double x) {
        check(std::isfinite(x));
        put(x);
    }
    void str(const string &s) {
        check(s.size() < 256);
        u8(uint8_t(s.size()));
        b += s;
    }
};
struct Reader {
    const Bytes &b;
    size_t pos = 0;
    template <class T> T take() {
        check(pos + sizeof(T) <= b.size());
        T n;
        memcpy(&n, b.data() + pos, sizeof n);
        pos += sizeof n;
        return n;
    }
    unsigned u8() { return take<uint8_t>(); }
    unsigned u16() { return take<uint16_t>(); }
    unsigned u32() { return take<uint32_t>(); }
    float f(float low, float high) {
        float n = take<float>();
        check(n >= low && n <= high);
        return n;
    }
    double d(double low, double high) {
        double n = take<double>();
        check(n >= low && n <= high);
        return n;
    }
    string bytes(size_t size) {
        check(size <= b.size() - pos);
        pos += size;
        return b.substr(pos - size, size);
    }
    string str() { return bytes(u8()); }
    void end() { check(pos == b.size()); }
};
inline Bytes randomBytes(size_t n) {
    Bytes out(n, 0);
#ifdef _WIN32
    check(BCryptGenRandom(nullptr, (PUCHAR)out.data(), ULONG(n), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0,
          "RNG failed");
#else
    arc4random_buf(out.data(), n);
#endif
    return out;
}
inline void wipe(Bytes &b) {
    if (!b.empty())
        crypto_wipe(b.data(), b.size());
    b.clear();
}
inline bool validCode(const string &code) {
    return code.size() == 32 && code.find_first_not_of("0123456789ABCDEF") == string::npos;
}
inline string newCode() {
    const char *hex = "0123456789ABCDEF";
    auto bytes = randomBytes(16);
    string out;
    out.reserve(32);
    for (unsigned char byte : bytes) {
        out += hex[byte >> 4];
        out += hex[byte & 15];
    }
    wipe(bytes);
    return out;
}
inline Bytes mac(const Bytes &key, const Bytes &data) {
    Bytes result(32, 0);
#ifdef _WIN32
    BCRYPT_ALG_HANDLE h = nullptr;
    check(BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) == 0,
          "HMAC unavailable");
    BCRYPT_HASH_HANDLE hash = nullptr;
    auto status = BCryptCreateHash(h, &hash, nullptr, 0, (PUCHAR)key.data(), ULONG(key.size()), 0);
    if (!status)
        status = BCryptHashData(hash, (PUCHAR)data.data(), ULONG(data.size()), 0);
    if (!status)
        status = BCryptFinishHash(hash, (PUCHAR)result.data(), 32, 0);
    if (hash)
        BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(h, 0);
    check(status == 0, "HMAC failed");
#else
    CCHmac(kCCHmacAlgSHA256, key.data(), key.size(), data.data(), data.size(), result.data());
#endif
    return result;
}
inline const uint8_t *octets(const Bytes &b) {
    return reinterpret_cast<const uint8_t *>(b.data());
}
inline bool same(const Bytes &a, const Bytes &b) {
    return a.size() == 32 && b.size() == 32 && crypto_verify32(octets(a), octets(b)) == 0;
}
// One ordered Monocypher stream for each direction. Only the handshake
// exchanges public challenges and keyed proofs outside the encrypted stream.
class RecordStream {
    crypto_aead_ctx ctx{};
    bool ready = false;

  public:
    RecordStream() = default;
    RecordStream(const RecordStream &) = delete;
    RecordStream &operator=(const RecordStream &) = delete;
    ~RecordStream() { reset(); }
    void reset() {
        crypto_wipe(&ctx, sizeof(ctx));
        ready = false;
    }
    void init(const Bytes &secret, const Bytes &context) {
        reset();
        auto key = mac(secret, "CL777/16/key/" + context);
        auto nonce = mac(secret, "CL777/16/nonce/" + context);
        crypto_aead_init_x(&ctx, octets(key), octets(nonce));
        wipe(nonce);
        wipe(key);
        ready = true;
    }
    Bytes seal(const Bytes &b) {
        check(ready && !b.empty() && b.size() <= 4080, "Bad record length");
        Bytes record(16 + b.size(), 0);
        auto out = reinterpret_cast<uint8_t *>(record.data());
        crypto_aead_write(&ctx, out + 16, out, nullptr, 0, octets(b), b.size());
        return record;
    }
    Bytes open(const Bytes &record) {
        check(ready && record.size() > 16 && record.size() <= 4096, "Bad record length");
        Bytes result(record.size() - 16, 0);
        if (crypto_aead_read(&ctx, reinterpret_cast<uint8_t *>(result.data()), octets(record), nullptr, 0,
                             octets(record) + 16, result.size()) != 0) {
            reset();
            throw std::runtime_error("Record authentication failed");
        }
        return result;
    }
};
inline bool privateIP(in_addr ip) {
    auto x = ntohl(ip.s_addr);
    return (x >> 24) == 10 || (x >> 24) == 127 || (x >> 20) == 0xac1 || (x >> 16) == 0xc0a8 ||
           (x >> 22) == 0x191 || (x >> 16) == 0xa9fe;
}
inline sockaddr_in address(const string &ip, int port = Port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port));
    check(inet_pton(AF_INET, ip.c_str(), &a.sin_addr) == 1 && privateIP(a.sin_addr),
          "Enter a private LAN or VPN IPv4 address");
    return a;
}
inline bool tailIPv4(const string &ip) {
    in_addr a{};
    return ip.find('\0') == string::npos && inet_pton(AF_INET, ip.c_str(), &a) == 1 &&
           (ntohl(a.s_addr) >> 22) == 0x191 && ip != "100.100.100.100";
}

// Optional local Tailscale SOCKS5 hop. Only the private IPv4 of a CrewLink
// host and the fixed flight port are accepted. No domain lookup or auth data.
struct TailDial {
    enum State { Direct, Greeting, Response } state = Direct;
    string request;
    void prepare(const sockaddr_in &dest) {
        check(ntohs(dest.sin_port) == Port && (ntohl(dest.sin_addr.s_addr) >> 22) == 0x191 &&
                  ntohl(dest.sin_addr.s_addr) != 0x64646464, "Choose a Tailscale host");
        request = string("\x05\x01\x00\x01", 4);
        request.append(reinterpret_cast<const char *>(&dest.sin_addr.s_addr), 4);
        request.append(reinterpret_cast<const char *>(&dest.sin_port), 2);
        state = Greeting;
    }
    void connected(string &out) const {
        if (state == Greeting)
            out.append("\x05\x01\x00", 3);
    }
    bool ready(string &in, string &out) {
        if (state == Direct)
            return true;
        if (state == Greeting) {
            if (in.size() < 2)
                return false;
            check(in.size() == 2 && in[0] == 5 && in[1] == 0, "Check local Tailscale SOCKS5 service");
            in.clear();
            out += request;
            state = Response;
            return false;
        }
        if (in.size() < 4)
            return false;
        check(in[0] == 5 && in[1] == 0 && in[2] == 0, "Tailscale cannot reach Captain. Check sharing");
        size_t size = 0;
        if (in[3] == 1)
            size = 10;
        else if (in[3] == 4)
            size = 22;
        else {
            check(in[3] == 3, "Invalid local proxy response");
            if (in.size() < 5)
                return false;
            check(in[4] != 0, "Empty local proxy address");
            size = 7 + uint8_t(in[4]);
        }
        if (in.size() < size)
            return false;
        in.erase(0, size); // the first CrewLink record may arrive in the same read
        *this = {};
        return true;
    }
};
inline std::vector<string> interfaces() {
    std::vector<string> list;
    auto add = [&](sockaddr *a) {
        if (!a || a->sa_family != AF_INET)
            return;
        auto ip = reinterpret_cast<sockaddr_in *>(a)->sin_addr;
        if (!privateIP(ip) || ntohl(ip.s_addr) >> 24 == 127)
            return;
        char buf[INET_ADDRSTRLEN]{};
        if (inet_ntop(AF_INET, &ip, buf, sizeof buf) &&
            std::find(list.begin(), list.end(), buf) == list.end())
            list.emplace_back(buf);
    };
#ifdef _WIN32
    ULONG size = 16384;
    for (int i = 0; i < 3; i++) {
        std::vector<unsigned char> data(size);
        auto p = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(data.data());
        auto res = GetAdaptersAddresses(
            AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, p,
            &size);
        if (res == ERROR_BUFFER_OVERFLOW)
            continue;
        if (!res)
            for (; p; p = p->Next)
                if (p->OperStatus == IfOperStatusUp)
                    for (auto u = p->FirstUnicastAddress; u; u = u->Next)
                        add(u->Address.lpSockaddr);
        break;
    }
#else
    ifaddrs *head = nullptr;
    if (getifaddrs(&head) == 0) {
        for (auto p = head; p; p = p->ifa_next)
            if (p->ifa_flags & IFF_UP)
                add(p->ifa_addr);
        freeifaddrs(head);
    }
#endif
    return list;
}
#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket bad = INVALID_SOCKET;
inline void closeSocket(Socket s) {
    closesocket(s);
}
inline bool again() {
    auto e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEINTR;
}
inline bool startNetwork() {
    WSADATA d;
    return WSAStartup(MAKEWORD(2, 2), &d) == 0;
}
inline void stopNetwork() {
    WSACleanup();
}
#else
using Socket = int;
constexpr Socket bad = -1;
inline void closeSocket(Socket s) {
    ::close(s);
}
inline bool again() {
    return errno == EWOULDBLOCK || errno == EAGAIN || errno == EINPROGRESS || errno == EINTR;
}
inline bool startNetwork() {
    return true;
}
inline void stopNetwork() {
}
#endif
inline void option(Socket s, int level, int name) {
    int v = 1;
    check(setsockopt(s, level, name, reinterpret_cast<char *>(&v), sizeof v) == 0, "Socket option failed");
}
inline void configure(Socket s) {
#ifdef _WIN32
    u_long mode = 1;
    check(ioctlsocket(s, FIONBIO, &mode) == 0, "Socket setup failed");
#else
    check(fcntl(s, F_SETFL, O_NONBLOCK) != -1, "Socket setup failed");
    option(s, SOL_SOCKET, SO_NOSIGPIPE);
#endif
    option(s, IPPROTO_TCP, TCP_NODELAY);
}

// One peer, bounded non-blocking work per frame. New nonces and directional
// session keys on every connection. Only accept private addresses.
class Link {
    Socket s = bad;
    TailDial dial;
    string input, output, secret, challenge, proof;
    RecordStream outbound, inbound;
    uint32_t tx = 0, rx = 0;
    double since = 0;
    enum Step { Off, Listen, Connecting, WaitHello, WaitProof, WaitConfirm, Ready } stage = Off;
    void raw(const Bytes &b) {
        check(b.size() > 0 && b.size() <= 4096 && output.size() + b.size() + 2 <= 16384, "Slow connection");
        Writer w;
        w.u16(uint16_t(b.size()));
        output += w.b;
        output += b;
    }
    void keys(const Bytes &both, bool host) {
        auto c = "C/" + both, f = "F/" + both;
        outbound.init(secret, host ? c : f);
        inbound.init(secret, host ? f : c);
        proof = mac(secret, "CL777/16/proof/" + both);
        wipe(secret);
    }
    void handshake(const Bytes &b) {
        if (stage == WaitHello) {
            check(b.size() == 21 && b.substr(0, 5) == "CL777", "Protocol mismatch");
            auto nonce = randomBytes(16);
            keys(b + nonce, false);
            raw(nonce + mac(proof, "join"));
            stage = WaitConfirm;
        } else if (stage == WaitProof) {
            check(b.size() == 48);
            keys(challenge + b.substr(0, 16), true);
            check(same(b.substr(16), mac(proof, "join")), "Incorrect code. Host again");
            raw(mac(proof, "accept"));
            wipe(proof);
            stage = Ready;
        } else {
            check(stage == WaitConfirm && same(b, mac(proof, "accept")), "Pairing failed");
            wipe(proof);
            stage = Ready;
        }
    }

  public:
    Link() = default;
    Link(const Link &) = delete;
    Link &operator=(const Link &) = delete;
    ~Link() { stop(); }
    void stop() {
        if (s != bad)
            closeSocket(s);
        s = bad;
        stage = Off;
        dial = {};
        tx = rx = 0;
        input.clear();
        output.clear();
        wipe(secret);
        challenge.clear();
        wipe(proof);
        outbound.reset();
        inbound.reset();
    }
    bool open() const { return stage != Off; }
    bool paired() const { return stage == Ready; }
    bool listening() const { return stage == Listen; }
    // A loopback pair can bind port 0 and keep the OS-assigned socket open.
    int listeningPort() const {
        sockaddr_in a{};
        socklen_t len = sizeof a;
        check(listening() && getsockname(s, reinterpret_cast<sockaddr *>(&a), &len) == 0 && a.sin_port,
              "No listening port");
        return ntohs(a.sin_port);
    }
    void start(bool host, const string &ip, const string &code, double t, int port = Port,
               uint16_t localSocks = 0) {
        stop();
        check(validCode(code), "Enter the 32-character pairing code");
        auto a = address(ip, port);
        try {
            if (localSocks) {
                check(!host && localSocks >= 1024 && localSocks != Port && port == Port && tailIPv4(ip),
                      "Invalid Tailscale route");
                dial.prepare(a);
                a = address("127.0.0.1", localSocks);
            }
            s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            check(s != bad, "Network unavailable");
            configure(s);
            since = t;
            secret = code;
            if (host) {
#ifdef _WIN32
                option(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE);
#else
                option(s, SOL_SOCKET, SO_REUSEADDR);
#endif
                check(bind(s, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0 && listen(s, 1) == 0,
                      "Port 49777 busy or IP unavailable");
                stage = Listen;
            } else {
                int r = connect(s, reinterpret_cast<sockaddr *>(&a), sizeof a);
                check(r == 0 || again(), "Check IP and VPN connection");
                stage = r == 0 ? WaitHello : Connecting;
                if (r == 0)
                    dial.connected(output);
            }
        } catch (...) {
            stop();
            throw;
        }
    }
    void sendPacket(const Bytes &payload) {
        check(paired() && tx != UINT32_MAX);
        Writer w;
        w.u32(++tx);
        w.b += payload;
        raw(outbound.seal(w.b));
    }
    void flush() {
        if (output.empty())
            return;
        int n = int(send(s, output.data(), int(output.size()), 0));
        if (n < 0 && again())
            return;
        check(n > 0, "Lost link");
        output.erase(0, size_t(n));
    }
    template <class Handle> void poll(double t, Handle handle) {
        if (stage == Off)
            return;
        if (stage == Listen) {
            check(t - since < 300, "Code expired. Host again");
            sockaddr_in a{};
            socklen_t len = sizeof a;
            auto p = accept(s, reinterpret_cast<sockaddr *>(&a), &len);
            if (p == bad) {
                check(again(), "Listen failed");
                return;
            }
            if (!privateIP(a.sin_addr)) {
                closeSocket(p);
                return;
            }
            closeSocket(s);
            s = p;
            configure(s);
            since = t;
            challenge = "CL777" + randomBytes(16);
            raw(challenge);
            stage = WaitProof;
        }
        if (!paired())
            check(t - since < 10, "Pairing timeout. Check VPN/firewall");
        if (stage == Connecting) {
#ifdef _WIN32
            fd_set wr, err;
            FD_ZERO(&wr);
            FD_SET(s, &wr);
            err = wr;
            timeval timeout{};
            int r = select(int(s + 1), nullptr, &wr, &err, &timeout);
#else
            // X-Plane may have hundreds of scenery files open.
            pollfd fd{s, POLLOUT, 0};
            int r = ::poll(&fd, 1, 0);
#endif
            if (r == 0)
                return;
            int error = 0;
            socklen_t len = sizeof error;
            check(r > 0 && getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&error), &len) == 0 &&
                      error == 0,
                  "Cannot reach host. Check VPN/firewall");
            stage = WaitHello;
            dial.connected(output);
        }
        flush();
        char buf[8192];
        int n = int(recv(s, buf, sizeof buf, 0));
        if (n > 0)
            input.append(buf, n);
        else
            check(n < 0 && again(), "Peer disconnected. Check pairing code");
        check(input.size() <= 24576, "Receive backlog");
        if (!dial.ready(input, output)) {
            flush();
            return;
        }
        for (int count = 0; count < 48 && input.size() >= 2; count++) {
            Reader header{input};
            size_t length = header.u16();
            check(length && length <= 4096);
            if (input.size() < length + 2)
                break;
            auto msg = input.substr(2, length);
            input.erase(0, length + 2);
            if (!paired()) {
                handshake(msg);
                continue;
            }
            auto body = inbound.open(msg);
            Reader r{body};
            check(rx != UINT32_MAX && r.u32() == ++rx, "Out of sequence");
            handle(r);
            r.end();
        }
        flush();
    }
};
} // namespace crew
