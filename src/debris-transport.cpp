#include "DebrisTransport.hpp"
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

void run(int size, int depthCm, int count, int steps, const char* csvPath)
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
    const FragmentationParameters rock;
    FragmentationField field(terrain, rock);
    const auto events = field.apply(cracks);
    TransportParameters params;
    params.spacingM = 1.0 / terrain.getXzFactor();
    DebrisTransport transport(size, size, field.columns(), params);
    const double v0 = transport.volumeM3();
    transport.advance(steps);
    const double v1 = transport.volumeM3();

    const auto& start = field.columns();
    const auto& end = transport.columns();
    std::size_t eroded = 0, deposited = 0;
    double minDelta = 0, maxDelta = 0;
    for (std::size_t i = 0; i < end.size(); ++i)
    {
        const double ds = end[i].debrisM - start[i].debrisM;
        if (ds < -1e-12)
            ++eroded;
        if (ds > 1e-12)
            ++deposited;
        minDelta = std::min(minDelta, ds);
        maxDelta = std::max(maxDelta, ds);
    }
    std::cout << size << " x " << size << " | " << depthCm << " cm | " << count << " cycles thermiques | " << steps
              << " pas de transport\n"
              << "Paramètres illustratifs, seuil par face = " << params.criticalSlope << "\n"
              << "Cellules fragmentées : " << events << "\n"
              << "Perte nette de débris : " << eroded << " cellules\n"
              << "Dépôt net : " << deposited << " cellules\n"
              << std::fixed << std::setprecision(6) << "Volume avant / après : " << v0 << " / " << v1 << " m³\n"
              << "Variation due au transport : " << 1000 * minDelta << " à " << 1000 * maxDelta << " mm\n"
              << std::scientific << "Écart absolu de masse : " << std::abs(v1 - v0) * rock.debrisKgM3 << " kg\n";
    if (!csvPath)
        return;
    std::ofstream csv(csvPath);
    if (!csv)
        throw std::runtime_error("Impossible d'ouvrir le fichier CSV");
    csv << "x,z,depth_cm,cycles,steps,fragmented,initial_m,bedrock_m,debris_before_m,debris_after_m,surface_m,delta_"
           "transport_m\n"
        << std::setprecision(17);
    for (std::size_t i = 0; i < end.size(); ++i)
    {
        const auto& c = end[i];
        csv << i % size << ',' << i / size << ',' << depthCm << ',' << count << ',' << steps << ',' << c.fragmented
            << ',' << (*terrain.getData())[i] << ',' << c.bedrockM << ',' << start[i].debrisM << ',' << c.debrisM << ','
            << c.surfaceM() << ',' << c.debrisM - start[i].debrisM << '\n';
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
        if (argc > 6)
            throw std::invalid_argument("Trop de paramètres");
        const int size = argc > 1 ? parseInt(argv[1], 2, 2048) : 128;
        const int depth = argc > 2 ? parseInt(argv[2], 0, TerrainHeatField::nodes - 1) : 10;
        const int count = argc > 3 ? parseInt(argv[3], 0, 1000000000) : 900000;
        const int steps = argc > 4 ? parseInt(argv[4], 0, 1000000) : 100;
        run(size, depth, count, steps, argc > 5 ? argv[5] : nullptr);
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\nUsage : debris_transport [taille] [profondeur_cm] [cycles] [pas] [sortie.csv]\n";
        return 1;
    }
}
