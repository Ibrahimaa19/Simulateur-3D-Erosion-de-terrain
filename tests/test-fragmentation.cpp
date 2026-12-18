#include "Fragmentation.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <omp.h>
#include <stdexcept>

namespace
{
class Grid : public Terrain
{
  public:
    Grid(int width, int height)
    {
        mWidth = width;
        mHeight = height;
        mData.assign(width * height, 0.0f);
    }
};

void check(bool valid, const char* message)
{
    if (!valid)
        throw std::runtime_error(message);
}

template <class F> void expectInvalid(F run)
{
    try
    {
        run();
    }
    catch (const std::invalid_argument&)
    {
        return;
    }
    throw std::runtime_error("Expected invalid_argument");
}

void checkEvents()
{
    Grid terrain(3, 2);
    terrain.setHeight(1, 1, -2.0f);
    FragmentationField field(terrain);
    std::vector<CrackState> cracks(6, {0.002, false});
    check(field.apply(cracks) == 0, "Subcritical crack detached material");
    cracks[4] = {0.016, true};
    check(field.apply(cracks) == 1, "Missing event");
    const auto& c = field.columns()[4];
    check(c.fragmented && std::abs(c.bedrockM + 2.001) < 1e-14, "Negative altitude or wrong index");
    check(std::abs(c.debrisM - 0.0015) < 1e-14 && std::abs(c.surfaceM() + 1.9995) < 1e-14, "Bulk density");
    check(std::abs(c.availableM - 0.999) < 1e-14, "Rock stock");
    check(terrain.getHeight(1, 1) == -2.0f, "Original terrain changed");
    check(field.apply(cracks) == 0, "Event counted twice");
    cracks[0] = {0.04, true};
    check(field.apply(cracks) == 1 && field.columns()[0].fragmented, "Later event ignored");
    check(std::abs(c.debrisM - 0.0015) < 1e-14 && field.columns()[1].debrisM == 0.0, "Unexpected transfer");
}

void checkStock()
{
    Grid terrain(1, 1);
    FragmentationParameters p;
    p.debrisKgM3 = p.rockKgM3;
    p.availableM = 0.00025;
    FragmentationField limited(terrain, p);
    check(limited.apply({{0.01, true}}) == 1, "Partial detachment");
    const auto& c = limited.columns()[0];
    check(c.availableM == 0.0 && std::abs(c.bedrockM + 0.00025) < 1e-15, "Stock exceeded");
    check(std::abs(c.surfaceM()) < 1e-15, "Equal densities should preserve height");
    p.availableM = 0;
    FragmentationField empty(terrain, p);
    check(empty.apply({{0.01, true}}) == 0 && empty.columns()[0].debrisM == 0, "No rock available");
}

void checkCoupling()
{
    Grid terrain(7, 5);
    omp_set_num_threads(1);
    TerrainHeatField heat(terrain);
    const auto loads = ThermalStress().advanceDay(heat, 0);
    const ParisLaw law;
    const std::vector<CrackState> initial(loads.size(), {0.0005, false});
    FragmentationField field(terrain);
    const auto first = law.advanceField(initial, loads, 146923);
    check(field.apply(first) == 0, "Premature fragmentation");
    const auto last = law.advanceField(first, loads, 1);
    check(field.apply(last) == 35 && field.apply(last) == 0, "Thermal fracture event");
}

void checkParallel()
{
    Grid terrain(61, 49);
    std::vector<CrackState> cracks(61 * 49);
    for (std::size_t i = 0; i < cracks.size(); ++i)
    {
        (*terrain.getData())[i] = static_cast<float>(i % 90) - 30.0f;
        cracks[i] = {0.02, i % 3 == 0};
    }
    FragmentationField serial(terrain), parallel(terrain);
    omp_set_num_threads(1);
    auto events = serial.apply(cracks);
    omp_set_num_threads(4);
    check(events == (cracks.size() + 2) / 3 && parallel.apply(cracks) == events, "Wrong event count");
    long double lost = 0, gained = 0;
    for (std::size_t i = 0; i < cracks.size(); ++i)
    {
        const auto& a = serial.columns()[i];
        const auto& b = parallel.columns()[i];
        check(a.bedrockM == b.bedrockM && a.debrisM == b.debrisM && a.availableM == b.availableM &&
                  a.fragmented == b.fragmented && a.fragmented == cracks[i].critical,
              "OpenMP mismatch");
        const double rock = ((*terrain.getData())[i] - a.bedrockM) * 2700;
        const double debris = a.debrisM * 1800;
        check(std::abs(rock - debris) < 1e-10, "Local mass balance");
        lost += rock;
        gained += debris;
    }
    check(std::abs(lost - gained) < 1e-10L * gained && gained > 0, "Global mass balance");
}

void checkInvalid()
{
    Grid terrain(2, 1);
    FragmentationField field(terrain);
    expectInvalid([&] { field.apply({}); });
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (double a : {nan, -1.0, 0.0})
        expectInvalid([&] { field.apply({{0.01, true}, {a, true}}); });
    check(!field.columns()[0].fragmented, "Invalid batch partially committed");
    FragmentationParameters p;
    p.debrisKgM3 = 0;
    expectInvalid([&] { FragmentationField bad(terrain, p); });
    p = {};
    p.availableM = -1;
    expectInvalid([&] { FragmentationField bad(terrain, p); });
    p = {};
    p.detachedM = nan;
    expectInvalid([&] { FragmentationField bad(terrain, p); });
}
} // namespace

int main()
{
    try
    {
        omp_set_dynamic(0);
        omp_set_num_threads(1);
        checkEvents();
        checkStock();
        checkCoupling();
        checkParallel();
        checkInvalid();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
