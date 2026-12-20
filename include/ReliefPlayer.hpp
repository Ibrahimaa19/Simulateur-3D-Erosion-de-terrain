#pragma once

#include "Morphology.hpp"
#include <future>
#include <memory>
#include <string>
#include <vector>

// Un seul calcul anticipé. Aucun historique de géométries, même en lecture continue.
class ReliefPlayer
{
  public:
    struct Frame
    {
        std::vector<float> rg; // R = changement de surface (m), G = épaisseur des débris (m)
        EpisodeBalance balance;
        float low = 0, high = 0;
    };

    bool before = false, tint = true, requestView = false;
    float speed = 1.0f;     // 1x correspond à 0,6 pas morphologique par seconde.
    float dayRange = 20.0f; // Écart de température imposé au prochain lancement.
    std::string error;

    void start(Terrain& terrain);
    void reset();
    void stop();
    void pause(bool paused);
    void tick(float elapsed);
    bool active() const { return !mPixels.empty(); }
    bool playing() const { return mPlaying; }
    bool stopped() const { return active() && !mSolver; }
    bool hasSurface() const { return mCount != 0 || mBlend > 0.0; }
    std::uint64_t completed() const { return mCount; }
    const Frame& current() const { return mCurrent; }
    int stride() const { return mStride; }
    int width() const { return mWidth; }
    int height() const { return mHeight; }
    const std::vector<float>& pixels() const { return mPixels; }
    bool takeDirty();

  private:
    void launch();
    std::shared_ptr<Morphology> mSolver;
    std::shared_ptr<const std::vector<float>> mBase;
    std::future<Frame> mJob;
    Frame mCurrent, mNext;
    std::vector<float> mPixels;
    double mBlend = 0; // Fraction locale, pour conserver la précision sur les longues sessions.
    bool mDirty = false, mPlaying = false;
    int mStride = 1, mWidth = 0, mHeight = 0;
    std::uint64_t mCycles = 0, mCount = 0;
};
