#include "HeatColumnSolver.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

HeatColumnSolver::HeatColumnSolver(std::size_t nodeCount, double dz, double dt, double diffusivity)
{
    const auto positive = [](double x) { return std::isfinite(x) && x > 0.0; };
    if (nodeCount < 3 || !positive(dz) || !positive(dt) || !positive(diffusivity))
        throw std::invalid_argument("Invalid heat column discretization");

    const double r = diffusivity * dt / (dz * dz);
    const double diagonal = 1.0 + 2.0 * r;
    if (!positive(r) || !std::isfinite(diagonal))
        throw std::invalid_argument("Heat diffusion number out of range");

    // Euler implicite : -r T[i-1] + (1+2r) T[i] - r T[i+1] = T_old[i].
    // Factorisation de Thomas, identique pour tous les pas de temps.
    mInterior.reserve(nodeCount - 2);
    double previousWeight = 0.0;
    for (std::size_t i = 1; i < nodeCount - 1; ++i)
    {
        const double inversePivot = 1.0 / (diagonal - r * previousWeight);
        const double weight = r * inversePivot;
        mInterior.push_back({inversePivot, weight});
        previousWeight = weight;
    }
}

void HeatColumnSolver::step(std::vector<double>& temperature, double surfaceK, double bottomK) const
{
    if (temperature.size() != mInterior.size() + 2)
        throw std::invalid_argument("Unexpected heat column size");

    const auto valid = [](double t) { return std::isfinite(t) && t >= 0.0; };
    if (!valid(surfaceK) || !valid(bottomK) || !std::all_of(temperature.begin() + 1, temperature.end() - 1, valid))
        throw std::invalid_argument("Invalid absolute temperature");

    // Les bords de Dirichlet interviennent dans les deux balayages.
    temperature.front() = surfaceK;
    temperature.back() = bottomK;
    for (std::size_t i = 1; i + 1 < temperature.size(); ++i)
    {
        const auto& c = mInterior[i - 1];
        temperature[i] = c.inversePivot * temperature[i] + c.weight * temperature[i - 1];
    }
    for (std::size_t i = temperature.size() - 2; i > 0; --i)
        temperature[i] += mInterior[i - 1].weight * temperature[i + 1];
}