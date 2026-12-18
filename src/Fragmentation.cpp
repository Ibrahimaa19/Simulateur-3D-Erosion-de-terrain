#include "Fragmentation.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

FragmentationField::FragmentationField(Terrain& terrain, const FragmentationParameters& p)
{
    const auto positive = [](double x) { return std::isfinite(x) && x > 0.0; };
    if (!positive(p.detachedM) || !positive(p.rockKgM3) || !positive(p.debrisKgM3) || !std::isfinite(p.availableM) ||
        p.availableM < 0.0)
        throw std::invalid_argument("Invalid fragmentation parameters");

    mDetachedM = std::min(p.detachedM, p.availableM);
    // Conservation locale par unité de surface horizontale : rho_b * d = rho_s * ds.
    mProducedM = mDetachedM * p.rockKgM3 / p.debrisKgM3;
    if (mDetachedM > 0.0 && !positive(mProducedM))
        throw std::overflow_error("Unrepresentable debris thickness");

    const auto& heights = *terrain.getData();
    const int width = terrain.getTerrainWidth();
    const int height = terrain.getTerrainHeight();
    if (width <= 0 || height <= 0 || heights.size() != static_cast<std::size_t>(width) * height)
        throw std::invalid_argument("Invalid terrain dimensions");
    mColumns.reserve(heights.size());
    for (double h : heights)
    {
        if (!std::isfinite(h))
            throw std::invalid_argument("Invalid terrain elevation");
        if (mDetachedM > 0.0 && h - mDetachedM == h)
            throw std::overflow_error("Unrepresentable bedrock change");
        mColumns.push_back({h, 0.0, p.availableM, false});
    }
}

std::size_t FragmentationField::apply(const std::vector<CrackState>& cracks)
{
    if (cracks.size() != mColumns.size())
        throw std::invalid_argument("Expected one crack per terrain cell");

    // Valider tout le champ avant la première modification.
    for (const auto& crack : cracks)
        if (!std::isfinite(crack.lengthM) || crack.lengthM < 0.0 || (crack.critical && crack.lengthM == 0.0))
            throw std::invalid_argument("Invalid crack state");

    if (mDetachedM == 0.0)
        return 0;
    std::size_t events = 0;
#pragma omp parallel for schedule(static) reduction(+ : events)
    for (std::size_t i = 0; i < mColumns.size(); ++i)
    {
        auto& column = mColumns[i];
        if (!cracks[i].critical || column.fragmented)
            continue;
        column.bedrockM -= mDetachedM;
        column.availableM -= mDetachedM;
        column.debrisM += mProducedM;
        column.fragmented = true;
        ++events;
    }
    return events;
}
