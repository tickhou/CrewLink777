#include "../src/tailscale.hpp"
#include "../src/invite.hpp"
#include <cassert>
#include <iostream>
using namespace crew;

template <class F> void mustFail(F f) {
    bool refused = false;
    try { f(); } catch (const std::runtime_error &) { refused = true; }
    assert(refused);
}
int main() {
    assert(startNetwork());
    TailEndpoint local{true, "100.77.6.1", 11900};
    auto host = local.route(true, local.ip);
    assert(host.socketIP == "127.0.0.1" && !host.localSocks);
    auto pair = parseInvite(invitation(local.ip, newCode()));
    assert(pair.first == local.ip);
    auto fo = local.route(false, "100.65.1.2");
    assert(fo.socketIP == "100.65.1.2" && fo.localSocks == 11900);
    assert(!local.route(false, "192.168.8.3").localSocks);
    assert(local.route(true, "10.0.4.2").socketIP == "10.0.4.2");
    assert(TailEndpoint{}.route(true, local.ip).socketIP == local.ip);
    assert(!TailEndpoint{}.route(false, local.ip).localSocks);
    mustFail([&]{ local.route(true, "100.77.6.2"); });
    TailEndpoint missing{true, {}, 0};
    mustFail([&]{ missing.route(false, local.ip); });
    assert(!missing.route(false, "172.16.0.1").localSocks);
    assert(tailIPv4("100.64.0.1") && tailIPv4("100.127.255.254") && !tailIPv4("100.100.100.100"));
    assert(!tailIPv4("100.128.0.1") && !tailIPv4("100.63.255.255"));
    Link l;
    for (auto ip : {"8.8.8.8","100.100.100.100","192.168.1.7","127.0.0.1"})
        mustFail([&]{ l.start(false, ip, newCode(), now(), Port, local.socks); });
    mustFail([&]{ l.start(true, local.ip, newCode(), now(), Port, local.socks); });
    mustFail([&]{ l.start(false, local.ip, newCode(), now(), Port+1, local.socks); });
    mustFail([&]{ l.start(false, local.ip, newCode(), now(), Port, Port); });
    assert(!l.open());
    TailDial d;
    string in, out;
    auto prepare = [&] {
        d = {};
        d.prepare(address("100.65.1.2"));
        in.clear();
        out.clear();
        d.connected(out);
        assert(out == string("\x05\x01\x00", 3));
        out.clear();
    };
    auto approve = [&] {
        prepare();
        in = "\x05";
        assert(!d.ready(in, out) && out.empty());
        in += '\0';
        assert(!d.ready(in, out) && in.empty() && out.size() == 10);
        assert(out == string("\x05\x01\x00\x01\x64\x41\x01\x02\xc2\x71",10));
        out.clear();
    };
    prepare();
    in = string("\x05\xff", 2);
    mustFail([&]{d.ready(in,out);});
    for (int type : {1, 3, 4}) {
        approve();
        string reply("\x05\x00\x00",3);
        reply += char(type);
        if (type == 3)
            reply += string("\x04test", 5);
        else
            reply += string(type == 4 ? 16 : 4, '\0');
        reply += string("\x5a\x4b", 2);
        for (size_t i=0; i<reply.size()-1; ++i) {
            in += reply[i];
            assert(!d.ready(in, out));
        }
        in += reply.back();
        in += "next";
        assert(d.ready(in, out) && in=="next" && out.empty());
    }
    for (string bad : {string("\x05\x05\x00\x01",4), string("\x05\x00\x00\x09",4),
                       string("\x05\x00\x00\x03\x00",5)}) {
        approve();
        in = bad;
        mustFail([&]{d.ready(in,out);});
    }
    stopNetwork();
    std::cout << "Tailscale host, FO, LAN, disabled profile, private target, SOCKS fragmentation and errors passed\n";
}
