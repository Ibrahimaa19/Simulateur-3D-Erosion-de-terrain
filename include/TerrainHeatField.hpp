#pragma once

#include "DayNightCycle.hpp"
#include "HeatColumnSolver.hpp"
#include "Terrain.hpp"

#include <array>
#include <cstddef>
#include <vector>

// Terrain fixe, roche homogène et colonnes verticales sans échange latéral.
// x vers l'est, y vers le haut, z vers le sud. La profondeur est positive vers le bas.
class TerrainHeatField
{
  public:
    static constexpr int nodes = 101;
    static constexpr int secondsPerStep = 60;
    static constexpr int stepsPerDay = 86400 / secondsPerStep;
    static constexpr double meanK = 288.15;
    static constexpr double gainK = 8.0; // Sensibilité illustrative à l'exposition, en K par unité d'incidence.

    // Lit la géométrie une fois. Recréer le champ si le relief change.
    // heightScale convertit les hauteurs dans l'unité horizontale du terrain.
    // dayRangeK est l'écart crête à crête sur sol horizontal, autour de 15 °C.
    explicit TerrainHeatField(Terrain& terrain, float heightScale = 1.0f, double dayRangeK = 20.0);

    // L'instant initial est minuit. Chaque appel avance toutes les colonnes d'une minute.
    void step();
    double temperatureK(int x, int z, int depthCm) const;

    // Coupe à profondeur constante sous la surface locale, rangée par z puis x.
    void sliceK(int depthCm, std::vector<double>& output) const;

    std::size_t exposureBytes() const
    {
        return mExposure.size() * sizeof(Exposure);
    }

  private:
    using Exposure = std::array<float, 3>;

    int mWidth;
    int mHeight;
    int mStepOfDay = 0;
    DayNightCycle mCycle;
    double mSolarGainK;
    HeatColumnSolver mHeat{nodes, 0.01, secondsPerStep, 1e-6};
    std::vector<double> mFlat;
    std::array<std::vector<double>, 3> mResponses;
    std::vector<Exposure> mExposure;

    double reconstruct(std::size_t cell, int depthCm) const;
};
