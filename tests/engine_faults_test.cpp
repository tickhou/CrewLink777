#include "../src/ff_timers.hpp"
#include <cassert>
#include <iostream>

using namespace crew;
namespace fs = std::filesystem;
template <class F> static void rejects(F fn) {
    try { fn(); }
    catch(const std::runtime_error &) { return; }
    throw std::runtime_error("Invalid engine input accepted");
}

static Bytes record(size_t i, const string &title, bool main=true) {
    const string section = main ? "failList/" + std::to_string(i+1) : "engines/2";
    return "[" + section + "]\r\nclass>num=3.000000\r\ninfo>str=" + title +
        "\r\nstate>num=0.000000\r\ntime>num=" + std::to_string(10000+i) + ".000004\r\n\r\n";
}

static Bytes scenario() {
    Bytes b;
    for(unsigned i=0;i<engineSlots;++i) b+=record(i,engineLabel(i,true));
    for(unsigned i=engineSlots;i<665;++i) b+=record(i,"Equipment " + std::to_string(i));
    return b;
}

static void receive(TimerShare &q, const Bytes &part, double t) {
    Reader r{part};
    assert(r.u8()==8);
    q.accept(r,t);
}

static void exercise() {
    const auto bytes=scenario();
    const auto original=FFTimers::parse(bytes);
    for (unsigned i=0;i<engineSlots;++i) for (auto minutes:engineMinutes) {
        EnginePlan select{uint8_t(i+1),uint8_t(minutes)};
        auto c=original;
        TimerShare sender, receiver;
        assert(c.engineRow(select)==i);
        rejects([&]{ sender.offer(c,10,select); });
        c.schedule(select);
        assert(c.times[i]==uint64_t(minutes)*60000000);
        for (size_t j=0;j<c.times.size();++j)
            if(j!=i) assert(c.times[j]==original.times[j]);
        sender.offer(c,10,select);
        for(unsigned j=0;j<3;++j) {
            assert(!receiver.ready(10));
            receive(receiver,sender.next(10),10);
        }
        assert(receiver.ready(10) && receiver.plan==select && receiver.layout==original.layout);
        assert(receiver.times==c.times && !receiver.ready(100));
        auto result=FFTimers::parse(original.replace(bytes,receiver.times,true));
        assert(result.layout==original.layout && result.times==c.times);
    }
    EnginePlan plan{1,5};
    auto list=original;
    list.enabled[0]=0; rejects([&]{list.schedule(plan);});
    list.enabled[0]=1;
    list.rows[1].first=list.rows[0].first; rejects([&]{list.schedule(plan);});
    list.rows[0].first=list.rows[1].first="unknown"; rejects([&]{list.schedule(plan);});
    list=original;
    for(auto invalid : {EnginePlan{0,5},EnginePlan{13,5},EnginePlan{3,0},EnginePlan{2,45}})
        rejects([&]{list.schedule(invalid);});
    list.schedule(plan);
    TimerShare tx,rx;
    tx.offer(list,1,plan);
    auto a=tx.next(1), b=tx.next(1), d=tx.next(1);
    receive(rx,a,1);
    b[1]=2;
    receive(rx,b,1);
    receive(rx,d,1);
    assert(!rx.ready(1) && rx.times.empty());
    a[1]=13; rejects([&]{receive(rx,a,3);});
    a[1]=1; a[2]=45; rejects([&]{receive(rx,a,3);});
    a[2]=5; a.resize(15); rejects([&]{receive(rx,a,3);});
}

static void wire() {
    using E=EngineFrame;
    E e; e.armed=true; e.known=0xfff; e.failed=e.applied=E::bit(3);
    e.runningKnown=e.lossKnown=3; e.running=1; e.lost=2;
    Writer w;
    e.write(w);
    assert(w.b.size()==E::bytes);
    E mirror;
    Reader r{w.b}; mirror.read(r); r.end();
    assert(mirror.status(0)=="Running" && mirror.status(1)=="XP linked Flameout");
    auto bad=[&](size_t index,unsigned n) {
        auto bytes=w.b; bytes.at(index)=char(n);
        rejects([&]{Reader input{bytes}; E m; m.read(input);});
    };
    bad(0,0); bad(0,2); bad(2,128); bad(1,0); bad(5,3); bad(7,4); bad(8,1);
    bad(9,1); bad(11,1); bad(12,3); bad(13,4); bad(14,1);
    for(size_t n=0;n<E::bytes;++n) {
        const auto partial=w.b.substr(0,n);
        rejects([&]{Reader input{partial}; E m; m.read(input);});
    }
}

static void save(const Identity &p) {
    auto root=fs::temp_directory_path()/("crewlink-engine-"+newCode());
    assert(fs::create_directory(root));
    struct Remove { fs::path root; ~Remove() { std::error_code ec; fs::remove_all(root,ec); } } remove{root};
    auto dir=root/"data"/"states"/"xp12"/(p.model=="B77W"?"777-300ER":"777-200ER")/"CLCHECK";
    fs::create_directories(dir);
    auto main=scenario(), ref=record(3,engineLabel(3,true),false);
    std::ofstream(dir/"failures.state.ini",std::ios::binary)<<main;
    std::ofstream(dir/"engines.state.ini",std::ios::binary)<<ref;
    for (auto name : {"mcp.state.ini","afds.state.ini"}) std::ofstream(dir/name)<<"[local]";
    const auto target=dir.parent_path()/"CLENGINE";
    auto saved=FFTimers::read(root,p);
    EnginePlan plan{4,10};
    saved.schedule(plan);
    rejects([&]{ FFTimers::makeCopy(root,p,saved.layout,saved.times,{3,10}); });
    rejects([&]{ FFTimers::makeCopy(root,p,saved.layout,saved.times,{4,15}); });
    assert(!fs::exists(target));
    FFTimers::makeCopy(root,p,saved.layout,saved.times,plan);
    rejects([&]{ FFTimers::makeCopy(root,p,saved.layout,saved.times,plan); });
    assert(FFCheck::readSaved(dir/"failures.state.ini")==main && FFCheck::readSaved(dir/"engines.state.ini")==ref);
    assert(FFCheck::readSaved(target/"engines.state.ini").find("time>num=600.000000")!=string::npos);
    assert(FFCheck::readSaved(target/"mcp.state.ini")=="[local]");
    assert(FFTimers::parse(FFCheck::readSaved(target/"failures.state.ini")).times==saved.times);
}

int main() {
    wire(); exercise();
    save({"B77W","020618",12});
    save({"B772","020618",12});
    std::cout<<"Engine link: 60 exercise choices, ordered chunks, validation and separate FF copies passed\n";
}
