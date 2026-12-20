#include "Morphology.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace
{
// Appel uniquement lorsque la rupture est certaine avant ou au dernier cycle.
// L'indicateur critique est monotone à chargement constant.
std::uint64_t firstFailure(const ParisLaw& law, CrackState crack, const StressCycle& load, std::uint64_t last)
{
    std::uint64_t first = 1;
    while (first < last)
    {
        const auto middle = first + (last - first) / 2;
        if (law.advance(crack, load, middle).critical)
            last = middle;
        else
            first = middle + 1;
    }
    return first;
}

// Après un détachement, la nouvelle couche porte une fissure initiale.
// A charge constante, toutes les couches neuves ont la même durée de vie.
std::uint64_t fatigueBlock(const ParisLaw& law, const StressCycle& load, std::uint64_t cycles,
                           const MorphologyParameters& p, RockColumn& cell, CrackState& crack)
{
    cell.fragmented = false;
    if (cell.availableM <= 0 || !cycles)
        return 0;
    const auto end = law.advance(crack, load, cycles);
    if (!end.critical)
    {
        crack = end;
        return 0;
    }

    auto remaining = cycles - firstFailure(law, crack, load, cycles);
    const CrackState fresh{p.initialCrackM, false};
    std::uint64_t count = 1;
    if (remaining && law.advance(fresh, load, remaining).critical)
    {
        const auto lifetime = firstFailure(law, fresh, load, remaining);
        count += remaining / lifetime;
        remaining %= lifetime;
    }

    const auto& rock = p.rock;
    bool exhausted = false;
    double thickness = count * rock.detachedM;
    if (!p.deepBedrock)
    {
        // Un dernier événement peut ne détacher qu'une fraction de couche.
        const double layers = cell.availableM / rock.detachedM;
        if (!std::isfinite(layers) || layers * std::numeric_limits<double>::epsilon() >= 0.01)
            throw std::overflow_error("Too many layers for reliable stock accounting");
        const double nearest = std::round(layers);
        const double tolerance = 8 * std::numeric_limits<double>::epsilon() *
                                 std::max(1.0, rock.availableM / rock.detachedM);
        const double capacity = nearest >= 1 && std::abs(layers - nearest) <= tolerance
                                    ? nearest : std::max(1.0, std::ceil(layers));
        exhausted = count >= capacity;
        if (exhausted)
            count = static_cast<std::uint64_t>(capacity);
        thickness = exhausted ? cell.availableM : count * rock.detachedM;
        cell.availableM -= thickness;
    }
    if (!(thickness > 0) || cell.bedrockM - thickness == cell.bedrockM)
        throw std::overflow_error("Unrepresentable detachment");
    cell.bedrockM -= thickness;
    cell.debrisM += thickness * rock.rockKgM3 / rock.debrisKgM3;
    cell.fragmented = true;
    crack = exhausted ? CrackState{0, false} : law.advance(fresh, load, remaining);
    return count;
}
} // namespace

Morphology::Morphology(Terrain& terrain, const MorphologyParameters& p)
    : mSurface(terrain), mParams(p), mStress(p.elasticity), mLaw(p.fatigue),
      mColumns(FragmentationField(terrain, p.rock).columns()),
      mCracks(mColumns.size(), {p.rock.availableM > 0 ? p.initialCrackM : 0.0, false})
{
    if (!std::isfinite(p.dayRangeK) || p.dayRangeK < 0 || p.dayRangeK > 100 ||
        !std::isfinite(p.coverScaleM) || p.coverScaleM < 0 || p.depthCm < 0 || p.depthCm >= TerrainHeatField::nodes || !std::isfinite(p.initialCrackM) ||
        p.initialCrackM < 0 || !(terrain.getXzFactor() > 0) || !std::isfinite(terrain.getXzFactor()))
        throw std::invalid_argument("Invalid morphology parameters");
    if (p.deepBedrock)
    {
        for (auto& c : mColumns)
            c.availableM = std::numeric_limits<double>::infinity();
        for (auto& c : mCracks)
            c = {p.initialCrackM, false};
    }
    mParams.transport.spacingM = 1.0 / terrain.getXzFactor();
    DebrisTransport(terrain.getTerrainWidth(), terrain.getTerrainHeight(), mColumns, mParams.transport);
}

EpisodeBalance Morphology::advance(std::uint64_t cycles, std::size_t transportSteps)
{
    // État de travail séparé pour éviter un épisode partiellement appliqué.
    auto next = mColumns;
    auto cracks = mCracks;
    const auto& rock = mParams.rock;
    std::uint64_t events = 0;
    if (cycles)
    {
        if (cycles > std::numeric_limits<std::uint64_t>::max() / next.size())
            throw std::overflow_error("Event count could overflow");
        TerrainHeatField heat(mSurface, 1.0f, mParams.dayRangeK);
        for (int i = 0; i < 14 * TerrainHeatField::stepsPerDay; ++i)
            heat.step();
        const auto load = mStress.advanceDay(heat, mParams.depthCm);
        bool failed = false;
#pragma omp parallel for schedule(static) reduction(+ : events) reduction(|| : failed)
        for (std::size_t i = 0; i < next.size(); ++i)
        {
            try
            {
                StressCycle local = load[i];
                if (mParams.coverScaleM > 0)
                {
                    // Approximation illustrative sur la couverture au début de l'épisode.
                    const double a = std::exp(-next[i].debrisM / mParams.coverScaleM);
                    local.minPa *= a;
                    local.maxPa *= a;
                }
                events += fatigueBlock(mLaw, local, cycles, mParams, next[i], cracks[i]);
            }
            catch (const std::exception&)
            {
                failed = true;
            }
        }
        if (failed)
            throw std::runtime_error("Invalid fatigue or fragmentation update");
    }
    else
        for (auto& c : next)
            c.fragmented = false;

    DebrisTransport transport(mSurface.getTerrainWidth(), mSurface.getTerrainHeight(), next, mParams.transport);
    transport.advance(transportSteps);
    const auto& end = transport.columns();
    const double dx = mParams.transport.spacingM;
    const long double area = static_cast<long double>(dx) * dx;
    long double removed = 0, total = 0, debris = 0;
    EpisodeBalance result;
    result.events = events;
    for (std::size_t i = 0; i < end.size(); ++i)
    {
        const auto& c = end[i];
        if (!std::isfinite(c.surfaceM()) || std::abs(c.surfaceM()) > std::numeric_limits<float>::max() ||
            c.availableM < 0.0 || c.debrisM < 0.0)
            throw std::overflow_error("Invalid surface or stock");
        result.activeCells += c.fragmented;
        if (!mParams.deepBedrock)
        {
            removed += mColumns[i].availableM - c.availableM;
            total += rock.availableM - c.availableM;
        }
        debris += c.debrisM;
    }
    if (mParams.deepBedrock)
    {
        // Aucune couche partielle dans ce cas. Ne jamais soustraire deux stocks infinis.
        removed = static_cast<long double>(events) * rock.detachedM;
        total = mDetachedSumM + removed;
    }
    result.removedM3 = static_cast<double>(area * removed);
    result.debrisM3 = static_cast<double>(area * debris);
    result.massErrorKg = static_cast<double>(area * (debris * rock.debrisKgM3 - total * rock.rockKgM3));
    if (!std::isfinite(result.removedM3) || !std::isfinite(result.debrisM3) || !std::isfinite(result.massErrorKg))
        throw std::overflow_error("Non-finite mass balance");

    mColumns = end;
    mDetachedSumM = total;
    mCracks.swap(cracks);
    auto& heights = *mSurface.getData();
    for (std::size_t i = 0; i < end.size(); ++i)
        heights[i] = static_cast<float>(end[i].surfaceM());
    return result;
}
