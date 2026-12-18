#pragma once

#include "TerrainHeatField.hpp"

#include <vector>

// Valeurs illustratives à calibrer. Les coefficients sont des dilatations linéaires.
struct RockProperties
{
    double youngPa = 60e9;
    double poisson = 0.25;
    double grainAlphaPerK = 12e-6;
    double matrixAlphaPerK = 7e-6;
    double referenceK = TerrainHeatField::meanK; // Température sans contrainte résiduelle.
};

struct StressCycle
{
    double minPa;
    double maxPa;

    double rangePa() const
    {
        return maxPa - minPa;
    }

    // Étendue de la partie positive de la contrainte, sans loi de propagation de fissure.
    double tensileRangePa() const;
};

// Modèle local en contraintes planes, traction positive, compression négative.
// Le grain suit la déformation thermique de son entourage dans les deux directions tangentes.
// Le calcul ne résout pas l'équilibre mécanique 3D du massif.
class ThermalStress
{
  public:
    explicit ThermalStress(const RockProperties& rock = {});

    double stressPa(double temperatureK) const;

    // Un résultat par cellule, dans le même ordre que TerrainHeatField::sliceK.
    // Échantillonne [t, t + 24 h[ à chaque minute et avance heat de 24 h.
    std::vector<StressCycle> advanceDay(TerrainHeatField& heat, int depthCm) const;

  private:
    double mReferenceK;
    double mSlopePaPerK;

    double fromKelvin(double temperatureK) const
    {
        return mSlopePaPerK * (temperatureK - mReferenceK);
    }
};
