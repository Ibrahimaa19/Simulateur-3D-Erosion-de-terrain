#include "PerlinNoiseTerrain.hpp"
#include "ThermalStress.hpp"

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

template <class Getter> void printBounds(const std::vector<StressCycle>& cells, const char* label, Getter get)
{
    double low = get(cells.front()), high = low;
    for (const auto& cell : cells)
    {
        const double value = get(cell);
        low = std::min(low, value);
        high = std::max(high, value);
    }
    const auto mpa = [](double pa) { return pa == 0.0 ? 0.0 : pa / 1e6; };
    std::cout << label << " : " << mpa(low) << " à " << mpa(high) << " MPa\n";
}

void run(int size, int depthCm, const char* csvPath)
{
    // Même graine, même relief et même phase initiale que terrain_heat.
    std::srand(42);
    PerlinNoiseTerrain terrain;
    terrain.CreatePerlinNoise(size, size, 0.0f, 60.0f, 1.0f, 0.0125f);
    TerrainHeatField heat(terrain);
    for (int n = 0; n < 14 * TerrainHeatField::stepsPerDay; ++n)
        heat.step();

    const ThermalStress model;
    const auto cells = model.advanceDay(heat, depthCm);
    std::cout << size << " x " << size << " | Jour 15 | Profondeur " << depthCm << " cm\n";
    std::cout << std::fixed << std::setprecision(4);
    printBounds(cells, "Minimum journalier", [](const StressCycle& s) { return s.minPa; });
    printBounds(cells, "Maximum journalier", [](const StressCycle& s) { return s.maxPa; });
    printBounds(cells, "Étendue totale", [](const StressCycle& s) { return s.rangePa(); });
    printBounds(cells, "Étendue en traction", [](const StressCycle& s) { return s.tensileRangePa(); });

    if (!csvPath)
        return;

    std::ofstream csv(csvPath);
    if (!csv)
        throw std::runtime_error("Impossible d'ouvrir le fichier CSV");
    csv << "x,z,depth_cm,sigma_min_Pa,sigma_max_Pa,range_Pa,tensile_range_Pa\n" << std::setprecision(17);
    for (int z = 0; z < size; ++z)
        for (int x = 0; x < size; ++x)
        {
            const auto& s = cells[static_cast<std::size_t>(z) * size + x];
            csv << x << ',' << z << ',' << depthCm << ',' << s.minPa << ',' << s.maxPa << ',' << s.rangePa() << ','
                << s.tensileRangePa() << '\n';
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
        if (argc > 4)
            throw std::invalid_argument("Trop de paramètres");
        const int size = argc > 1 ? parseInt(argv[1], 2, 2048) : 128;
        const int depth = argc > 2 ? parseInt(argv[2], 0, TerrainHeatField::nodes - 1) : 0;
        run(size, depth, argc > 3 ? argv[3] : nullptr);
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\nUsage : thermal_stress [taille 2..2048] [profondeur_cm 0..100] [sortie.csv]\n";
        return 1;
    }
}
