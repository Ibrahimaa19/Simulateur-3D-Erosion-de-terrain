#include "PerlinNoiseTerrain.hpp"
#include "PhysicsPreview.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace std::chrono_literals;
namespace
{
void require(bool ok, const char* why)
{
    if (!ok)
        throw std::runtime_error(why);
}
bool next(PhysicsPreview& p, Terrain& t)
{
    auto until = std::chrono::steady_clock::now() + 30s;
    while (p.busy())
    {
        p.poll(t);
        if (p.takeFrameUpdate())
            return true;
        require(std::chrono::steady_clock::now() < until, "Timeout");
        std::this_thread::sleep_for(100us);
    }
    require(p.error().empty(), "Unexpected error");
    return false;
}
void run()
{
    PerlinNoiseTerrain t;
    std::srand(42);
    t.CreatePerlinNoise(128, 128, 0, 60, 1, 0.0125f);
    const auto base = *t.getData();
    PhysicsPreview p;
    p.start(t);
    require(!next(p, t) && p.ready(), "Direct result");
    const auto result = p.result();
    const auto final = *t.getData();
    p.finish(t, false);
    p.poll(t);
    p.start(t, true);
    p.pause(true);
    int count = 0;
    std::size_t fractures = 0;
    for (;;)
    {
        p.stepOnce();
        if (!next(p, t))
            break;
        ++count;
        const auto& f = p.frame();
        require(p.paused() && *t.getData() == base, "Preview changed CPU surface early");
        require(f.pixels.size() == 3 * base.size(), "Texture dimensions");
        require(f.fractured >= fractures, "Lost fracture");
        fractures = f.fractured;
        if (count <= 48)
        {
            require(f.phase == PhysicsPreview::Heat && f.index == count, "Heat frames");
            require(std::abs(f.pixels[1] + 0.4 * (f.pixels[0] - 15.0)) < 1e-5, "Thermal stress sign or units");
        }
        else if (count <= 148)
            require(f.phase == PhysicsPreview::Fatigue && f.cycles == (count - 48) * 9000, "Fatigue blocks");
        else
            require(f.phase == PhysicsPreview::Transport && f.index == count - 148 &&
                        std::abs(f.volume - result.beforeM3) < 1e-10,
                    "Transport step or volume");
        if (count == 1 || count == 120 || count == 150)
        {
            std::this_thread::sleep_for(25ms);
            p.poll(t);
            require(!p.takeFrameUpdate() && p.paused(), "Pause skipped a frame");
        }
    }
    require(count == 248 && p.ready() && *t.getData() == final, "Surface mismatch");
    const auto& r = p.result();
    require(r.fractured == result.fractured && fractures == r.fractured && r.deltaM == result.deltaM &&
                r.eroded == result.eroded && r.deposited == result.deposited && r.beforeM3 == result.beforeM3 &&
                r.afterM3 == result.afterM3,
            "Live/direct difference");
    std::cout << count << " frames, " << fractures << " critical, " << r.eroded << " eroded, " << r.deposited
              << " deposited, volume " << r.afterM3 << " m3\n";
    p.finish(t, false);
    p.poll(t);
    p.showDebris = false;
    p.showMotion(t);
    require(p.live() && p.showDebris && !p.showMap && p.framesPerSecond <= 6, "Motion controls");
    for (int k = 0; k <= 100; ++k)
    {
        p.stepOnce();
        require(next(p, t), "Missing motion frame");
        const auto& f = p.frame();
        require(f.phase == PhysicsPreview::Transport && f.index == k, "Transport ordering");
        require(f.fractured == fractures && std::abs(f.volume - result.beforeM3) < 1e-10, "Mass or critical count");
        if (k == 0)
            require(!f.eroded && !f.deposited && f.high > 0.0, "Starting stock");
        if (k == 1)
            require(f.eroded > 0 && f.deposited > 0, "First redistribution");
        p.showDebris = !p.showDebris;
        if (k == 100)
            for (std::size_t i = 0; i < base.size(); ++i)
                require(f.pixels[3 * i + 1] == result.heightChangeM[i] && f.pixels[3 * i + 2] == result.debrisM[i],
                        "Last displacement");
    }
    p.stepOnce();
    require(!next(p, t) && p.ready() && *t.getData() == final && p.result().deltaM == result.deltaM,
            "Motion changed result");
    p.finish(t, false);
    p.poll(t);
    require(*t.getData() == base && p.showMap && !p.showDebris && p.framesPerSecond == 12, "Motion restore");
    p.settings.limitSpeed = true;
    p.settings.steps = 8;
    p.showMotion(t);
    std::vector<float> previous;
    for (int k = 0; k <= p.settings.steps; ++k)
    {
        p.stepOnce();
        require(next(p, t), "Missing bounded step");
        const auto& f = p.frame();
        require(std::abs(f.volume - result.beforeM3) < 1e-10, "Bounded volume");
        double sum = 0;
        for (std::size_t i = 2; i < f.pixels.size(); i += 3)
        {
            require(f.pixels[i] >= 0 && (!k || f.pixels[i] + 1e-9 >= previous[i] * 0.75), "Outgoing flux bound");
            sum += f.pixels[i];
        }
        require(std::abs(sum - f.volume) < 1e-6, "Material texture volume");
        if (k == 1)
            require(f.eroded && f.deposited, "No bounded flux");
        previous = f.pixels;
    }
    p.stepOnce();
    require(!next(p, t) && p.ready(), "Bounded end");
    const auto bounded = p.result().debrisM;
    p.finish(t, false);
    p.poll(t);
    p.start(t);
    require(!next(p, t) && p.ready() && p.result().debrisM == bounded, "Bounded replay mismatch");
    p.finish(t, false);
    p.poll(t);
    p.settings.limitSpeed = false;
    p.settings.steps = 0;
    p.showMotion(t);
    require(!p.active(), "Transport with no steps");
    p.settings.steps = 100;
    p.start(t, true);
    require(next(p, t), "Live start");
    p.pause(true);
    p.pause(false);
    require(next(p, t) && p.frame().index == 2, "Resume");
    p.pause(true);
    p.stop();
    require(!next(p, t) && !p.active() && *t.getData() == base, "Cancel during pause");
    p.settings = {0, 0, 0};
    p.start(t, true);
    count = 0;
    do
    {
        p.stepOnce();
        if (!next(p, t))
            break;
        ++count;
    } while (count < 55);
    require(count == 49 && p.ready() && !p.result().fractured && *t.getData() == base, "Zero cycles/steps");
    p.finish(t, false);
    p.start(t, true);
    require(next(p, t), "Restart");
    // Sortie pendant une pause, le destructeur doit débloquer le producteur.
    p.pause(true);
}
} // namespace
int main()
{
    try
    {
        run();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
