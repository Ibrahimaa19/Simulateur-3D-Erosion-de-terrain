#pragma once

#include <cstddef>
#include <vector>

/**
 * Diffusion thermique 1D dans une colonne homogène, de la surface vers le fond.
 * Le solveur conserve uniquement les coefficients du système tridiagonal.
 * Plusieurs colonnes distinctes peuvent partager le même solveur en parallèle.
 */
class HeatColumnSolver
{
  public:
    // nodeCount inclut les deux bords. dz en m, dt en s, diffusivité en m²/s.
    HeatColumnSolver(std::size_t nodeCount, double dz, double dt, double diffusivity);

    void step(std::vector<double>& temperature, double surfaceK, double bottomK) const;

  private:
    struct Coefficients
    {
        double inversePivot;
        double weight;
    };

    std::vector<Coefficients> mInterior;
};