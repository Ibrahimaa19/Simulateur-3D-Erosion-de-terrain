#include "TerrainHeatField.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <omp.h>
#include <stdexcept>
#include <vector>

namespace
{
void check(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

class TestTerrain : public Terrain
{
  public:
    TestTerrain(int width, int height, float spacing)
    {
        mWidth = width;
        mHeight = height;
        mXzFactor = 1.0f / spacing;
        mData.resize(width * height);
    }
};

void advance(TerrainHeatField& field, int minutes)
{
    for (int i = 0; i < minutes; ++i)
        field.step();
}

void checkAspect()
{
    // Deux crêtes. Les bords opposés regardent respectivement vers l'ouest/est et le nord/sud.
    TestTerrain terrain(7, 5, 1.0f);
    TestTerrain scaled(7, 5, 2.0f);
    for (int z = 0; z < 5; ++z)
        for (int x = 0; x < 7; ++x)
        {
            const float h = 10 - std::abs(x - 3) - std::abs(z - 2);
            terrain.setHeight(x, z, h);
            scaled.setHeight(x, z, 2 * h);
        }
    TerrainHeatField a(terrain), b(scaled);
    advance(a, 9 * 60);
    check(a.temperatureK(6, 2, 0) > a.temperatureK(0, 2, 0), "East should be warmer at 09:00");
    advance(a, 3 * 60);
    check(a.temperatureK(3, 4, 0) > a.temperatureK(3, 0, 0), "South should be warmer at noon");
    advance(a, 3 * 60);
    check(a.temperatureK(6, 2, 0) < a.temperatureK(0, 2, 0), "West should be warmer at 15:00");
    advance(b, 15 * 60);
    std::vector<double> left, right;
    a.sliceK(10, left);
    b.sliceK(10, right);
    check(left == right, "The same physical slopes should give the same result");
    advance(a, 6 * 60);
    check(a.temperatureK(6, 2, 0) == a.temperatureK(0, 2, 0), "Solar correction at night");
    check(a.temperatureK(6, 2, 10) != a.temperatureK(0, 2, 10), "Lost the subsurface thermal history");
}

// Résolution directe de 15 colonnes indépendantes sur un relief parabolique.
// Les pentes sont calculées à la main, y compris les différences unilatérales aux bords.
void checkDirectColumns()
{
    TestTerrain terrain(5, 3, 2.0f);
    for (int z = 0; z < 3; ++z)
        for (int x = 0; x < 5; ++x)
            terrain.setHeight(x, z, (x - 2) * (x - 2) + (z - 1) * (z - 1));
    const auto initial = *terrain.getData();
    const double slopesX[] = {-1.5, -1.0, 0.0, 1.0, 1.5};
    const double slopesZ[] = {-0.5, 0.0, 0.5};
    const double c = std::sqrt(0.5);
    const DayNightCycle cycle(288.15, 10.0, 14.0);
    const HeatColumnSolver heat(101, 0.01, 60.0, 1e-6);
    TerrainHeatField field(terrain);
    std::vector<std::vector<double>> direct(15, std::vector<double>(101, 288.15));
    double error = 0.0;
    for (int n = 1; n <= 2 * 1440; ++n)
    {
        field.step();
        const int minutes = n % 1440;
        const int interval = minutes / 180;
        const double f = (minutes % 180) / 180.0;
        for (int z = 0; z < 3; ++z)
            for (int x = 0; x < 5; ++x)
            {
                const double hx = slopesX[x], hz = slopesZ[z];
                const double norm = std::sqrt(1.0 + hx * hx + hz * hz);
                const double morning = std::max(0.0, (0.5 - c * hx - 0.5 * hz) / norm) - 0.5;
                const double noon = std::max(0.0, c * (1.0 - hz) / norm) - c;
                const double evening = std::max(0.0, (0.5 + c * hx - 0.5 * hz) / norm) - 0.5;
                const double correction[] = {0, 0, 0, morning, noon, evening, 0, 0, 0};
                const double forcing = (1 - f) * correction[interval] + f * correction[interval + 1];
                auto& column = direct[z * 5 + x];
                heat.step(column, cycle.surfaceK(n * 60.0) + 8.0 * forcing, 288.15);
                for (int d = 0; d <= 100; ++d)
                {
                    const double diff = std::abs(column[d] - field.temperatureK(x, z, d));
                    check(std::isfinite(diff), "Non-finite temperature");
                    error = std::max(error, diff);
                }
            }
    }
    std::cout << "Direct columns vs reconstructed profiles, max difference = " << error << " K\n";
    check(error < 1e-6, "Unexpected reconstruction error");
    check(*terrain.getData() == initial, "Terrain modified by the thermal model");
}

void checkParallel()
{
    TestTerrain terrain(81, 37, 1.0f);
    for (int z = 0; z < 37; ++z)
        for (int x = 0; x < 81; ++x)
            terrain.setHeight(x, z, static_cast<float>(std::sin(0.2 * x) * std::cos(0.3 * z)));
    omp_set_num_threads(1);
    TerrainHeatField serial(terrain);
    advance(serial, 800);
    std::vector<double> ref, result;
    serial.sliceK(7, ref);
    omp_set_num_threads(4);
    TerrainHeatField parallel(terrain);
    advance(parallel, 800);
    parallel.sliceK(7, result);
    check(ref.size() == 81 * 37 && result == ref, "Results differ across thread counts");
    for (int z = 0; z < 37; ++z)
        for (int x = 0; x < 81; ++x)
            check(result[z * 81 + x] == serial.temperatureK(x, z, 7), "Incorrect slice layout");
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

void checkBounds()
{
    Terrain empty;
    expectError<std::invalid_argument>([&] { TerrainHeatField invalid(empty); });
    TestTerrain point(1, 1, 1.0f);
    TerrainHeatField flat(point);
    advance(flat, 840);
    check(std::abs(flat.temperatureK(0, 0, 0) - 298.15) < 1e-10, "Wrong flat surface temperature");
    check(flat.temperatureK(0, 0, 100) == 288.15, "Wrong bottom temperature");
    expectError<std::out_of_range>([&] { flat.temperatureK(0, 0, 101); });
    expectError<std::out_of_range>([&] { flat.temperatureK(0, -1, 10); });
    point.setHeight(0, 0, std::numeric_limits<float>::quiet_NaN());
    expectError<std::invalid_argument>([&] { TerrainHeatField invalid(point); });
}
} // namespace

int main()
{
    try
    {
        omp_set_dynamic(0);
        omp_set_num_threads(1);
        checkBounds();
        checkAspect();
        checkDirectColumns();
        checkParallel();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
