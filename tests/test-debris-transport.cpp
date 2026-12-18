#include "DebrisTransport.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <omp.h>
#include <stdexcept>

namespace
{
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

RockColumn cell(double bedrock, double debris = 0.0)
{
    return {bedrock, debris, 1.0, false};
}

void checkTwoCells()
{
    // dx=2, r=1/8, seuil vertical=1. Différence de surface = 2.
    const TransportParameters p{2.0, 0.5, 1.0, 0.5};
    DebrisTransport pair(2, 1, {cell(1, 1), cell(0)}, p);
    pair.advance(0);
    check(pair.volumeM3() == 4.0 && pair.columns()[0].debrisM == 1.0, "Zero steps or cell area");
    pair.advance(1);
    check(pair.columns()[0].debrisM == 0.875 && pair.columns()[1].debrisM == 0.125, "Two-cell flux");
    pair.advance(199);
    check(std::abs(pair.columns()[1].debrisM - 0.5) < 1e-14, "Equilibrium at critical slope");
    check(std::abs(pair.volumeM3() - 4) < 1e-13, "Closed boundary");
    DebrisTransport vertical(1, 2, {cell(0), cell(1, 1)}, p);
    vertical.advance(1);
    check(vertical.columns()[0].debrisM == 0.125, "Vertical face");
}

void checkStockAndBoundaries()
{
    std::vector<RockColumn> grid(9, cell(0));
    grid[4] = cell(10, 0.25);
    DebrisTransport hill(3, 3, grid);
    hill.advance(1);
    check(hill.columns()[4].debrisM == 0.0, "Donor not emptied");
    for (int j : {1, 3, 5, 7})
        check(hill.columns()[j].debrisM == 0.0625, "Four-way split");
    for (int j : {0, 2, 6, 8})
        check(hill.columns()[j].debrisM == 0, "Diagonal leak");
    check(hill.volumeM3() == 0.25, "Mass lost during limiting");

    // La dernière colonne d'une ligne ne touche pas la première de la suivante.
    DebrisTransport edge(2, 2, {cell(10), cell(10, 0.1), cell(-20), cell(10)});
    edge.advance(20);
    check(edge.columns()[1].debrisM == 0.1 && edge.columns()[2].debrisM == 0.0, "Row wrapping or bare bedrock erosion");
    DebrisTransport isolated(1, 1, {cell(0, 0.25)});
    isolated.advance(4);
    check(isolated.columns()[0].debrisM == 0.25, "Open boundary");
    DebrisTransport resting(3, 1, {cell(0, 0.6), cell(0), cell(0, 0.2)});
    resting.advance(30);
    check(resting.columns()[1].debrisM == 0.0, "Motion below or at threshold");
}

// À seuil nul sur un socle plat, le modèle se réduit à la diffusion linéaire.
// Moyennes de cellule du mode cos(pi*x) sur [0,1] avec bords sans flux.
double diffusionError(int n)
{
    const double pi = std::acos(-1.0);
    const double dx = 1.0 / n;
    const double dt = 0.125 * dx * dx;
    const double t = 0.125;
    const double average = std::sin(pi * dx / 2) / (pi * dx / 2);
    std::vector<RockColumn> grid;
    for (int i = 0; i < n; ++i)
        grid.push_back(cell(0, 1.0 + 0.2 * average * std::cos(pi * (i + 0.5) * dx)));
    DebrisTransport solver(n, 1, grid, {dx, 1.0, dt, 0});
    solver.advance(n * n);
    double error = 0;
    for (int i = 0; i < n; ++i)
    {
        const double exact = 1.0 + 0.2 * average * std::cos(pi * (i + 0.5) * dx) * std::exp(-pi * pi * t);
        error = std::max(error, std::abs(solver.columns()[i].debrisM - exact));
    }
    std::cout << n << " cells, diffusion error = " << error << " m\n";
    return error;
}

void checkConvergence()
{
    const double a = diffusionError(16);
    const double b = diffusionError(32);
    const double c = diffusionError(64);
    check(a / b > 3.9 && a / b < 4.1 && b / c > 3.9 && b / c < 4.1, "Diffusion convergence");
}

void checkParallel()
{
    constexpr int w = 33, h = 19;
    std::vector<RockColumn> grid;
    for (int i = 0; i < w * h; ++i)
        grid.push_back({std::sin(0.7 * i) * 3.0, 0.01 * (i % 13), 0.9, i % 2 == 0});
    DebrisTransport a(w, h, grid), b(w, h, grid);
    const double v0 = a.volumeM3();
    omp_set_num_threads(1);
    a.advance(300);
    omp_set_num_threads(4);
    b.advance(100);
    b.advance(200);
    check(std::abs(b.volumeM3() - v0) < 1e-12 * v0, "Volume drift");
    for (std::size_t i = 0; i < grid.size(); ++i)
    {
        const auto& c = b.columns()[i];
        check(c.debrisM >= 0.0 && c.debrisM == a.columns()[i].debrisM, "Negative thickness or parallel mismatch");
        check(c.bedrockM == grid[i].bedrockM && c.fragmented == grid[i].fragmented &&
                  c.availableM == grid[i].availableM,
              "Altered rock state");
    }
}

void checkInputs()
{
    expectInvalid([] { DebrisTransport bad(2, 1, {cell(0)}); });
    expectInvalid([] { DebrisTransport bad(1, 1, {cell(0, -1)}); });
    expectInvalid([] { DebrisTransport bad(1, 1, {cell(std::numeric_limits<double>::quiet_NaN())}); });
    expectInvalid([] { DebrisTransport bad(1, 1, {cell(0)}, {1, 0.251, 1, 0}); });
    expectInvalid([] { DebrisTransport bad(1, 1, {cell(0)}, {0, 1, 1, 0}); });
    expectInvalid([] { DebrisTransport bad(1, 1, {cell(0)}, {1, 0.2, 1, -1}); });
}

} // namespace

int main()
{
    try
    {
        omp_set_dynamic(0);
        omp_set_num_threads(1);
        checkTwoCells();
        checkStockAndBoundaries();
        checkConvergence();
        checkParallel();
        checkInputs();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
