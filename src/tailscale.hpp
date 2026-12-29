#pragma once
#include "link.hpp"
#include <future>

namespace crew {
// Installed separately per Mac, never received from an invitation.
// A userspace node receives on loopback and dials via its existing SOCKS5 listener.
struct TailEndpoint {
    bool enabled = false;
    string ip;
    uint16_t socks = 0;
    bool ready() const { return enabled && tailIPv4(ip) && socks >= 1024 && socks != Port; }
    bool owns(const string &address) const { return ready() && address == ip; }
    struct Route {
        string socketIP;
        uint16_t localSocks = 0;
    };
    Route route(bool host, const string &address) const {
        if (!enabled || !tailIPv4(address))
            return {address};
        check(ready(), "Tailscale unavailable. Check local service and refresh");
        if (host) {
            check(owns(address), "Tailscale address changed. Refresh before hosting");
            return {"127.0.0.1"};
        }
        return {address, socks};
    }
    std::vector<string> addresses() const {
        auto list = interfaces();
        if (!enabled)
            return list;
        // Do not accidentally bind a second, unrelated CGNAT interface.
        list.erase(std::remove_if(list.begin(), list.end(), tailIPv4), list.end());
        if (ready())
            list.push_back(ip);
        return list;
    }
};

#if defined(CREW_TAILSCALE_MAC)
TailEndpoint readMacTail();
#endif
struct TailJob {
    std::future<TailEndpoint> future;
    bool pending() const { return future.valid(); }
    void start() {
#if defined(CREW_TAILSCALE_MAC)
        if (!pending())
            future = std::async(std::launch::async, readMacTail);
#endif
    }
    bool collect(TailEndpoint &target) {
        if (!pending() || future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        auto next = future.get();
        if (target.ip == next.ip && target.socks == next.socks && target.enabled == next.enabled)
            return false;
        target = std::move(next);
        return true;
    }
};
} // namespace crew
