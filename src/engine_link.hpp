#pragma once
// Used after the SDK Ref adapter in sim.hpp. The destination of a live
// event is always a compiled-in XP failure enum, never a lever or a light.
namespace crew {
struct EngineLink {
    using E = EngineFrame;
    std::array<Ref,engineSlots> faults{};
    std::array<Ref,2> sep{}, damage{}, cutoff{}, pull{};
    std::array<bool,Failures::count> keys{};
    Ref running, burning, fireLevel, fireAnnunciator;
    struct Evidence {
        double since = -1, lever = -1, uncertain = -1;
        bool healthy = false, stopped = false;
    };
    std::array<Evidence,2> evidence{};
    struct Hold { double since = -1; bool proxy = false; };
    std::array<Hold,engineSlots> pending{};
    uint16_t owned = 0, proxies = 0;
    bool armed = false, paired = false;
    E previous{};
    string message;
    unsigned writes = 0, skipped = 0;
    double lastRead = -1, lastPeer = -1;
    static bool matches(const Session &s) {
        return s.profile.ff() && s.me.xp == 12 && s.peer.xp == 12 &&
               s.me.model == s.peer.model && s.me.version == s.peer.version;
    }
    static bool canArm(const Session &s,double t) {
        return matches(s) && s.exchangeWindow(t) && !s.motion.extra.tugBusy() && !s.other.extra.tugBusy() &&
               !((s.motion.extra.consent | s.other.extra.consent) & ExtraSystems::Tow);
    }
    void bind(const Identity &p) {
        *this = {};
        if (!p.ff() || p.xp != 12) return;
        for (unsigned i=0; i<engineSlots; ++i) {
            string key = string(engineFaults[i/2].xp) + char('0'+i%2);
            Ref r("sim/operation/failures/rel_" + key);
            if ((r.type & xplmType_Int) && r.writable) faults[i] = r;
            for(size_t j=0; j<keys.size(); ++j)
                if (key == failureKeys[j]) keys[j]=true;
        }
        running = Ref("sim/flightmodel/engine/ENGN_running");
        burning = Ref("sim/flightmodel2/engines/engine_is_burning_fuel");
        fireLevel = Ref("sim/flightmodel2/engines/is_on_fire");
        fireAnnunciator = Ref("sim/cockpit2/annunciators/engine_fires");
        for(unsigned n=0;n<2;++n) {
            const string side = n ? "Right" : "Left";
            sep[n] = Ref(string("1-sim/anim/engineSeparation") + (n ? "R" : "L"));
            damage[n] = Ref(string("1-sim/anim/engineBroken") + (n ? "R" : "L"));
            cutoff[n] = Ref("1-sim/ckpt/cutoff" + side + "Lever/stat");
            if (!cutoff[n].scalar()) cutoff[n] = Ref("1-sim/ckpt/cutoff" + side + "Lever/anim");
            pull[n] = Ref("1-sim/ckpt/eng" + side + "FireSwitchPull/anim");
        }
    }
    static int bitValue(const Ref &r) {
        double v = r.scalar() ? r.get() : -1;
        return v==0 || v==1 ? int(v) : -1;
    }
    static std::array<int,2> booleans(const Ref &r) {
        std::array<int,2> values{};
        if (!(r.type & xplmType_IntArray) || XPLMGetDatavi(r.h,values.data(),0,2)!=2)
            values.fill(-1);
        return values;
    }
    void read(E &out,double t,bool ground,bool host) {
        out = {};
        if (!armed) return;
        out.armed = true;
        if (t < lastRead || t-lastRead > .35) evidence = {};
        lastRead=t;
        for (unsigned i=0;i<engineSlots;++i) {
            if (!faults[i].h) continue;
            const double v = faults[i].get();
            if (v != 6) {
                owned &= ~E::bit(i);
                proxies &= ~E::bit(i);
            }
            if (v != 0 && v != 6 && !(host && v>=1 && v<=5)) continue; // preserve FO schedules
            out.known |= E::bit(i);
            if (v==6) out.failed |= E::bit(i);
        }
        out.applied = out.failed & owned;
        const auto run = booleans(running), burn = booleans(burning), fires = booleans(fireAnnunciator);
        std::array<float,2> intensity{};
        if (!(fireLevel.type & xplmType_FloatArray) ||
            XPLMGetDatavf(fireLevel.h,intensity.data(),0,2)!=2) intensity.fill(-1);
        for (unsigned n=0;n<2;++n) {
            const auto mask = E::bit(n);
            // A lamp test cannot create an engine fire. Both the simulation
            // and the per-engine annunciator must independently indicate it.
            if (intensity[n]>=0 && intensity[n]<=1 && (fires[n]==0 || fires[n]==1)) {
                if (host || (intensity[n]==0 && !fires[n])) out.fireKnown |= mask;
                if (intensity[n]>0 && fires[n]) {
                    out.fireKnown |= mask;
                    out.fire |= mask;
                }
            }
            const double separation=sep[n].scalar() ? sep[n].get() : -1;
            if (separation>=0 && separation<=1) {
                out.sepKnown |= mask;
                // A model may animate the separation across several frames.
                if (separation>=.99) out.separated |= mask;
            }
            auto &e = evidence[n];
            const int lever = bitValue(cutoff[n]), handle = bitValue(pull[n]);
            bool up = run[n]==1 && burn[n]==1, down = run[n]==0 && burn[n]==0;
            if (up || down) {
                out.runningKnown |= mask;
                if (up) out.running |= mask;
            }
            // Learn RUN only after three continuous seconds of combustion
            // with the same FF lever position. Stop observing if a fire
            // handle is pulled, the lever moves or either signal disappears.
            if (ground || lever<0 || handle!=0 || (run[n]!=0 && run[n]!=1) ||
                (burn[n]!=0 && burn[n]!=1) || (e.lever>=0 && e.lever!=lever)) {
                e={};
                continue;
            }
            if (!up && !down) {
                if (e.uncertain<0) e.uncertain=t;
                if (!e.healthy || e.stopped || t-e.uncertain>.75) e={};
            } else e.uncertain=-1;
            if (up) {
                if (e.since<0 || e.stopped) {
                    e={}; e.since=t; e.lever=lever;
                }
                if (t-e.since>=3) e.healthy=true;
            }
            if (!e.healthy) {
                if (!up) e={};
                continue;
            }
            out.lossKnown |= mask;
            // An animation alone is insufficient. Both engine indicators
            // must go down. This is a power-loss proxy, never a diagnosis.
            if (down) e.stopped=true;
            if (e.stopped && down) out.lost |= mask;
        }
    }
    void baseline() {
        paired=false;
        previous={}; pending={}; evidence={};
        lastRead=lastPeer=-1;
    }
    void release(unsigned i) {
        auto b=E::bit(i);
        if (!(owned & b)) return;
        if (faults[i].h && faults[i].get()==6) faults[i].set(0);
        owned &= ~b;
        proxies &= ~b;
    }
    void stop() {
        for(unsigned i=0;i<engineSlots;++i) release(i);
        baseline();
        armed=false;
        message.clear();
    }
    void toggle(Session &s,double t) {
        if (armed) stop();
        else {
            check(canArm(s,t),"Park both XP12 FF aircraft offline with tow off");
            check(std::any_of(faults.begin(),faults.end(),[](const Ref &r){return r.h!=nullptr;}),
                  "No XP engine interface available");
            baseline(); writes=skipped=0; armed=true;
        }
        read(s.motion.extra.engines,t,s.motion.ground,s.host);
    }
    bool handles(size_t i, bool guard) const { return (armed || guard) && keys.at(i); }
    static bool proxyOn(const E &a,unsigned i) {
        auto mask=E::bit(i%2);
        if (i/2==3) return a.separated & mask;
        if (a.separated & mask) return false;
        if (i/2==2) return a.fire & mask;
        return i<2 && (a.lost & mask) && !(a.fire & mask);
    }
    static bool proxyRise(const E &a,const E &prior,unsigned i) {
        if (!proxyOn(a,i) || proxyOn(prior,i)) return false;
        auto m=E::bit(i%2);
        if (i/2==2) return (prior.fireKnown & m) && !(prior.fire & m);
        return i<2 ? (prior.lossKnown & m) && !(prior.lost & m) :
                     (prior.sepKnown & m) && !(prior.separated & m);
    }
    void note(Session &s,double t,const string &text) {
        message=text;
        s.note(text,t);
    }
    void apply(Session &s,double t) {
        auto &here=s.motion.extra.engines;
        const auto &src=s.other.extra.engines;
        if (!armed) return;
        if (!matches(s) || !s.practice() || !s.active || !s.clock.fresh(t) ||
            s.motion.extra.tugBusy() || s.other.extra.tugBusy() ||
            ((s.motion.extra.consent | s.other.extra.consent) & ExtraSystems::Tow)) {
            stop(); here={}; return;
        }
        if (!src.armed || !here.armed) {
            if (paired || owned) { stop(); here={}; }
            return;
        }
        if (s.motion.paused || s.other.paused) {
            pending={}; previous={}; evidence={}; lastPeer=-1; return;
        }
        if (!paired || lastPeer<0 || t-lastPeer>.35 || t<lastPeer) {
            pending={}; previous=src; paired=true; lastPeer=t; return;
        }
        lastPeer=t;
        if (s.host) return;
        unsigned newEvents=0;
        for(unsigned i=0;i<engineSlots;++i)
            if (previous.known & src.failed & ~previous.failed & E::bit(i)) ++newEvents;
        if (newEvents>4 || src.applied) {
            pending={};
            previous=src;
            note(s,t,"Engine event burst ignored / verify both aircraft");
            return;
        }
        for (unsigned i=0;i<engineSlots;++i) {
            unsigned n=i%2;
            auto bit=E::bit(i), mask=E::bit(n), side=E::side(n);
            auto &wait=pending[i];
            bool exact = src.failed & bit;
            bool proxy = proxyOn(src,i);
            if (owned & bit) {
                // Never infer recovery merely from a missing FF readback,
                // touchdown or a crew member shutting off fuel after a loss.
                if (exact) proxies &= ~bit;
                else if (proxies & bit) {
                    bool recovered=i<2 ? (src.running & mask) :
                        i/2==2 ? (src.fireKnown & mask) && !(src.fire & mask) :
                                 (src.sepKnown & mask) && !(src.separated & mask);
                    if (recovered || (src.failed & side) || (i<6 && (src.separated & mask)) ||
                        (i<2 && (src.fire & mask))) release(i);
                } else if (src.known & bit) release(i);
                continue;
            }
            if (previous.known & src.known & bit & ~previous.failed & src.failed) {
                wait={t,false};
            } else if (!s.motion.ground && !s.other.ground && !(src.failed & side) && proxyRise(src,previous,i)) {
                wait={t,true};
            }
            if (wait.since<0) continue;
            if ((wait.proxy && (!proxy || (src.failed & side) || s.motion.ground || s.other.ground)) ||
                (!wait.proxy && !exact) || t-wait.since>2.5) {
                wait={}; continue;
            }
            // A matching local event, even during the settling period, wins.
            bool stopped=(here.runningKnown & mask) && !(here.running & mask);
            bool local = (here.failed & bit) || (here.separated & mask) ||
                         (i/2==2 && (here.fire & mask)) ||
                         (wait.proxy && ((here.failed & side) || (here.fire & mask))) ||
                         ((i<4 || i/2==4) && (stopped || bitValue(damage[n])==1));
            bool unknown=wait.proxy && ((i<2 && !(here.runningKnown & mask)) ||
                                         (i/2==2 && !(here.fireKnown & mask)) ||
                                         (i/2==3 && !(here.sepKnown & mask)));
            if (local || unknown || !(here.known & bit) || !faults[i].h || faults[i].get()!=0) {
                ++skipped;
                note(s,t,engineLabel(i)+(local ? " / local engine already affected" :
                                                 " / preserve local schedule or missing XP ref"));
                wait={}; continue;
            }
            if (t-wait.since < (wait.proxy ? 1.25 : .45)) continue;
            bool fallback=wait.proxy;
            wait={};
            faults[i].set(6);
            if (faults[i].get()==6) {
                owned |= bit;
                if (fallback) proxies |= bit;
                ++writes;
                note(s,t,engineLabel(i)+(fallback ? " / XP fallback, check FF" : " / XP followed, check FF"));
            } else {
                ++skipped;
                note(s,t,engineLabel(i)+" / XP write refused, no retry");
            }
        }
        previous=src;
    }
};
} // namespace crew
