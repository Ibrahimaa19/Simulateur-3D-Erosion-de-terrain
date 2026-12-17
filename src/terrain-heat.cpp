#include "PerlinNoiseTerrain.hpp"
#include "TerrainHeatField.hpp"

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
    int result = 0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, result);
    if (parsed.ec != std::errc{} || parsed.ptr != end || result < min || result > max)
        throw std::invalid_argument("Paramètre hors limites");
    return result;
}

void run(int size, int hour, const char* csvPath)
{
    // Même relief pour comparer les heures et les nombres de threads.
    std::srand(42);
    PerlinNoiseTerrain terrain;
    terrain.CreatePerlinNoise(size, size, 0.0f, 60.0f, 1.0f, 0.0125f);
    TerrainHeatField field(terrain);
    const int steps = 14 * field.stepsPerDay + hour * 3600 / field.secondsPerStep;
    for (int n = 0; n < steps; ++n)
        field.step();

    std::cout << size << " x " << size << " | Jour 15, " << hour << " h\n";
    std::cout << "Exposition : " << field.exposureBytes() / 1048576.0 << " Mio\n";
    std::cout << std::fixed << std::setprecision(3);
    std::vector<double> slice;
    for (int cm : {0, 10, 20, 40, 100})
    {
        field.sliceK(cm, slice);
        const auto bounds = std::minmax_element(slice.begin(), slice.end());
        std::cout << std::setw(3) << cm << " cm : " << *bounds.first - 273.15 << " à " << *bounds.second - 273.15
                  << " °C\n";
    }

    if (!csvPath)
        return;

    std::ofstream csv(csvPath);
    if (!csv)
        throw std::runtime_error("Impossible d'ouvrir le fichier CSV");
    csv << "x,z,height,T_0cm_C,T_10cm_C,T_20cm_C,T_40cm_C\n" << std::setprecision(12);
    for (int z = 0; z < size; ++z)
        for (int x = 0; x < size; ++x)
        {
            csv << x << ',' << z << ',' << terrain.getHeight(x, z);
            for (int cm : {0, 10, 20, 40})
                csv << ',' << field.temperatureK(x, z, cm) - 273.15;
            csv << '\n';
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
        const int size = argc > 1 ? parseInt(argv[1], 2, 4096) : 256;
        const int hour = argc > 2 ? parseInt(argv[2], 0, 23) : 12;
        run(size, hour, argc > 3 ? argv[3] : nullptr);
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\nUsage : terrain_heat [taille 2..4096] [heure 0..23] [sortie.csv]\n";
        return 1;
    }
}
