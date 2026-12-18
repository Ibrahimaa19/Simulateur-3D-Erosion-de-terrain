#include "ThermalStress.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <omp.h>
#include <stdexcept>

namespace
{
void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <class Error, class F> void expectError(F run)
{
    try
    {
        run();
    }
    catch (const Error&)
    {
        return;
    }
    throw std::runtime_error("Expected a validation error");
}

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

void checkMaterial()
{
    const ThermalStress model;
    check(model.stressPa(288.15) == 0.0, "Stress at reference temperature");
    check(std::abs(model.stressPa(278.15) - 4e6) < 1e-6, "Wrong tensile stress or units");
    check(std::abs(model.stressPa(298.15) + 4e6) < 1e-6, "Wrong compressive stress or units");

    RockProperties rock;
    std::swap(rock.matrixAlphaPerK, rock.grainAlphaPerK);
    check(ThermalStress(rock).stressPa(278.15) == -model.stressPa(278.15), "Sign after swapping phases");
    rock.matrixAlphaPerK = rock.grainAlphaPerK;
    check(ThermalStress(rock).stressPa(333.15) == 0.0, "Equal thermal expansions should give zero stress");

    // Vérification indépendante de la compatibilité des déformations avec un autre matériau.
    const RockProperties sample{36e9, 0.18, 8e-6, 3e-6, 300.0};
    const double sigma = ThermalStress(sample).stressPa(320.0);
    const double strain = (1 - sample.poisson) * sigma / sample.youngPa + sample.grainAlphaPerK * 20.0;
    check(std::abs(strain - sample.matrixAlphaPerK * 20.0) < 1e-15, "Incompatible strains");

    check(StressCycle{-6.0, -1.0}.tensileRangePa() == 0.0, "Pure compression");
    check(StressCycle{-6.0, 3.0}.tensileRangePa() == 3.0, "Mixed cycle");
    check(StressCycle{1.0, 3.0}.tensileRangePa() == 2.0, "Pure tension");

    expectError<std::invalid_argument>([&] { model.stressPa(-1.0); });
    expectError<std::invalid_argument>([&] { model.stressPa(std::numeric_limits<double>::quiet_NaN()); });
    for (double nu : {-1.0, 0.5})
    {
        rock.poisson = nu;
        expectError<std::invalid_argument>([&] { ThermalStress invalid(rock); });
    }
    rock.poisson = 0.25;
    rock.youngPa = 0.0;
    expectError<std::invalid_argument>([&] { ThermalStress invalid(rock); });
}

void checkFlatCycle()
{
    Grid terrain(2, 1);
    TerrainHeatField heat(terrain);
    const ThermalStress model;
    const auto top = model.advanceDay(heat, 0);
    check(top.size() == 2, "Wrong grid size");
    for (const auto& cell : top)
    {
        check(std::abs(cell.minPa + 4e6) < 1e-6, "Wrong daily minimum");
        check(std::abs(cell.maxPa - 4e6) < 1e-6, "Wrong daily maximum");
        check(std::abs(cell.rangePa() - 8e6) < 1e-6, "Wrong full range");
        check(std::abs(cell.tensileRangePa() - 4e6) < 1e-6, "Wrong positive range");
    }
    const auto bottom = model.advanceDay(heat, 100);
    check(bottom[0].minPa == 0.0 && bottom[0].maxPa == 0.0, "Wrong stress at fixed bottom");
    const double before = heat.temperatureK(0, 0, 10);
    expectError<std::out_of_range>([&] { model.advanceDay(heat, 101); });
    check(heat.temperatureK(0, 0, 10) == before, "Invalid depth advanced time");
    std::cout << "Flat surface: min = " << top[0].minPa / 1e6 << " MPa, max = " << top[0].maxPa / 1e6 << " MPa\n";
}

void checkField()
{
    Grid terrain(7, 3);
    for (int z = 0; z < 3; ++z)
        for (int x = 0; x < 7; ++x)
            terrain.setHeight(x, z, static_cast<float>((x - 3) * (x - 3) - z * z));
    const auto heights = *terrain.getData();
    const ThermalStress model;
    TerrainHeatField serial(terrain), parallel(terrain), direct(terrain);

    // Oracle indépendant de sliceK : extrema de température cellule par cellule.
    std::vector<double> cold(21, 1e9), hot(21, 0.0);
    for (int n = 0; n < 1440; ++n)
    {
        for (int z = 0; z < 3; ++z)
            for (int x = 0; x < 7; ++x)
            {
                const double t = direct.temperatureK(x, z, 10);
                const int i = z * 7 + x;
                cold[i] = std::min(cold[i], t);
                hot[i] = std::max(hot[i], t);
            }
        direct.step();
    }
    const auto ref = model.advanceDay(serial, 10);
    omp_set_num_threads(4);
    const auto actual = model.advanceDay(parallel, 10);
    check(ref.size() == 21 && actual.size() == 21, "Wrong slice size");
    double error = 0.0;
    for (std::size_t i = 0; i < ref.size(); ++i)
    {
        check(ref[i].minPa == actual[i].minPa && ref[i].maxPa == actual[i].maxPa, "OpenMP mismatch");
        error = std::max(error, std::abs(actual[i].minPa - 4e5 * (288.15 - hot[i])));
        error = std::max(error, std::abs(actual[i].maxPa - 4e5 * (288.15 - cold[i])));
    }
    check(error < 1e-6, "Stress extrema do not match temperature extrema");
    check(parallel.temperatureK(1, 0, 20) == direct.temperatureK(1, 0, 20), "Wrong end time");
    check(*terrain.getData() == heights, "Changed terrain heights");
    std::cout << "Direct vs field, max difference = " << error << " Pa\n";
}
} // namespace

int main()
{
    try
    {
        omp_set_dynamic(0);
        omp_set_num_threads(1);
        checkMaterial();
        checkFlatCycle();
        checkField();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
