#include "ParisLaw.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

ParisLaw::ParisLaw(const ParisParameters& parameters) : mParams(parameters)
{
    const auto positive = [](double x) { return std::isfinite(x) && x > 0.0; };
    if (!positive(mParams.geometry) || !positive(mParams.exponent) || !positive(mParams.toughness) ||
        !std::isfinite(mParams.coefficient) || mParams.coefficient < 0.0 || !std::isfinite(mParams.threshold) ||
        mParams.threshold < 0.0 || mParams.threshold >= mParams.toughness)
        throw std::invalid_argument("Invalid Paris law parameters");
}

CrackState ParisLaw::advance(CrackState crack, const StressCycle& load, std::uint64_t count) const
{
    const double a = crack.lengthM;
    if (!std::isfinite(a) || a < 0.0 || !std::isfinite(load.minPa) || !std::isfinite(load.maxPa) ||
        load.minPa > load.maxPa)
        throw std::invalid_argument("Invalid crack length or stress cycle");
    if (crack.critical || count == 0 || a == 0.0 || load.maxPa <= 0.0)
        return crack;

    // Hypothèse de fermeture parfaite en compression. Conversion Pa -> MPa une seule fois.
    constexpr double sqrtPi = 1.772453850905516;
    const double factor = mParams.geometry * sqrtPi * std::sqrt(a) * 1e-6;
    const double peak = factor * load.maxPa;
    const double range = factor * load.tensileRangePa();
    if (!std::isfinite(peak) || !std::isfinite(range))
        throw std::overflow_error("Stress intensity out of range");

    // Une surcharge peut provoquer la rupture même sans variation de contrainte.
    if (peak >= mParams.toughness)
        return {a, true};
    if (range <= mParams.threshold || mParams.coefficient == 0.0)
        return crack;

    // Intégration exacte pour un cycle et un facteur Y constants.
    // r = N * (da/dN)_initial / a. Si p = 1 - m/2, alors (a_final/a)^p = 1 + p*r.
    const double p = 1.0 - 0.5 * mParams.exponent;
    const double r = mParams.coefficient * std::pow(range, mParams.exponent) * static_cast<double>(count) / a;
    if (!std::isfinite(r))
        throw std::overflow_error("Paris growth coefficient out of range");

    // Arrêter à Kmax = KIC avant la singularité éventuelle de la solution (m > 2).
    const double ratio = mParams.toughness / peak;
    const double criticalLength = a * ratio * ratio;
    if (!std::isfinite(criticalLength))
        throw std::overflow_error("Critical length out of range");
    if (p * r <= -1.0)
        return {criticalLength, true};

    // log1p préserve la précision pour de faibles incréments et pour m proche de 2.
    const double logGrowth = p == 0.0 ? r : std::log1p(p * r) / p;
    if (logGrowth >= 2.0 * std::log(ratio))
        return {criticalLength, true};

    const double next = a * std::exp(logGrowth);
    return {std::min(next, criticalLength), next >= criticalLength};
}

std::vector<CrackState> ParisLaw::advanceField(const std::vector<CrackState>& cracks,
                                               const std::vector<StressCycle>& loads, std::uint64_t count) const
{
    if (cracks.size() != loads.size())
        throw std::invalid_argument("Expected one stress cycle per crack");

    std::vector<CrackState> result(cracks.size());
    bool invalid = false;
#pragma omp parallel for schedule(static) reduction(|| : invalid)
    for (std::size_t i = 0; i < result.size(); ++i)
    {
        try
        {
            result[i] = advance(cracks[i], loads[i], count);
        }
        catch (const std::exception&)
        {
            // Une exception ne doit pas traverser la région parallèle.
            invalid = true;
        }
    }
    if (invalid)
        throw std::runtime_error("Invalid input or numerical overflow in crack field");
    return result;
}
