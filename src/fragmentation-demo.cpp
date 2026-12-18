#include "Fragmentation.hpp"
#include "PerlinNoiseTerrain.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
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
    // Une cellule de calcul représente ici 1 m². Aucune redistribution latérale.
    constexpr double areaM2 = 1.0;
    const FragmentationParameters p;
    FragmentationField field(terrain, p);
    const auto events = field.apply(cracks);
    const auto& columns = field.columns();
    const auto& heights = *terrain.getData();
    long double removedM3 = 0, producedM3 = 0;
    double maxChangeM = 0;
    for (std::size_t i = 0; i < columns.size(); ++i)
    {
        const auto& c = columns[i];
        removedM3 += (heights[i] - c.bedrockM) * areaM2;
        producedM3 += c.debrisM * areaM2;
        maxChangeM = std::max(maxChangeM, std::abs(c.surfaceM() - heights[i]));
    }
    const auto beforeKg = removedM3 * p.rockKgM3;
    const auto afterKg = producedM3 * p.debrisKgM3;
    std::cout << size << " x " << size << " | " << depthCm << " cm | " << count << " cycles identiques\n"
              << "Hypothèse illustrative : 1 mm de roche par cellule critique de 1 m²\n"
              << "Cellules fragmentées : " << events << " / " << columns.size() << '\n'
              << std::fixed << std::setprecision(4) << "Roche convertie : " << removedM3 << " m³ | " << beforeKg
              << " kg\n"
              << "Débris produits : " << producedM3 << " m³ | " << afterKg << " kg\n"
              << "Variation maximale de surface (valeur absolue) : " << maxChangeM * 1000 << " mm\n"
              << std::scientific << "Écart absolu de masse : " << std::abs(beforeKg - afterKg) << " kg\n";
    if (!csvPath)
        return;
    std::ofstream csv(csvPath);
    if (!csv)
        throw std::runtime_error("Impossible d'ouvrir le fichier CSV");
    csv << "x,z,depth_cm,cycles,crack_m,critical,fragmented,initial_m,bedrock_m,debris_m,surface_m,available_m\n"
        << std::setprecision(17);
    for (std::size_t i = 0; i < columns.size(); ++i)
    {
        const auto& c = columns[i];
        csv << i % size << ',' << i / size << ',' << depthCm << ',' << count << ',' << cracks[i].lengthM << ','
            << cracks[i].critical << ',' << c.fragmented << ',' << heights[i] << ',' << c.bedrockM << ',' << c.debrisM
            << ',' << c.surfaceM() << ',' << c.availableM << '\n';
    }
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
        const int count = argc > 3 ? parseInt(argv[3], 0, 1000000000) : 900000;
        run(size, depth, count, argc > 4 ? argv[4] : nullptr);
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\nUsage : fragmentation [taille] [profondeur_cm] [cycles] [sortie.csv]\n";
        return 1;
    }
}
