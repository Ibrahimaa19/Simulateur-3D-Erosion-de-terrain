#include "DayNightCycle.hpp"
#include "HeatColumnSolver.hpp"

#include <iomanip>
#include <iostream>
#include <vector>

// Écrit la dernière journée sur la sortie standard au format CSV.
// Exemple depuis la racine du dépôt : ./build-heat/day_night > build-heat/day-night.csv
int main()
{
    constexpr double meanK = 273.15 + 15.0;
    const DayNightCycle cycle(meanK, 10.0, 14.0);
    constexpr double alpha = 1e-6; // m²/s, valeur illustrative
    constexpr int depthCm = 100;
    constexpr int stepsPerDay = 24 * 60;
    constexpr double dt = DayNightCycle::periodS / stepsPerDay;
    constexpr int warmupSteps = 14 * stepsPerDay;

    // Un nœud par centimètre. Au fond de la colonne, T reste à 15 °C.
    std::vector<double> profile(depthCm + 1, meanK);
    const HeatColumnSolver heat(profile.size(), 0.01, dt, alpha);

    std::cout << "hour";
    for (int cm = 0; cm <= depthCm; ++cm)
        std::cout << ",T_" << cm << "cm_C";
    std::cout << '\n' << std::fixed << std::setprecision(7);

    for (int n = 1; n <= warmupSteps + stepsPerDay; ++n)
    {
        // Euler implicite utilise le bord au nouvel instant, soit n * dt.
        heat.step(profile, cycle.surfaceK(n * dt), meanK);
        if (n < warmupSteps)
            continue;

        // Le fichier contient les deux minuits encadrant la journée.
        std::cout << (n - warmupSteps) * dt / 3600.0;
        for (double temperatureK : profile)
            std::cout << ',' << temperatureK - 273.15;
        std::cout << '\n';
    }
    return std::cout.flush() ? 0 : 1;
}
