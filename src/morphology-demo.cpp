#include "Morphology.hpp"
#include "PerlinNoiseTerrain.hpp"

#include <charconv>
#include <cstdlib>
#include <csignal>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace
{
volatile std::sig_atomic_t interrupted = 0;
void interrupt(int) { interrupted = 1; }

std::uint64_t duration(std::string_view value)
{
    std::uint64_t n = 0;
    const auto last = value.data() + value.size();
    const auto result = std::from_chars(value.data(), last, n);
    if (result.ec != std::errc{} || result.ptr != last)
        throw std::invalid_argument("Nombre de pas invalide");
    return n;
}

int number(std::string_view text, int min, int max)
{
    int n = 0;
    const auto last = text.data() + text.size();
    const auto result = std::from_chars(text.data(), last, n);
    if (result.ec != std::errc{} || result.ptr != last || n < min || n > max)
        throw std::invalid_argument("Paramètre hors limites");
    return n;
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
        if (argc > 7)
            throw std::invalid_argument("Trop de paramètres");
        const auto episodes = argc > 1 ? duration(argv[1]) : 5;
        const int cycles = argc > 2 ? number(argv[2], 0, 1000000000) : 900000;
        const int steps = argc > 3 ? number(argv[3], 0, 1000000) : 100;
        const int size = argc > 4 ? number(argv[4], 2, 2048) : 128;
        MorphologyParameters params;
        if (argc > 5)
            params.depthCm = number(argv[5], 0, TerrainHeatField::nodes - 1);

        std::srand(42);
        PerlinNoiseTerrain terrain;
        terrain.CreatePerlinNoise(size, size, 0.0f, 60.0f, 1.0f, 0.0125f);
        if (episodes == 0)
        {
            params.deepBedrock = true;
            std::signal(SIGINT, interrupt);
            std::cout << "Calcul continu. Ctrl+C pour terminer après le pas en cours.\n";
        }
        Morphology simulation(terrain, params);
        std::cout << size << " x " << size << " | " << params.depthCm << " cm | " << cycles
                  << " cycles par épisode | " << steps << " pas de transport par épisode\n"
                  << "Paramètres illustratifs. Bilan de masse cumulé, bords fermés.\n"
                  << "épisode  cellules  ruptures  roche retirée (m³)  débris cumulés (m³)  écart (kg)\n";
        for (std::uint64_t k = 0; !interrupted && (episodes == 0 || k < episodes); ++k)
        {
            const auto r = simulation.advance(cycles, steps);
            std::cout << std::setw(7) << (k + 1) << std::setw(10) << r.activeCells << std::setw(10) << r.events
                      << std::fixed << std::setprecision(6) << std::setw(20) << r.removedM3 << std::setw(21)
                      << r.debrisM3 << std::scientific << std::setprecision(3) << std::setw(14) << r.massErrorKg
                      << std::endl;
        }
        if (argc == 7)
        {
            std::ofstream out(argv[6]);
            out.exceptions(std::ios::badbit | std::ios::failbit);
            out << "x,z,initial_m,bedrock_m,debris_m,surface_m,available_m,crack_m,delta_surface_m\n"
                << std::setprecision(17);
            for (std::size_t i = 0; i < simulation.columns().size(); ++i)
            {
                const auto& c = simulation.columns()[i];
                const auto h = (*terrain.getData())[i];
                out << i % size << ',' << i / size << ',' << h << ',' << c.bedrockM << ',' << c.debrisM << ','
                    << c.surfaceM() << ',' << c.availableM << ',' << simulation.cracks()[i].lengthM << ','
                    << c.surfaceM() - h << '\n';
            }
            out.close();
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << "\nUsage : morphology [episodes, 0 pour continuer jusqu’à Ctrl+C] [cycles_par_episode] [pas_transport] "
                     "[taille] [profondeur_cm] [sortie.csv]\n";
        return 1;
    }
}
