#include "ThermalStress.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

double StressCycle::tensileRangePa() const
{
    return std::max(0.0, maxPa) - std::max(0.0, minPa);
}

ThermalStress::ThermalStress(const RockProperties& rock) : mReferenceK(rock.referenceK)
{
    if (!std::isfinite(rock.youngPa) || rock.youngPa <= 0.0 || !std::isfinite(rock.poisson) || rock.poisson <= -1.0 ||
        rock.poisson >= 0.5 || !std::isfinite(rock.grainAlphaPerK) || !std::isfinite(rock.matrixAlphaPerK) ||
        !std::isfinite(mReferenceK) || mReferenceK < 0.0)
        throw std::invalid_argument("Invalid thermoelastic properties");

    // En contraintes planes équibiaxiales, la déformation élastique tangentielle vaut
    // (1 - nu) * sigma / E. Elle compense la différence entre dilatation imposée et libre.
    mSlopePaPerK = rock.youngPa * (rock.matrixAlphaPerK - rock.grainAlphaPerK) / (1.0 - rock.poisson);
    if (!std::isfinite(mSlopePaPerK))
        throw std::overflow_error("Thermoelastic coefficient out of range");
}

double ThermalStress::stressPa(double temperatureK) const
{
    if (!std::isfinite(temperatureK) || temperatureK < 0.0)
        throw std::invalid_argument("Invalid temperature in kelvins");
    const double value = fromKelvin(temperatureK);
    if (!std::isfinite(value))
        throw std::overflow_error("Thermal stress out of range");
    return value;
}

std::vector<StressCycle> ThermalStress::advanceDay(TerrainHeatField& heat, int depthCm) const
{
    std::vector<double> temperatures;
    heat.sliceK(depthCm, temperatures); // Contrôle la profondeur avant toute avancée temporelle.
    const double inf = std::numeric_limits<double>::infinity();
    std::vector<StressCycle> cycles(temperatures.size(), {inf, -inf});

    // Un seul plan de températures et deux extrêmes par cellule, sans stocker les 1 440 instants.
    for (int n = 0; n < TerrainHeatField::stepsPerDay; ++n)
    {
        if (n != 0)
            heat.sliceK(depthCm, temperatures);

        bool invalid = false;
#pragma omp parallel for schedule(static) reduction(|| : invalid)
        for (std::size_t i = 0; i < cycles.size(); ++i)
        {
            const double value = fromKelvin(temperatures[i]);
            invalid = invalid || !std::isfinite(value) || temperatures[i] < 0.0;
            cycles[i].minPa = std::min(cycles[i].minPa, value);
            cycles[i].maxPa = std::max(cycles[i].maxPa, value);
        }
        // Les exceptions restent hors de la région OpenMP.
        if (invalid)
            throw std::runtime_error("Invalid temperature or thermal stress in field");

        heat.step();
    }
    return cycles;
}
