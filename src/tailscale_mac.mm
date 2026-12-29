#import <Foundation/Foundation.h>
#include "tailscale.hpp"
#include <sys/stat.h>
#include <sys/un.h>
#include <poll.h>

namespace crew {
namespace {
struct ScopedFD {
    int fd;
    ~ScopedFD() { if (fd >= 0) ::close(fd); }
};
bool userFile(const string &path, mode_t type, bool privateMode = true) {
    struct stat st{};
    return lstat(path.c_str(), &st) == 0 && (st.st_mode & S_IFMT) == type && st.st_uid == geteuid() &&
           (!privateMode || !(st.st_mode & 0077));
}
string localStatus(const string &path) {
    // LocalAPI over a user-owned Unix socket only. Never touch system DNS,
    // proxy preferences, routes, exit nodes, or Tailscale configuration.
    sockaddr_un addr{};
    check(path.size() < sizeof addr.sun_path && userFile(path, S_IFSOCK, false));
    addr.sun_family = AF_UNIX;
    addr.sun_len = sizeof addr;
    memcpy(addr.sun_path, path.c_str(), path.size() + 1);
    ScopedFD s{socket(AF_UNIX, SOCK_STREAM, 0)};
    check(s.fd >= 0 && fcntl(s.fd, F_SETFL, O_NONBLOCK) != -1);
    fcntl(s.fd, F_SETFD, FD_CLOEXEC);
    option(s.fd, SOL_SOCKET, SO_NOSIGPIPE);
    double deadline = now() + .75;
    auto wait = [&](short events) {
        int ms = int((deadline - now()) * 1000);
        pollfd f{s.fd, events, 0};
        check(ms > 0 && ::poll(&f, 1, ms) == 1 && !(f.revents & (POLLERR | POLLNVAL)));
    };
    if (::connect(s.fd, reinterpret_cast<const sockaddr *>(&addr), sizeof addr) < 0) {
        check(errno == EINPROGRESS);
        wait(POLLOUT);
        int error = 0;
        socklen_t n = sizeof error;
        check(getsockopt(s.fd, SOL_SOCKET, SO_ERROR, &error, &n) == 0 && !error);
    }
    static constexpr char request[] =
        "GET /localapi/v0/status?peers=false HTTP/1.0\r\nHost: local-tailscaled.sock\r\nConnection: close\r\n\r\n";
    for (size_t written = 0; written < sizeof request - 1;) {
        wait(POLLOUT);
        auto n = send(s.fd, request + written, sizeof request - 1 - written, 0);
        if (n < 0 && again())
            continue;
        check(n > 0);
        written += size_t(n);
    }
    string result;
    for (;;) {
        char buf[4096];
        wait(POLLIN);
        auto n = recv(s.fd, buf, sizeof buf, 0);
        if (n < 0 && again())
            continue;
        if (!n)
            break;
        check(n > 0 && result.size() + size_t(n) <= 65536);
        result.append(buf, size_t(n));
    }
    size_t end = result.find("\r\n\r\n");
    check(end < 8192 && result.rfind("HTTP/1.0 200 ", 0) == 0);
    return result.substr(end + 4);
}
TailEndpoint decodeTail(const string &body, uint16_t port) {
    NSData *data = [NSData dataWithBytes:body.data() length:body.size()];
    id root = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
    check([root isKindOfClass:[NSDictionary class]]);
    NSDictionary *info = root;
    id selfInfo = info[@"Self"];
    check([selfInfo isKindOfClass:[NSDictionary class]] && [info[@"BackendState"] isEqual:@"Running"] &&
          [info[@"TUN"] isEqual:@NO] && [selfInfo[@"Online"] isEqual:@YES]);
    id addresses = info[@"TailscaleIPs"];
    check([addresses isKindOfClass:[NSArray class]] && [addresses count] <= 16);
    for (id ip in addresses) {
        if (![ip isKindOfClass:[NSString class]] || [ip length] > 15 ||
            ![ip canBeConvertedToEncoding:NSASCIIStringEncoding])
            continue;
        string value([ip UTF8String], [ip length]);
        if (tailIPv4(value))
            return {true, value, port};
    }
    throw std::runtime_error("No Tailscale IPv4");
}
TailEndpoint inspectTail(const string &support) {
    const auto dir = support + "/CrewLink777", file = dir + "/tailscale.conf";
    struct stat st{};
    if (lstat(file.c_str(), &st) && errno == ENOENT)
        return {};
    check(userFile(dir, S_IFDIR) && userFile(file, S_IFREG));
    ScopedFD config{open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOFOLLOW)};
    check(config.fd >= 0 && fstat(config.fd, &st) == 0 && S_ISREG(st.st_mode) &&
          st.st_uid == geteuid() && !(st.st_mode & 0077) && st.st_size > 0 && st.st_size < 128);
    char buf[128];
    check(read(config.fd, buf, sizeof buf) == st.st_size);
    string value(buf, size_t(st.st_size));
    if (value.back() == '\n')
        value.pop_back();
    size_t split = value.find('\n');
    check(split >= 1 && split <= 48);
    auto node = value.substr(0, split), number = value.substr(split + 1);
    check(node.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == string::npos);
    check(number.size() >= 4 && number.size() <= 5 && number.find_first_not_of("0123456789") == string::npos);
    auto port = std::stoi(number);
    check(port >= 1024 && port <= 65535 && port != Port);
    string service = support + "/" + node;
    check(userFile(service, S_IFDIR));
    return decodeTail(localStatus(service + "/control.sock"), uint16_t(port));
}
} // namespace

TailEndpoint readMacTail() {
    @autoreleasepool {
        try {
            return inspectTail(string([NSHomeDirectory() fileSystemRepresentation]) + "/Library/Application Support");
        } catch (...) {
            return {true, {}, 0}; // an unavailable profile must not fall through to another VPN
        }
    }
}
} // namespace crew
