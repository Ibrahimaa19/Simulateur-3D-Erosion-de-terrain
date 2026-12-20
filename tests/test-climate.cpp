#include "PerlinNoiseTerrain.hpp"
#include "ReliefPlayer.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace std::chrono_literals;

namespace
{
void check(bool valid, const char* message)
{
    if (!valid) throw std::runtime_error(message);
}

void cycle(Terrain& t)
{
    TerrainHeatField heat(t, 1, 20.0), mild(t, 1, 10.0), still(t, 1, 0.0);
    for (int minute = 0; minute < 14 * TerrainHeatField::stepsPerDay; ++minute)
    {
        heat.step();
        mild.step();
        still.step();
    }
    for (int minute = 0; minute < TerrainHeatField::stepsPerDay; ++minute)
    {
        for (int x : {0, 27, 49})
        {
            constexpr int z = 18;
            const double value = heat.temperatureK(x,z,10);
            const double mean = TerrainHeatField::meanK;
            check(std::abs(mild.temperatureK(x,z,10) - mean - 0.5*(value - mean)) < 1e-8, "Forcing scale");
            check(still.temperatureK(x,z,10) == mean, "Isothermal slope");
        }
        heat.step();
        mild.step();
        still.step();
    }
}

void playback(Terrain& t)
{
    ReliefPlayer p;
    std::uint64_t last = 0;
    for (float amplitude : {0.0f, 10.0f, 20.0f})
    {
        p.dayRange = amplitude;
        p.start(t);
        const auto limit = std::chrono::steady_clock::now() + 45s;
        while (p.completed() == 0)
        {
            check(p.active() && std::chrono::steady_clock::now() < limit, "Climate calculation failed");
            p.tick(0.1f);
            std::this_thread::sleep_for(2ms);
        }
        const auto& f = p.current();
        std::cout << amplitude << " C range, " << f.balance.events << " failures, " << f.balance.removedM3
                  << " m3 removed, " << f.balance.massErrorKg << " kg residual\n";
        if (!amplitude)
            check(f.balance.events == 0 && f.balance.debrisM3 == 0 && p.playing(), "Isothermal stability");
        else
            check(f.balance.events > last, "Insufficient thermal response");
        last = f.balance.events;
        check(std::abs(f.balance.massErrorKg) < 1e-5, "Mass balance");
        p.stop();
    }
}
} // namespace

int main()
{
    try
    {
        std::srand(42);
        PerlinNoiseTerrain t;
        t.CreatePerlinNoise(96, 80, 0, 60, 1, 0.02f);
        cycle(t);
        playback(t);
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
