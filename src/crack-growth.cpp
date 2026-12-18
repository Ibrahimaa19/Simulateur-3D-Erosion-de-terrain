#include "ParisLaw.hpp"
#include "PerlinNoiseTerrain.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
int parseInt(std::string_view text, int min, int max)
{
    int value = 0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end || value < min || value > max)
        throw std::invalid_argument("Paramètre hors limites");
    return value;
}

void run(int size, int depthCm, int count, const char* csvPath)
{
    // Même relief et mêmes conditions thermiques que l'étape 4.
    std::srand(42);
    PerlinNoiseTerrain terrain;
    terrain.CreatePerlinNoise(size, size, 0.0f, 60.0f, 1.0f, 0.0125f);
    TerrainHeatField heat(terrain);
    for (int n = 0; n < 14 * TerrainHeatField::stepsPerDay; ++n)
        heat.step();

    // On répète le cycle du jour 15, sans recalculer la thermique pour chaque jour.
    const auto loads = ThermalStress().advanceDay(heat, depthCm);
    constexpr double initialM = 0.0005;
    const ParisLaw law;
    const auto cracks = law.advanceField(std::vector<CrackState>(loads.size(), {initialM, false}), loads, count);
    std::size_t critical = 0, growing = 0;
    double low = cracks.front().lengthM, high = low;
    for (const auto& crack : cracks)
    {
        if (crack.critical)
            ++critical;
        else if (crack.lengthM > initialM)
            ++growing;
        low = std::min(low, crack.lengthM);
        high = std::max(high, crack.lengthM);
    }
    std::cout << size << " x " << size << " | " << depthCm << " cm | " << count << " cycles identiques\n"
              << "Paramètres illustratifs, fissure initiale de 0,5 mm\n"
              << "Sans croissance : " << cracks.size() - growing - critical << "\n"
              << "Croissance sous-critique : " << growing << "\n"
              << "Seuil de rupture atteint : " << critical << "\n"
              << std::fixed << std::setprecision(6) << "Longueur finale : " << 1000 * low << " à " << 1000 * high
              << " mm\n";

    if (!csvPath)
        return;
    std::ofstream csv(csvPath);
    if (!csv)
        throw std::runtime_error("Impossible d'ouvrir le fichier CSV");
    csv << "x,z,depth_cm,cycles,sigma_max_Pa,tensile_range_Pa,initial_m,final_m,critical\n" << std::setprecision(17);
    for (std::size_t i = 0; i < cracks.size(); ++i)
        csv << i % size << ',' << i / size << ',' << depthCm << ',' << count << ',' << loads[i].maxPa << ','
            << loads[i].tensileRangePa() << ',' << initialM << ',' << cracks[i].lengthM << ',' << cracks[i].critical
            << '\n';
    csv.close();
    if (!csv)
        throw std::runtime_error("Écriture CSV incomplète");
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
        if (argc > 5)
            throw std::invalid_argument("Trop de paramètres");
        const int size = argc > 1 ? parseInt(argv[1], 2, 2048) : 128;
        const int depth = argc > 2 ? parseInt(argv[2], 0, TerrainHeatField::nodes - 1) : 10;
        const int count = argc > 3 ? parseInt(argv[3], 0, 1000000000) : 100000;
        run(size, depth, count, argc > 4 ? argv[4] : nullptr);
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\nUsage : crack_growth [taille] [profondeur_cm] [cycles] [sortie.csv]\n";
        return 1;
    }
}
