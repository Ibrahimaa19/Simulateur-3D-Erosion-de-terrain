#pragma once

#include <cmath>
#include <stdexcept>

// Température de surface imposée. L'instant zéro correspond à minuit.
class DayNightCycle
{
  public:
    static constexpr double periodS = 86400.0;

    // L'amplitude vaut la moitié de l'écart entre maximum et minimum.
    DayNightCycle(double meanK, double amplitudeK, double peakHour)
        : mMeanK(meanK), mAmplitudeK(amplitudeK), mPeakTimeS(3600.0 * peakHour)
    {
        if (!std::isfinite(meanK) || !std::isfinite(amplitudeK) || amplitudeK < 0.0 || amplitudeK > meanK ||
            !std::isfinite(peakHour) || peakHour < 0.0 || peakHour >= 24.0)
            throw std::invalid_argument("Invalid day/night parameters");
    }

    double surfaceK(double timeS) const
    {
        if (!std::isfinite(timeS))
            throw std::invalid_argument("Invalid time");
        constexpr double twoPi = 6.283185307179586;
        const double seconds = std::fmod(timeS, periodS);
        return mMeanK + mAmplitudeK * std::cos(twoPi * (seconds - mPeakTimeS) / periodS);
    }

  private:
    double mMeanK;
    double mAmplitudeK;
    double mPeakTimeS;
};
