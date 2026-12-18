#pragma once

#include "ParisLaw.hpp"

#include <cstddef>
#include <vector>

// Valeurs illustratives. Une fissure représente une zone de roche dans chaque cellule.
// La loi de Paris donne le seuil de rupture, pas l'épaisseur détachée.
struct FragmentationParameters
{
    double detachedM = 0.001; // Épaisseur équivalente détachée par événement.
    double availableM = 1.0;  // Stock initial indépendant de l'altitude.
    double rockKgM3 = 2700.0;
    double debrisKgM3 = 1800.0; // Masse volumique apparente, vides inclus.
};

struct RockColumn
{
    double bedrockM;         // Altitude du toit de la roche intacte.
    double debrisM = 0.0;    // Épaisseur des débris meubles.
    double availableM;       // Épaisseur de roche encore mobilisable.
    bool fragmented = false; // Une seule fissure initiale par colonne.

    double surfaceM() const
    {
        return bedrockM + debrisM;
    }
};

// Hauteurs du Terrain en mètres. Même ordre z * largeur + x que ParisLaw.
// La géométrie initiale est copiée. Le Terrain d'origine reste inchangé.
class FragmentationField
{
  public:
    explicit FragmentationField(Terrain& terrain, const FragmentationParameters& params = {});

    // Renvoie le nombre de nouveaux détachements. Garder cet objet entre les appels.
    // Les appels suivants peuvent activer d'autres cellules, sans rejouer les anciennes.
    std::size_t apply(const std::vector<CrackState>& cracks);

    const std::vector<RockColumn>& columns() const
    {
        return mColumns;
    }

  private:
    std::vector<RockColumn> mColumns;
    double mDetachedM;
    double mProducedM;
};
