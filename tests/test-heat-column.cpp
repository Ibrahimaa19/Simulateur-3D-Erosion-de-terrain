#include "HeatColumnSolver.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace
{
void check(bool condition, const char* message)
{
    if (!condition)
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
    throw std::runtime_error("Expected std::invalid_argument");
}

void checkBoundaryConditions()
{
    // Un seul point intérieur et r = 1. Les deux bords changent au même instant.
    const HeatColumnSolver solver(3, 0.01, 100.0, 1e-6);
    std::vector<double> t(3, 285.0);
    solver.step(t, 309.0, 276.0);
    check(t.front() == 309.0 && t.back() == 276.0, "Incorrect boundary values");
    check(std::abs(t[1] - 290.0) < 1e-11, "Incorrect implicit update");

    // Un profil linéaire doit rester stationnaire, même pour r = 36.
    const HeatColumnSolver largeStep(5, 0.01, 3600.0, 1e-6);
    std::vector<double> profile{300.0, 295.0, 290.0, 285.0, 280.0};
    for (int step = 0; step < 24; ++step)
        largeStep.step(profile, 300.0, 280.0);
    for (std::size_t i = 0; i < profile.size(); ++i)
        check(std::abs(profile[i] - (300.0 - 5.0 * i)) < 1e-10, "Stationary profile drifted");
}

// Sur 1 m, T(z,t) = 280 + 10 sin(pi z) exp(-alpha pi² t).
// On garde la durée physique fixe et dt proportionnel à dz².
double decayError(int intervals)
{
    const double pi = std::acos(-1.0);
    const double alpha = 1e-6;
    const double dz = 1.0 / intervals;
    const double dt = dz * dz / alpha;
    const int steps = intervals * intervals / 16;
    std::vector<double> t(intervals + 1);
    const HeatColumnSolver solver(t.size(), dz, dt, alpha);
    for (int i = 0; i <= intervals; ++i)
        t[i] = 280.0 + 10.0 * std::sin(pi * i * dz);
    for (int n = 0; n < steps; ++n)
        solver.step(t, 280.0, 280.0);

    const double amplitude = 10.0 * std::exp(-alpha * pi * pi * steps * dt);
    double error = 0.0;
    for (int i = 0; i <= intervals; ++i)
    {
        const double exact = 280.0 + amplitude * std::sin(pi * i * dz);
        check(std::isfinite(t[i]), "Non-finite computed temperature");
        error = std::max(error, std::abs(t[i] - exact));
    }
    std::cout << intervals << " intervals, max error = " << error << " K\n";
    return error;
}

void checkInvalidInput()
{
    expectInvalid([] { HeatColumnSolver(2, 0.01, 100.0, 1e-6); });
    expectInvalid([] { HeatColumnSolver(3, 0.0, 100.0, 1e-6); });
    expectInvalid([] { HeatColumnSolver(3, 0.01, -1.0, 1e-6); });
    expectInvalid([] { HeatColumnSolver(3, 0.01, 100.0, 0.0); });

    const HeatColumnSolver solver(3, 0.01, 100.0, 1e-6);
    std::vector<double> t(3, 285.0);
    expectInvalid([&] { solver.step(t, 295.0, std::numeric_limits<double>::quiet_NaN()); });
    check(t.front() == 285.0, "Invalid step changed the profile");
    t.pop_back();
    expectInvalid([&] { solver.step(t, 295.0, 280.0); });
}
} // namespace

int main()
{
    try
    {
        checkBoundaryConditions();
        checkInvalidInput();
        const double coarse = decayError(16);
        const double medium = decayError(32);
        const double fine = decayError(64);
        check(fine < 0.01, "Maximum error exceeds 0.01 K on the finest grid");
        for (double ratio : {coarse / medium, medium / fine})
            check(ratio > 3.8 && ratio < 4.2, "Unexpected convergence rate");
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}