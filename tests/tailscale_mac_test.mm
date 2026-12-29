#include "../src/tailscale_mac.mm"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <thread>
namespace fs=std::filesystem;
using namespace crew;
template<class Fn> static void refused(Fn f) {
    bool stopped=false;
    try {f();} catch(const std::runtime_error &) {stopped=true;}
    assert(stopped);
}
int main(int argc, char **argv) {
    @autoreleasepool {
        string json=R"({"TUN":false,"Self":{"Online":true},"BackendState":"Running","TailscaleIPs":["fd7a:115c:a1e0::1","100.84.11.5"]})";
        auto ep=decodeTail(json,17999);
        assert(ep.ip=="100.84.11.5" && ep.socks==17999);
        for(auto [a,b] : { std::pair<string,string>{"false","true"},{"true","false"},{"Running","Stopped"},
                             {"100.84.11.5","192.168.0.1"},{"100.84.11.5","8.8.8.8"},{"100.84.11.5","100.100.100.100"}}){
            auto bad=json;
            bad.replace(bad.find(a),a.size(),b);
            refused([&]{decodeTail(bad,17999);});
        }
        refused([&]{decodeTail("[]",17999);});
        refused([&]{decodeTail("garbage",17999);});
        auto tmp=fs::temp_directory_path()/("crewlink-test-"+newCode());
        auto dir=tmp/"CrewLink777";
        fs::create_directories(dir);
        chmod(dir.c_str(),0700);
        assert(!inspectTail(tmp.string()).enabled);
        auto c=dir/"tailscale.conf";
        for (auto bad: {"../Bad\n18002\n","user\n0\n","user\n49777\n","user\n17999\nmore","user\n65536\n"}){
            std::ofstream(c)<<bad;
            chmod(c.c_str(),0600);
            refused([&]{inspectTail(tmp.string());});
        }
        fs::remove(c);
        fs::create_symlink("missing",c);
        refused([&]{inspectTail(tmp.string());});
        fs::remove_all(tmp);
        std::cout<<"Tailscale local Mac profile, status validation, offline and path checks passed\n";
        if(argc==2 && string(argv[1])=="--local"){
            TailJob job;
            job.start();
            auto limit=now()+3;
            TailEndpoint actual;
            while(!job.collect(actual) && now()<limit)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            check(actual.ready(),"No usable local Tailscale service");
            auto users=actual.addresses();
            assert(std::count(users.begin(),users.end(),actual.ip)==1);
            assert(actual.route(true,actual.ip).socketIP=="127.0.0.1");
            std::cout<<"Local service returned one usable userspace address and a loopback host route\n";
        }
    }
}
