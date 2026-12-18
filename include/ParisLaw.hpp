#pragma once

#include "ThermalStress.hpp"

#include <cstdint>
#include <vector>

// Jeu de paramètres de démonstration, à calibrer ensemble pour une roche donnée.
// a en m, contraintes en Pa, facteurs d'intensité en MPa.sqrt(m).
struct ParisParameters
{
    double coefficient = 1e-6; // m / (cycle * (MPa.sqrt(m))^exponent)
    double exponent = 3.0;
    double geometry = 1.12;  // facteur Y supposé constant
    double threshold = 0.05; // seuil de fatigue sur l'étendue effective
    double toughness = 1.0;  // ténacité critique sur le maximum
};

struct CrackState
{
    double lengthM;
    bool critical = false; // Arrêt du calcul de fatigue, sans enlèvement de matière.
};

class ParisLaw
{
  public:
    explicit ParisLaw(const ParisParameters& parameters = {});

    // Répète le même cycle de contraintes count fois. Une longueur nulle reste nulle.
    CrackState advance(CrackState crack, const StressCycle& load, std::uint64_t count) const;

    // Même ordre que ThermalStress::advanceDay. Le vecteur renvoyé sert d'état au bloc suivant.
    std::vector<CrackState> advanceField(const std::vector<CrackState>& cracks, const std::vector<StressCycle>& loads,
                                         std::uint64_t count) const;

  private:
    ParisParameters mParams;
};
