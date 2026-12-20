#include "ReliefPlayer.hpp"
#include "PerlinNoiseTerrain.hpp"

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

void advanceTo(ReliefPlayer& player, std::uint64_t target)
{
    const auto limit = std::chrono::steady_clock::now() + 90s;
    while (player.completed() < target)
    {
        check(player.playing() && player.error.empty(), "Unexpected stop");
        check(std::chrono::steady_clock::now() < limit, "Timeout");
        player.tick(0.1f);
        std::this_thread::sleep_for(1ms);
    }
}

void continuous()
{
    PerlinNoiseTerrain t;
    std::srand(42);
    t.CreatePerlinNoise(48, 32, 0, 60, 1, 0.02f);
    const auto initial = *t.getData();
    ReliefPlayer p;
    p.start(t);
    check(p.active() && p.playing() && !p.hasSurface() && p.speed == 1, "Start");
    p.pause(true);
    p.tick(0.1f);
    check(!p.hasSurface(), "Pause during warmup");
    p.pause(false);
    advanceTo(p, 1);
    check(p.takeDirty() && !p.takeDirty(), "Upload flag");
    check(p.current().balance.events > 0 && p.current().low < 0, "No erosion");
    p.speed = 3.0f;
    const auto* data = p.pixels().data();
    const auto size = p.pixels().size();
    for (std::uint64_t i = 2; i <= 66; ++i)
    {
        advanceTo(p, i);
        check(p.playing() && p.completed() == i, "Old endpoint");
        check(p.pixels().size() == size && p.pixels().data() == data, "Display storage changed");
        check(std::abs(p.current().balance.massErrorKg) < 1e-5, "Mass drift");
    }
    const auto snapshot = p.pixels();
    p.pause(true);
    for (int i = 0; i < 10; ++i) p.tick(0.1f);
    check(snapshot == p.pixels(), "Pause drift");
    p.before = true;
    p.pause(false);
    p.tick(0.1f);
    check(snapshot == p.pixels(), "Before view drift");
    p.before = false;
    advanceTo(p, 67);
    p.tick(0.1f);
    const auto atStop = p.pixels();
    p.stop();
    p.pause(false);
    for (int i = 0; i < 20; ++i) p.tick(0.1f);
    check(p.stopped() && !p.playing() && p.pixels() == atStop, "Stop changed the displayed surface");
    check(*t.getData() == initial, "Source mutated");
    p.reset();
    check(!p.active() && p.completed() == 0 && p.pixels().empty(), "Reset");

    PerlinNoiseTerrain large;
    large.CreatePerlinNoise(516, 125, 0, 60, 1, 0.015f);
    p.start(large);
    check(p.width() == 172 && p.height() == 42 && p.stride() == 3, "Rectangular grid");
    advanceTo(p, 1);
    check(p.pixels().size() == 2 * 172 * 42, "Wrong texture dimensions");
    p.start(t);
    p.stop();
    check(p.stopped() && !p.hasSurface(), "Early stop");
    p.reset();
}

void deepBedrock()
{
    PerlinNoiseTerrain flat;
    flat.CreatePerlinNoise(8, 8, 0, 0, 1, 0.01f);
    MorphologyParameters params;
    params.rock.availableM = 0.001;
    params.fatigue.threshold = 0;
    params.fatigue.toughness = 1e-6;
    Morphology limited(flat, params);
    params.deepBedrock = true;
    Morphology deep(flat, params);
    check(limited.advance(3, 0).events == 64 && limited.advance(3, 0).events == 0, "Finite stock");
    for (int i = 0; i < 3; ++i)
    {
        const auto balance = deep.advance(3, 0);
        check(balance.events == 192 && std::abs(balance.massErrorKg) < 1e-8, "Deep substrate");
    }
    check(std::abs(deep.columns()[0].bedrockM + 0.009) < 1e-12, "Unbounded erosion depth");
}
} // namespace

int main()
{
    try
    {
        continuous();
        deepBedrock();
        std::cout << "Continuous playback, stop, reset, mass and stock OK\n";
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
