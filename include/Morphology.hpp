#pragma once

#include "DebrisTransport.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

struct MorphologyParameters
{
    int depthCm = 10;
    double initialCrackM = 0.0005;
    FragmentationParameters rock;
    TransportParameters transport; // spacingM est déduit du terrain.
    RockProperties elasticity;
    ParisParameters fatigue;
    // Option de démonstration. Longueur d'atténuation du cycle de contrainte.
    // 0 conserve le calcul sans isolation de l'étape 8.
    double coverScaleM = 0.0;
    // En mode continu, le substrat est supposé profond. availableM vaut +inf
    // et seuls les détachements réellement produits entrent dans le bilan.
    bool deepBedrock = false;
    double dayRangeK = 20.0; // Écart jour/nuit sur sol horizontal.
};

struct EpisodeBalance
{
    std::uint64_t events = 0; // Plusieurs ruptures possibles dans une même cellule.
    std::size_t activeCells = 0;
    double removedM3 = 0;     // Roche détachée pendant cet épisode.
    double debrisM3 = 0;      // Débris présents à la fin, épisodes précédents inclus.
    double massErrorKg = 0;   // Masse des débris moins masse de roche perdue depuis le départ.
};

// Un objet par simulation. Le terrain fourni au constructeur reste intact.
// Chaque épisode utilise le jour 15 sur le relief courant, puis transporte les débris.
// Les fissures, la roche et les débris persistent. La température est réinitialisée.
// Les débris modifient la géométrie, pas de conduction multicouche.
class Morphology
{
  public:
    explicit Morphology(Terrain& terrain, const MorphologyParameters& parameters = {});
    EpisodeBalance advance(std::uint64_t cycles, std::size_t transportSteps);

    const std::vector<RockColumn>& columns() const { return mColumns; }
    const std::vector<CrackState>& cracks() const { return mCracks; }

  private:
    long double mDetachedSumM = 0;
    Terrain mSurface;
    MorphologyParameters mParams;
    ThermalStress mStress;
    ParisLaw mLaw;
    std::vector<RockColumn> mColumns;
    std::vector<CrackState> mCracks;
};
