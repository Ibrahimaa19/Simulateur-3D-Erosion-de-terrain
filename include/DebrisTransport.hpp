#pragma once

#include "Fragmentation.hpp"

#include <cstddef>
#include <vector>

// Paramètres de démonstration. Pas de temps indépendant du cycle thermique.
struct TransportParameters
{
    double spacingM = 1.0;       // Cellules carrées.
    double diffusivityM2S = 0.2; // Mobilité illustrative des débris.
    double stepS = 1.0;
    double criticalSlope = 0.6; // Tangente de l'angle de repos, par direction.
};

// Volumes finis à quatre faces, bords fermés, masse volumique apparente constante.
// État copié après fragmentation. Seule l'épaisseur des débris évolue.
class DebrisTransport
{
  public:
    DebrisTransport(int width, int height, const std::vector<RockColumn>& columns,
                    const TransportParameters& parameters = {});

    void advance(std::size_t steps);
    double volumeM3() const;
    const std::vector<RockColumn>& columns() const
    {
        return mColumns;
    }

  private:
    // Épaisseurs équivalentes (m) transférées pendant un pas de temps.
    struct Transfers
    {
        double west, east, north, south;
    };
    std::size_t mWidth;
    double mRatio;
    double mThresholdM;
    double mAreaM2;
    std::vector<RockColumn> mColumns;
    std::vector<Transfers> mOutgoing;
};
