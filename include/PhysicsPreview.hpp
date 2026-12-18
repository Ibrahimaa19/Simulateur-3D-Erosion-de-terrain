#pragma once
#include "Terrain.hpp"

#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <vector>

// Un épisode sur un instantané de la surface. Le calcul ne touche jamais à OpenGL.
class PhysicsPreview
{
  public:
    struct Settings
    {
        int depthCm = 10;
        int cycles = 900000;
        int steps = 100;
        bool limitSpeed = false;
    };
    struct Result
    {
        std::vector<float> alternate;
        std::vector<float> debrisM;
        std::vector<float> deltaM;
        std::vector<float> heightChangeM; // Écart total, par rapport à la surface avant fragmentation.
        std::size_t fractured = 0, eroded = 0, deposited = 0;
        double beforeM3 = 0, afterM3 = 0;
    };
    enum Phase
    {
        Waiting,
        Heat,
        Fatigue,
        Transport
    };
    struct Frame
    {
        Phase phase = Waiting;
        int index = 0, total = 0, cycles = 0;
        std::size_t fractured = 0, eroded = 0, deposited = 0;
        double low = 0, high = 0, volume = 0;
        double stressLow = 0, stressHigh = 0;
        // RGB. B contient l’épaisseur de débris en mètres. RG selon la phase. Chaleur : degrés Celsius et MPa. Autres
        // phases : indicateur et déplacement en mètres.
        std::vector<float> pixels;
    };

    Settings settings;
    bool showMap = true;
    bool showDebris = true;
    bool stressMap = false;
    int framesPerSecond = 12;
    ~PhysicsPreview();
    PhysicsPreview() = default;
    PhysicsPreview(const PhysicsPreview&) = delete;
    PhysicsPreview& operator=(const PhysicsPreview&) = delete;

    bool busy() const
    {
        return mJob.valid();
    }
    bool ready() const
    {
        return !mResult.deltaM.empty();
    }
    bool active() const
    {
        return busy() || ready();
    }
    bool after() const
    {
        return mAfter;
    }
    bool live() const
    {
        return bool(mPipe);
    }
    bool paused() const
    {
        return mPaused;
    }
    bool stopping() const
    {
        return mStopping;
    }
    const Frame& frame() const
    {
        return mFrame;
    }
    const Result& result() const
    {
        return mResult;
    }
    const std::string& error() const
    {
        return mError;
    }

    void start(Terrain& terrain, bool animate = false, bool transportOnly = false);
    void showMotion(Terrain& terrain);
    void pause(bool value);
    void stepOnce();
    void stop();
    void reset();
    // Le retour de poll signale une modification du maillage final. Les images intermédiaires
    // sont transférées dans une texture par le thread de rendu, sans modifier le terrain CPU.
    bool poll(Terrain& terrain);
    bool takeFrameUpdate();
    void select(Terrain& terrain, bool after);
    void finish(Terrain& terrain, bool keep);

  private:
    void restoreDisplay();
    bool mFocused = false, mOldMap = true, mOldDebris = false;
    int mOldRate = 12;
    struct Pipe;
    static Result simulate(Terrain& terrain, Settings options, Pipe* pipe);
    std::shared_ptr<Pipe> mPipe;
    std::future<Result> mJob;
    Terrain* mSource = nullptr;
    Result mResult;
    Frame mFrame;
    std::chrono::steady_clock::time_point mNext{};
    std::string mError;
    bool mAfter = false, mDirty = false, mFrameDirty = false, mPaused = false, mSingle = false, mStopping = false;
};
