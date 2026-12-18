#include "DebrisTransport.hpp"
#include "PerlinNoiseTerrain.hpp"
#include "PhysicsPreview.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <omp.h>
#include <stdexcept>
#include <thread>

namespace
{
void check(bool valid, const char* message)
{
    if (!valid)
        throw std::runtime_error(message);
}
bool waitForResult(PhysicsPreview& p, Terrain& terrain)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    bool dirty = false;
    while (p.busy())
    {
        dirty = p.poll(terrain) || dirty;
        if (std::chrono::steady_clock::now() > deadline)
            throw std::runtime_error("Preview timeout");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return dirty;
}
void checkPreview()
{
    std::srand(42);
    PerlinNoiseTerrain terrain;
    terrain.CreatePerlinNoise(48, 32, 0, 60, 1, 0.0125f);
    const auto original = *terrain.getData();
    PhysicsPreview p;
    p.settings.depthCm = 0;
    p.start(terrain);
    check(p.busy() && *terrain.getData() == original, "Worker modified live terrain");
    check(waitForResult(p, terrain) && p.ready() && p.after(), "Preview not applied");
    const auto saved = *terrain.getData();
    const auto& r = p.result();
    check(saved != original && r.fractured == original.size(), "Unexpected fragmentation");
    check(r.eroded > 0 && r.deposited > 0 && std::abs(r.afterM3 - r.beforeM3) < 1e-12, "Incorrect mass or flux");
    check(terrain.getMaxHeight() == *std::max_element(saved.begin(), saved.end()), "Maximum not refreshed");
    for (std::size_t i = 0; i < saved.size(); ++i)
        check(std::abs(saved[i] - (original[i] + 0.0005 + static_cast<double>(r.deltaM[i]))) < 5e-6,
              "Incorrect map or height");
    check(!p.poll(terrain), "Redundant GPU update");
    p.select(terrain, false);
    check(p.poll(terrain) && *terrain.getData() == original && !p.after(), "Before view");
    p.select(terrain, true);
    check(p.poll(terrain) && *terrain.getData() == saved, "After view");
    p.finish(terrain, false);
    check(!p.active() && p.poll(terrain) && *terrain.getData() == original, "Restore failed");
    p.start(terrain);
    check(waitForResult(p, terrain), "Second launch");
    p.select(terrain, false);
    p.finish(terrain, true);
    check(!p.active() && p.poll(terrain) && *terrain.getData() == saved, "Keep from before view");
    p.settings.cycles = 0;
    p.start(terrain);
    check(waitForResult(p, terrain) && *terrain.getData() == saved && p.result().fractured == 0, "Zero cycles");
    p.finish(terrain, false);
    p.poll(terrain);
    p.settings.depthCm = 101;
    p.start(terrain);
    check(!waitForResult(p, terrain) && !p.error().empty() && !p.active() && *terrain.getData() == saved,
          "Error handling");
    p.settings = {};
    Terrain another = terrain;
    p.start(terrain);
    check(!waitForResult(p, another) && !p.error().empty() && *another.getData() == saved, "Stale result");
}
} // namespace
int main()
{
    try
    {
        checkPreview();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
