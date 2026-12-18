#include "DebrisTransport.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

DebrisTransport::DebrisTransport(int width, int height, const std::vector<RockColumn>& columns,
                                 const TransportParameters& p)
    : mWidth(width)
{
    if (width <= 0 || height <= 0 || columns.size() != mWidth * static_cast<std::size_t>(height))
        throw std::invalid_argument("Invalid transport grid");
    const auto positive = [](double x) { return std::isfinite(x) && x > 0.0; };
    if (!positive(p.spacingM) || !positive(p.stepS) || !positive(p.diffusivityM2S) || !std::isfinite(p.criticalSlope) ||
        p.criticalSlope < 0.0)
        throw std::invalid_argument("Invalid transport parameters");
    mAreaM2 = p.spacingM * p.spacingM;
    mThresholdM = p.spacingM * p.criticalSlope;
    mRatio = p.diffusivityM2S * p.stepS / mAreaM2;
    // Quatre faces, chaque coefficient d'échange est borné par D dt / dx².
    if (!positive(mAreaM2) || !std::isfinite(mThresholdM) || !positive(mRatio) || mRatio > 0.25)
        throw std::invalid_argument("Explicit transport requires 0 < D dt / dx^2 <= 1/4");

    for (const auto& c : columns)
        if (!std::isfinite(c.bedrockM) || !std::isfinite(c.debrisM) || c.debrisM < 0.0 || !std::isfinite(c.surfaceM()))
            throw std::invalid_argument("Invalid bedrock or debris layer");
    mColumns = columns;
    mOutgoing.resize(columns.size());
}

void DebrisTransport::advance(std::size_t steps)
{
    const std::size_t n = mColumns.size();
    const std::size_t w = mWidth;
    if (steps == 0)
        return;
    bool invalid = false;
#pragma omp parallel
    {
        for (std::size_t step = 0; step < steps; ++step)
        {
            // 1. Flux sortants calculés exclusivement avec les hauteurs à l'instant n.
            // La face manquante sur le bord reçoit un flux nul.
#pragma omp for schedule(static) reduction(|| : invalid)
            for (std::size_t i = 0; i < n; ++i)
            {
                auto& f = mOutgoing[i];
                f = {};
                const double stock = mColumns[i].debrisM;
                if (stock == 0.0)
                    continue;
                const double h = mColumns[i].surfaceM();
                const auto send = [&](std::size_t j)
                {
                    const double excess = h - mColumns[j].surfaceM() - mThresholdM;
                    return mRatio * std::max(0.0, excess);
                };
                const auto x = i % w;
                if (x != 0)
                    f.west = send(i - 1);
                if (x + 1 < w)
                    f.east = send(i + 1);
                if (i >= w)
                    f.north = send(i - w);
                if (i + w < n)
                    f.south = send(i + w);

                // Réduire toutes les sorties dans la même proportion si la cellule se vide.
                const double total = f.west + f.east + f.north + f.south;
                if (!std::isfinite(total))
                {
                    invalid = true;
                    continue;
                }
                if (total > stock)
                {
                    const double factor = stock / total;
                    f.west *= factor;
                    f.east *= factor;
                    f.north *= factor;
                    f.south *= factor;
                }
            }
            // Barrière implicite de omp for. Chaque thread écrit ses seules cellules.
            if (invalid)
                break;
#pragma omp for schedule(static)
            for (std::size_t i = 0; i < n; ++i)
            {
                const auto x = i % w;
                const auto& f = mOutgoing[i];
                const double out = f.west + f.east + f.north + f.south;
                double in = 0.0;
                if (x != 0)
                    in += mOutgoing[i - 1].east;
                if (x + 1 < w)
                    in += mOutgoing[i + 1].west;
                if (i >= w)
                    in += mOutgoing[i - w].south;
                if (i + w < n)
                    in += mOutgoing[i + w].north;
                auto& s = mColumns[i].debrisM;
                // Après limitation, un résidu négatif ne peut provenir que de l'arrondi.
                s = std::max(0.0, s - out) + in;
            }
        }
    }
    if (invalid)
        throw std::overflow_error("Non-finite debris transfer");
}

double DebrisTransport::volumeM3() const
{
    long double sum = 0;
    for (const auto& c : mColumns)
        sum += c.debrisM;
    return static_cast<double>(sum * mAreaM2);
}
