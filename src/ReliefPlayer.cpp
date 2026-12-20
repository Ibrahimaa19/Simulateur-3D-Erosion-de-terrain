#include "ReliefPlayer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <omp.h>
#include <stdexcept>

namespace
{
// Chaque cellule de calcul représente un bloc de la grille de rendu.
// Le dernier bloc est prolongé par sa valeur au bord si nécessaire.
class PreviewGrid : public Terrain
{
  public:
    PreviewGrid(Terrain& t, int stride)
    {
        const int w = t.getTerrainWidth(), h = t.getTerrainHeight();
        mWidth = (w + stride - 1) / stride;
        mHeight = (h + stride - 1) / stride;
        mXzFactor = t.getXzFactor() / stride;
        mData.resize(mWidth * mHeight);
        for (int j = 0; j < mHeight; ++j)
            for (int i = 0; i < mWidth; ++i)
            {
                double sum = 0;
                for (int z = j * stride; z < (j + 1) * stride; ++z)
                    for (int x = i * stride; x < (i + 1) * stride; ++x)
                        sum += t.getHeight(std::min(x, w - 1), std::min(z, h - 1));
                mData[j * mWidth + i] = static_cast<float>(sum / (stride * stride));
            }
    }
};
} // namespace

void ReliefPlayer::start(Terrain& terrain)
{
    reset();
    try
    {
        const int w = terrain.getTerrainWidth(), h = terrain.getTerrainHeight();
        if (w < 1 || h < 1 || terrain.getData()->size() != static_cast<std::size_t>(w) * h ||
            !(terrain.getXzFactor() > 0) || !std::isfinite(terrain.getXzFactor()))
            throw std::invalid_argument("Dimensions ou parametres invalides");
        mStride = (std::max(w, h) + 256) / 257;
        PreviewGrid grid(terrain, mStride);
        mWidth = grid.getTerrainWidth();
        mHeight = grid.getTerrainHeight();
        mBase = std::make_shared<const std::vector<float>>(*grid.getData());
        const auto bounds = std::minmax_element(mBase->begin(), mBase->end());
        const double relief = *bounds.second - *bounds.first;
        if (!std::isfinite(relief) || relief > 1e5)
            throw std::invalid_argument("Amplitude du terrain invalide");

        MorphologyParameters p;
        const double dx = 1.0 / grid.getXzFactor();
        // Préserver D dt / dx² du solveur de référence sur la grille d'aperçu.
        p.transport.stepS = dx * dx;
        // Un seul scénario interactif. Les paramètres géométriques restent
        // identiques entre deux essais de température sur le même terrain.
        p.dayRangeK = dayRange;
        const double scale = std::max(1.0, relief);
        mCycles = static_cast<std::uint64_t>(std::round(7.5e6 * scale));
        p.coverScaleM = 0.18;
        p.deepBedrock = true;
        p.transport.criticalSlope = std::clamp(scale / (dx * std::max(mWidth, mHeight)), 0.06, 0.4);
        mSolver = std::make_shared<Morphology>(grid, p);
        mPixels.assign(2 * mBase->size(), 0.0f);
        mCurrent.rg = mPixels;
        mPlaying = true;
        mDirty = true;
        launch();
    }
    catch (const std::exception& e)
    {
        reset();
        error = e.what();
    }
}

void ReliefPlayer::launch()
{
    mJob = std::async(std::launch::async, [solver = mSolver, base = mBase, count = mCycles]()
    {
        omp_set_num_threads(std::min(6, omp_get_max_threads()));
        Frame f;
        f.balance = solver->advance(count, 100);
        f.rg.resize(2 * base->size());
        for (std::size_t i = 0; i < base->size(); ++i)
        {
            const auto& c = solver->columns()[i];
            const float delta = static_cast<float>(c.surfaceM() - (*base)[i]);
            f.rg[2 * i] = delta;
            f.rg[2 * i + 1] = static_cast<float>(c.debrisM);
            if (!i || delta < f.low) f.low = delta;
            if (!i || delta > f.high) f.high = delta;
        }
        return f;
    });
}

void ReliefPlayer::reset()
{
    // Tout calcul en vol utilise uniquement ses propres copies et son solveur.
    mJob = {};
    mSolver.reset();
    mBase.reset();
    mCurrent = {};
    mNext = {};
    mPixels.clear();
    mCount = 0;
    mBlend = 0;
    mPlaying = before = mDirty = false;
    error.clear();
}

void ReliefPlayer::stop()
{
    // Figer exactement l'image affichée, même au milieu d'une transition.
    // Le dernier calcul anticipé peut finir, mais il ne sera jamais affiché.
    before = mPlaying = false;
    mSolver.reset();
    mBase.reset();
    mNext = {};
}

void ReliefPlayer::pause(bool paused)
{
    if (mSolver) mPlaying = !paused;
}

bool ReliefPlayer::takeDirty()
{
    const bool value = mDirty;
    mDirty = false;
    return value;
}

void ReliefPlayer::tick(float elapsed)
{
    using namespace std::chrono;
    if (!active()) return;
    if (stopped())
    {
        if (mJob.valid() && mJob.wait_for(seconds(0)) == std::future_status::ready)
            mJob = {};
        return;
    }
    if (!mPlaying || before) return;

    try
    {
        if (mNext.rg.empty())
        {
            if (mJob.wait_for(seconds(0)) != std::future_status::ready) return;
            mNext = mJob.get();
            launch();
        }

        // Pas de rattrapage brutal après un calcul lent ou une fenêtre masquée.
        const double dt = std::clamp(static_cast<double>(elapsed), 0.0, 0.1);
        if (dt == 0) return;
        mBlend += dt * 0.6 * std::clamp(speed, 0.1f, 3.0f);
        if (mBlend >= 1.0)
        {
            mCurrent = std::move(mNext);
            mNext = {};
            mPixels = mCurrent.rg;
            mBlend -= 1.0;
            ++mCount;
        }
        else
        {
            const float blend = static_cast<float>(mBlend);
            for (std::size_t i = 0; i < mPixels.size(); ++i)
                mPixels[i] = mCurrent.rg[i] + blend * (mNext.rg[i] - mCurrent.rg[i]);
        }
        mDirty = true;
    }
    catch (const std::exception& e)
    {
        stop();
        error = e.what();
    }
}
