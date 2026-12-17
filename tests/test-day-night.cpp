#include "DayNightCycle.hpp"
#include "HeatColumnSolver.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace
{
void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void checkForcing()
{
    const DayNightCycle cycle(288.15, 10.0, 14.0);
    check(std::abs(cycle.surfaceK(14 * 3600) - 298.15) < 1e-10, "Wrong maximum");
    check(std::abs(cycle.surfaceK(2 * 3600) - 278.15) < 1e-10, "Wrong minimum");
    check(std::abs(cycle.surfaceK(8 * 3600) - 288.15) < 1e-10, "Wrong mean crossing");
    check(std::abs(cycle.surfaceK(1234.5) - cycle.surfaceK(1234.5 + 86400.0)) < 1e-10, "Wrong period");
    check(DayNightCycle(280.0, 0.0, 0.0).surfaceK(900.0) == 280.0, "Zero amplitude changed the temperature");

    try
    {
        DayNightCycle invalid(288.15, -1.0, 12.0);
    }
    catch (const std::invalid_argument&)
    {
        return;
    }
    throw std::runtime_error("Negative amplitude accepted");
}

void checkPeriodicSolution()
{
    // Solution harmonique exacte sur la colonne finie de longueur L.
    // T = moyenne + A Re[exp(i omega (t-t_pic)) sinh(q (L-z)) / sinh(q L)].
    // En effet alpha q² = i omega, le facteur vaut 1 en surface et 0 au fond.
    using Complex = std::complex<double>;
    constexpr double meanK = 288.15;
    constexpr double amplitude = 10.0;
    constexpr double alpha = 1e-6;
    constexpr double dz = 0.01;
    constexpr double dt = 60.0;
    constexpr int stepsPerDay = 1440;
    const DayNightCycle cycle(meanK, amplitude, 14.0);
    std::vector<double> t(101, meanK);
    const HeatColumnSolver heat(t.size(), dz, dt, alpha);
    const double length = (t.size() - 1) * dz;
    const double omega = 2.0 * std::acos(-1.0) / 86400.0;
    const Complex q = std::sqrt(Complex(0.0, omega / alpha));
    std::vector<Complex> response(t.size());
    for (std::size_t j = 0; j < t.size(); ++j)
        response[j] = std::sinh(q * (length - j * dz)) / std::sinh(q * length);

    double maxError = 0.0;
    for (int n = 1; n <= 15 * stepsPerDay; ++n)
    {
        heat.step(t, cycle.surfaceK(n * dt), meanK);
        if (n < 14 * stepsPerDay)
            continue;

        const Complex forcing = std::polar(amplitude, omega * (n * dt - 14.0 * 3600.0));
        for (std::size_t j = 0; j < t.size(); ++j)
        {
            const double exact = meanK + std::real(forcing * response[j]);
            check(std::isfinite(t[j]), "Non-finite temperature");
            maxError = std::max(maxError, std::abs(t[j] - exact));
        }
    }
    std::cout << "Day 15, max error = " << maxError << " K\n";
    check(maxError < 0.02, "Periodic temperature error exceeds 0.02 K");
}
} // namespace

int main()
{
    try
    {
        checkForcing();
        checkPeriodicSolution();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
