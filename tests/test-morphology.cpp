#include "Morphology.hpp"
#include "PerlinNoiseTerrain.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <omp.h>
#include <stdexcept>

namespace
{
void check(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

class Grid : public Terrain
{
  public:
    Grid(int w, int h, float spacing = 1.0f)
    {
        mWidth = w;
        mHeight = h;
        mXzFactor = 1.0f / spacing;
        mData.assign(w * h, 0.0f);
    }
};

std::vector<StressCycle> day15(Terrain& terrain)
{
    TerrainHeatField heat(terrain);
    for (int i = 0; i < 14 * TerrainHeatField::stepsPerDay; ++i)
        heat.step();
    return ThermalStress().advanceDay(heat, 10);
}

void referenceAndFeedback()
{
    std::srand(42);
    PerlinNoiseTerrain t;
    t.CreatePerlinNoise(128, 128, 0, 60, 1, 0.0125f);
    const auto original = *t.getData();
    const auto load = day15(t);
    const ParisLaw law;
    const auto cracks = law.advanceField(std::vector<CrackState>(load.size(), {0.0005, false}), load, 900000);
    FragmentationField field(t);
    const auto events = field.apply(cracks);
    DebrisTransport transport(128, 128, field.columns());
    transport.advance(100);

    Morphology model(t);
    const auto balance = model.advance(900000, 100);
    check(balance.events == events && events > 0 && events < load.size(), "Event count changed");
    check(std::abs(balance.massErrorKg) < 1e-7, "Rock to debris mass");
    Grid next(128, 128);
    for (std::size_t i = 0; i < load.size(); ++i)
    {
        const auto& c = model.columns()[i];
        const auto& expected = transport.columns()[i];
        check(c.bedrockM == expected.bedrockM && c.debrisM == expected.debrisM, "First episode mismatch");
        if (!cracks[i].critical)
            check(model.cracks()[i].lengthM == cracks[i].lengthM, "Lost subcritical crack");
        (*next.getData())[i] = static_cast<float>(c.surfaceM());
    }
    const auto prior = model.cracks();
    const auto newLoad = day15(next);
    const auto predicted = law.advanceField(prior, newLoad, 1);
    const auto oldGeometry = law.advanceField(prior, load, 1);
    model.advance(1, 0);
    bool different = false;
    for (std::size_t i = 0; i < load.size(); ++i)
    {
        if (predicted[i].critical)
            continue;
        check(model.cracks()[i].lengthM == predicted[i].lengthM, "Incorrect loading after transport");
        different |= predicted[i].lengthM != oldGeometry[i].lengthM;
    }
    check(different, "Test does not distinguish new geometry");
    check(*t.getData() == original, "Input was overwritten");
    std::cout << events << " ruptures, " << balance.debrisM3 << " m3, " << balance.massErrorKg << " kg\n";
}

MorphologyParameters rapidFailure()
{
    MorphologyParameters p;
    p.fatigue.threshold = 0;
    p.fatigue.toughness = 1e-6; // Cas synthétique, une rupture par cycle.
    return p;
}

void stockAndTransport()
{
    Grid t(3, 2, 2);
    t.setHeight(0, 0, 5);
    auto p = rapidFailure();
    p.rock.availableM = 0.0025;
    Morphology model(t, p);
    const auto start = model.advance(2, 0);
    check(start.events == 12 && start.activeCells == 6, "Multiple events per cell");
    check(std::abs(start.removedM3 - 0.048) < 1e-12, "Cell area");
    const auto end = model.advance(2, 0);
    check(end.events == 6 && std::abs(end.removedM3 - 0.012) < 1e-12, "Partial final layer");
    for (const auto& c : model.columns())
        check(c.availableM == 0 && std::abs(c.debrisM - 0.00375) < 1e-14, "Stock bound");
    check(model.advance(10, 0).events == 0, "Exhausted stock broke twice");
    const auto moving = model.advance(0, 1);
    check(moving.events == 0 && model.columns()[0].debrisM < 0.00375, "Lost stored debris");
    check(std::abs(moving.massErrorKg) < 1e-9 && std::abs(moving.debrisM3 - 0.09) < 1e-12, "Closed boundary");
    const auto before = model.columns();
    model.advance(0, 0);
    for (std::size_t i = 0; i < before.size(); ++i)
        check(model.columns()[i].surfaceM() == before[i].surfaceM(), "Zero step moved terrain");
}

void splitting()
{
    // Sur une surface horizontale sans flux, le chargement ne change pas.
    Grid t(4, 3);
    Morphology single(t), split(t);
    omp_set_num_threads(1);
    const auto combined = single.advance(2400000, 0);
    omp_set_num_threads(4);
    const auto a = split.advance(600000, 0);
    const auto b = split.advance(1800000, 0);
    check(a.events + b.events == combined.events && combined.events > 12, "Cycle count across failure");
    for (std::size_t i = 0; i < single.columns().size(); ++i)
    {
        check(std::abs(single.columns()[i].surfaceM() - split.columns()[i].surfaceM()) < 1e-12, "Split surface");
        check(std::abs(single.cracks()[i].lengthM - split.cracks()[i].lengthM) < 1e-12, "Residual cycles");
    }
}
} // namespace

int main()
{
    try
    {
        referenceAndFeedback();
        stockAndTransport();
        splitting();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
