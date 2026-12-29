// Single-thread microbenchmark. Only this executable replaces operator new.
// The fixture supplies fake XPLM functions. No game, sockets or aircraft files.
#include <cstdlib>
#include <new>
#include <cstdio>
#define CREW_FIXTURE_ONLY
#include "plugin_test.cpp"

static thread_local bool measuring = false;
static thread_local unsigned long allocations = 0;
void *operator new(std::size_t n) {
    if (measuring)
        ++allocations;
    if (void *ptr = std::malloc(n ? n : 1))
        return ptr;
    throw std::bad_alloc();
}
void operator delete(void *ptr) noexcept { std::free(ptr); }
void operator delete(void *ptr, std::size_t) noexcept { std::free(ptr); }

int main() {
    Session s;
    Simulator sim(s);
    for (auto key : {"local_x", "local_y", "local_z", "local_vx", "local_vy", "local_vz",
                     "P", "Q", "R", "latitude", "longitude", "elevation"})
        data[sim.pos + key].type = xplmType_Double;
    data[sim.pos + "q"] = {xplmType_FloatArray, 0, "", {1, 0, 0, 0}};
    data[sim.throttle].type = xplmType_FloatArray;
    for (auto k : {"yoke_pitch_ratio", "yoke_roll_ratio", "yoke_heading_ratio", "left_brake_ratio",
                   "right_brake_ratio", "elevator_trim", "parking_brake_ratio"})
        data[sim.control + k].type = xplmType_Float;
    data[Simulator::emptyPath].v = 150000;
    data[Simulator::tankPath].type = xplmType_FloatArray;
    data[Simulator::payloadPath].v = 15000;
    data[Simulator::cgPath].v = .32;
    data[Simulator::percentPath].v = 27;
    data["sim/flightmodel/weight/m_total"].v = 165000;
    data["sim/flightmodel/weight/m_fuel_total"].v = 0;
    data["sim/flightmodel/engine/ENGN_N1_"].type = xplmType_FloatArray;
    s.host = false;
    s.common = sim.bind({"B77W", "020613", 12});
    s.helloSeen = s.active = true;
    s.clock.last = sim.t = 10;
    s.other.stick[0] = .3f;
    auto frame = [&] {
        sim.t += .016;
        s.clock.last = sim.t;
        s.motion = sim.sample();
        sim.follow();
        sim.afterFlightModel(sim.t);
        sim.prev = sim.t;
    };
    for (int i = 0; i < 300; ++i)
        frame();
    assert(s.motion.mass == 165000 && std::abs(s.motion.stick[0] - .3f) < .001f);
    constexpr int n = 20000;
    std::array<double, 5> times{};
    for (double &duration : times) {
        allocations = 0;
        const double start = now();
        measuring = true;
        for (int i = 0; i < n; ++i)
            frame();
        measuring = false;
        duration = (now() - start) * 1e6 / n;
        std::printf("%d frames  %.3f us/frame  %.2f operator new calls/frame\n",
                    n, duration, double(allocations) / n);
    }
    std::sort(times.begin(), times.end());
    std::printf("Median mock motion time %.3f us/frame\n", times[2]);
    sim.clear();
}
