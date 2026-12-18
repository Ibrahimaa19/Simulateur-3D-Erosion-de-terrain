#include "PhysicsPreview.hpp"
#include "DebrisTransport.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

// Un seul tampon en attente. Le calcul attend l'autorisation de passer à l'image suivante.
// Pas de file d'images croissante, même avec une grande carte ou une longue pause.
struct PhysicsPreview::Pipe
{
    explicit Pipe(bool focus) : transportOnly(focus) {}
    const bool transportOnly;
    std::mutex mutex;
    std::condition_variable consumed;
    std::atomic<bool> cancel{false};
    Frame pending;
    void check() const
    {
        if (cancel.load())
            throw std::runtime_error("Calcul interrompu");
    }
    void publish(Frame&& frame)
    {
        std::unique_lock<std::mutex> lock(mutex);
        check();
        pending = std::move(frame);
        consumed.wait(lock, [&] { return cancel.load() || pending.phase == Waiting; });
        check();
    }
    bool read(Frame& frame)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (pending.phase == Waiting)
            return false;
        frame = std::move(pending);
        pending = {};
        consumed.notify_one();
        return true;
    }
};

PhysicsPreview::Result PhysicsPreview::simulate(Terrain& terrain, Settings options, Pipe* pipe)
{
    if (options.depthCm < 0 || options.depthCm >= TerrainHeatField::nodes || options.cycles < 0 || options.steps < 0)
        throw std::invalid_argument("Parametres physiques invalides");

    FragmentationField field(terrain);
    const auto& original = *terrain.getData();
    const std::size_t n = original.size();
    Result out;
    {
        TerrainHeatField heat(terrain);
        for (int i = 0; i < 14 * TerrainHeatField::stepsPerDay; ++i)
        {
            if (pipe && i % 128 == 0)
                pipe->check();
            heat.step();
        }
        ThermalStress model;
        ThermalStress::Observer observe;
        if (pipe)
            observe = [&](int minute, const std::vector<double>& t)
            {
                pipe->check();
                if (pipe->transportOnly || minute % 30)
                    return;
                Frame f;
                f.phase = Heat;
                f.index = minute / 30 + 1;
                f.total = TerrainHeatField::stepsPerDay / 30;
                const auto extrema = std::minmax_element(t.begin(), t.end());
                f.low = *extrema.first - 273.15;
                f.high = *extrema.second - 273.15;
                f.stressLow = std::min(model.stressPa(*extrema.first), model.stressPa(*extrema.second)) * 1e-6;
                f.stressHigh = std::max(model.stressPa(*extrema.first), model.stressPa(*extrema.second)) * 1e-6;
                f.pixels.resize(3 * n);
                for (std::size_t i = 0; i < n; ++i)
                {
                    f.pixels[3 * i] = static_cast<float>(t[i] - 273.15);
                    f.pixels[3 * i + 1] = static_cast<float>(model.stressPa(t[i]) * 1e-6);
                }
                pipe->publish(std::move(f));
            };
        const auto loads = model.advanceDay(heat, options.depthCm, observe);
        const std::vector<CrackState> initial(n, {0.0005, false});
        const ParisLaw law;
        const int blocks = pipe && !pipe->transportOnly ? std::clamp(options.cycles, 1, 100) : 1;
        for (int k = 1; k <= blocks; ++k)
        {
            // Le chargement est identique à chaque cycle. Évaluation analytique depuis a0
            // pour éviter de cumuler les arrondis ou de dépendre de la cadence d'affichage.
            const int count = static_cast<int>(static_cast<long long>(k) * options.cycles / blocks);
            const auto cracks = law.advanceField(initial, loads, count);
            out.fractured += field.apply(cracks);
            if (!pipe || pipe->transportOnly)
                continue;
            Frame f;
            f.phase = Fatigue;
            f.index = k;
            f.total = blocks;
            f.cycles = count;
            f.fractured = out.fractured;
            f.pixels.resize(3 * n);
            for (std::size_t i = 0; i < n; ++i)
            {
                const double mm = 1000 * cracks[i].lengthM;
                f.high = std::max(f.high, mm);
                f.pixels[3 * i] = static_cast<float>(cracks[i].critical ? -mm : mm);
                f.pixels[3 * i + 1] = static_cast<float>(field.columns()[i].surfaceM() - original[i]);
                f.pixels[3 * i + 2] = static_cast<float>(field.columns()[i].debrisM);
            }
            pipe->publish(std::move(f));
        }
    }

    TransportParameters params;
    params.spacingM = 1.0 / terrain.getXzFactor();
    if (options.limitSpeed)
        params.speedLimitMS = 0.25;
    DebrisTransport solver(terrain.getTerrainWidth(), terrain.getTerrainHeight(), field.columns(), params);
    out.beforeM3 = solver.volumeM3();
    const auto& end = solver.columns();
    if (pipe)
    {
        // Le raccourci conserve le calcul thermique complet et montre le stock avant le premier flux.
        const int first = pipe->transportOnly ? 0 : 1;
        for (long long k = first; k <= options.steps; ++k)
        {
            pipe->check();
            if (k > 0)
                solver.advance(1);
            Frame f;
            f.phase = Transport;
            f.index = static_cast<int>(k);
            f.total = options.steps;
            f.fractured = out.fractured;
            f.volume = solver.volumeM3();
            f.pixels.resize(3 * n);
            for (std::size_t i = 0; i < n; ++i)
            {
                const double ds = end[i].debrisM - field.columns()[i].debrisM;
                f.pixels[3 * i] = static_cast<float>(ds);
                const double change = end[i].surfaceM() - original[i];
                f.pixels[3 * i + 1] = static_cast<float>(change);
                f.pixels[3 * i + 2] = static_cast<float>(end[i].debrisM);
                if (i == 0)
                    f.low = f.high = change;
                f.low = std::min(f.low, change);
                f.high = std::max(f.high, change);
                if (ds < -1e-12)
                    ++f.eroded;
                if (ds > 1e-12)
                    ++f.deposited;
            }
            pipe->publish(std::move(f));
        }
    }
    else
        solver.advance(options.steps);
    out.afterM3 = solver.volumeM3();
    out.alternate.resize(n);
    out.deltaM.resize(n);
    out.debrisM.resize(n);
    out.heightChangeM.resize(n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double ds = end[i].debrisM - field.columns()[i].debrisM;
        const double h = end[i].surfaceM();
        if (!std::isfinite(h) || std::abs(h) > std::numeric_limits<float>::max() || !std::isfinite(ds) ||
            std::abs(ds) > std::numeric_limits<float>::max())
            throw std::overflow_error("Hauteur invalide");
        out.alternate[i] = static_cast<float>(h);
        out.deltaM[i] = static_cast<float>(ds);
        out.debrisM[i] = static_cast<float>(end[i].debrisM);
        out.heightChangeM[i] = static_cast<float>(h - original[i]);
        if (ds < -1e-12)
            ++out.eroded;
        if (ds > 1e-12)
            ++out.deposited;
    }
    return out;
}

PhysicsPreview::~PhysicsPreview()
{
    stop();
    if (busy())
        mJob.wait();
}

void PhysicsPreview::reset()
{
    stop();
    if (busy())
    {
        mJob.wait();
        mJob = {};
    }
    mPipe.reset();
    mResult = {};
    mFrame = {};
    mSource = nullptr;
    settings = {};
    restoreDisplay();
    showMap = true;
    showDebris = true;
    stressMap = false;
    mDirty = mAfter = mFrameDirty = mSingle = mPaused = mStopping = false;
    mError.clear();
}

void PhysicsPreview::showMotion(Terrain& terrain)
{
    if (active() || settings.steps <= 0)
        return;
    mFocused = true;
    mOldRate = framesPerSecond;
    mOldMap = showMap;
    mOldDebris = showDebris;
    showMap = false;
    showDebris = true;
    framesPerSecond = std::min(framesPerSecond, 6);
    start(terrain, true, true);
    if (!active())
        restoreDisplay();
}

void PhysicsPreview::restoreDisplay()
{
    if (!mFocused)
        return;
    showMap = mOldMap;
    showDebris = mOldDebris;
    framesPerSecond = mOldRate;
    mFocused = false;
}

void PhysicsPreview::start(Terrain& terrain, bool animate, bool transportOnly)
{
    if (active())
        return;
    mError.clear();
    mPaused = mSingle = mStopping = false;
    mNext = {};
    try
    {
        auto snapshot = std::make_unique<Terrain>(terrain);
        if (animate)
            mPipe = std::make_shared<Pipe>(transportOnly && settings.steps > 0);
        mJob = std::async(std::launch::async, [copy = std::move(snapshot), options = settings, pipe = mPipe]
                          { return simulate(*copy, options, pipe.get()); });
        mSource = &terrain;
    }
    catch (const std::exception& e)
    {
        mPipe.reset();
        mError = e.what();
    }
}

void PhysicsPreview::stop()
{
    if (!mPipe)
        return;
    mStopping = true;
    std::lock_guard<std::mutex> lock(mPipe->mutex);
    mPipe->cancel = true;
    mPipe->consumed.notify_one();
}

void PhysicsPreview::pause(bool value)
{
    if (!live())
        return;
    mPaused = value;
    mSingle = false;
    mNext = {};
}
void PhysicsPreview::stepOnce()
{
    if (!live())
        return;
    mPaused = true;
    mSingle = true;
}
bool PhysicsPreview::takeFrameUpdate()
{
    return std::exchange(mFrameDirty, false);
}

bool PhysicsPreview::poll(Terrain& terrain)
{
    if (live() && !mStopping)
    {
        if (&terrain != mSource)
        {
            stop();
            mError = "Le terrain a change pendant le calcul";
        }
        else
        {
            const auto now = std::chrono::steady_clock::now();
            if ((mPaused && !mSingle) || (!mPaused && now < mNext))
                return false;
            if (mPipe->read(mFrame))
            {
                mFrameDirty = true;
                mSingle = false;
                mNext = now + std::chrono::microseconds(1000000 / std::clamp(framesPerSecond, 1, 60));
                return false;
            }
        }
    }
    if (busy() && mJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            auto result = mJob.get();
            if (!mStopping)
            {
                if (&terrain != mSource || result.alternate.size() != terrain.getData()->size())
                    throw std::runtime_error("Le terrain a change pendant le calcul");
                mResult = std::move(result);
                select(terrain, true);
            }
        }
        catch (const std::exception& e)
        {
            if (!mStopping)
                mError = e.what();
            mResult = {};
        }
        if (!ready())
        {
            restoreDisplay();
            mSource = nullptr;
        }
        mFrame = {};
        mPipe.reset();
        mStopping = mPaused = mSingle = mFrameDirty = false;
    }
    return std::exchange(mDirty, false);
}
void PhysicsPreview::select(Terrain& terrain, bool after)
{
    if (!ready() || after == mAfter)
        return;
    if (&terrain != mSource)
        throw std::logic_error("Preview belongs to another terrain");
    terrain.swapHeights(mResult.alternate);
    mAfter = after;
    mDirty = true;
}

void PhysicsPreview::finish(Terrain& terrain, bool keep)
{
    if (!ready())
        return;
    select(terrain, keep);
    restoreDisplay();
    mAfter = false;
    mSource = nullptr;
    mResult = {};
    mDirty = true;
}
