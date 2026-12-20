#include "TerrainHeatField.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
// Trois directions unitaires illustratives, dans l'ordre (est, haut, sud).
// À 6 h et 18 h, la correction est nulle. Interpolation linéaire entre les repères.
struct SunSample
{
    double hour, x, y, z;
};

constexpr double c = 0.7071067811865475244;
constexpr SunSample sun[] = {{9.0, c, 0.5, 0.5}, {12.0, 0.0, c, c}, {15.0, -c, 0.5, 0.5}};

void checkDepth(int depthCm)
{
    if (depthCm < 0 || depthCm >= TerrainHeatField::nodes)
        throw std::out_of_range("Depth outside the rock column");
}
} // namespace

TerrainHeatField::TerrainHeatField(Terrain& terrain, float heightScale, double dayRangeK)
    : mWidth(terrain.getTerrainWidth()), mHeight(terrain.getTerrainHeight()),
      mCycle(meanK, dayRangeK / 2.0, 14.0), mSolarGainK(gainK * (dayRangeK / 20.0)), mFlat(nodes, meanK)
{
    // Terrain::getData() n'a pas de surcharge const. Les hauteurs ne sont jamais modifiées.
    const auto& heights = *terrain.getData();
    if (mWidth < 1 || mHeight < 1 || heights.size() != static_cast<std::size_t>(mWidth) * mHeight)
        throw std::invalid_argument("Invalid heightmap dimensions");
    const double invSpacing = terrain.getXzFactor(); // Patch.cpp utilise dx = dz = 1 / mXzFactor.
    if (!std::isfinite(invSpacing) || invSpacing <= 0.0 || !std::isfinite(heightScale) || heightScale <= 0.0)
        throw std::invalid_argument("Invalid terrain scale");
    if (!std::all_of(heights.begin(), heights.end(), [](float h) { return std::isfinite(h); }))
        throw std::invalid_argument("Non-finite terrain height");

    mFlat.front() = mCycle.surfaceK(0.0);
    for (auto& profile : mResponses)
        profile.assign(nodes, 0.0);
    mExposure.resize(heights.size());

    const auto height = [&](int x, int z) -> double { return heights[static_cast<std::size_t>(z) * mWidth + x]; };
    const double scale = invSpacing * heightScale;

    // Différences centrées à l'intérieur et unilatérales au bord. Pas de voisin sur un axe de taille 1.
#pragma omp parallel for schedule(static)
    for (int z = 0; z < mHeight; ++z)
    {
        const int back = std::max(0, z - 1);
        const int front = std::min(mHeight - 1, z + 1);
        for (int x = 0; x < mWidth; ++x)
        {
            const int left = std::max(0, x - 1);
            const int right = std::min(mWidth - 1, x + 1);
            const double hx = (height(right, z) - height(left, z)) * scale / std::max(1, right - left);
            const double hz = (height(x, front) - height(x, back)) * scale / std::max(1, front - back);
            const double norm = std::hypot(1.0, std::hypot(hx, hz));
            auto& weights = mExposure[static_cast<std::size_t>(z) * mWidth + x];
            for (std::size_t k = 0; k < weights.size(); ++k)
            {
                const auto& s = sun[k];
                const double incidence = (s.y - hx * s.x - hz * s.z) / norm;
                // Le cycle de l'étape 2 inclut déjà l'exposition d'une surface horizontale.
                weights[k] = static_cast<float>(std::clamp(incidence, 0.0, 1.0) - s.y);
            }
        }
    }
}

void TerrainHeatField::step()
{
    mStepOfDay = (mStepOfDay + 1) % stepsPerDay;
    if (mSolarGainK == 0.0) return; // Équilibre isotherme exact.
    const double timeS = mStepOfDay * secondsPerStep;
    mHeat.step(mFlat, mCycle.surfaceK(timeS), meanK);

    // Ces profils sont des écarts de température. Leur valeur au fond est donc nulle.
    for (std::size_t k = 0; k < mResponses.size(); ++k)
    {
        const double weight = std::max(0.0, 1.0 - std::abs(timeS / 3600.0 - sun[k].hour) / 3.0);
        mHeat.step(mResponses[k], mSolarGainK * weight, 0.0);
    }
}

double TerrainHeatField::reconstruct(std::size_t cell, int depthCm) const
{
    // Par linéarité, combiner les solutions revient à résoudre la colonne de cette cellule.
    double value = mFlat[depthCm];
    for (std::size_t k = 0; k < mResponses.size(); ++k)
        value += mExposure[cell][k] * mResponses[k][depthCm];
    return value;
}

double TerrainHeatField::temperatureK(int x, int z, int depthCm) const
{
    checkDepth(depthCm);
    if (x < 0 || x >= mWidth || z < 0 || z >= mHeight)
        throw std::out_of_range("Cell outside terrain");
    return reconstruct(static_cast<std::size_t>(z) * mWidth + x, depthCm);
}

void TerrainHeatField::sliceK(int depthCm, std::vector<double>& output) const
{
    checkDepth(depthCm);
    output.resize(mExposure.size());
#pragma omp parallel for schedule(static)
    for (std::size_t i = 0; i < output.size(); ++i)
        output[i] = reconstruct(i, depthCm);
}
