#include "ParisLaw.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <omp.h>
#include <stdexcept>

namespace
{
constexpr CrackState seed{0.0005};
constexpr StressCycle daily{-4e6, 4e6};
const double k = 1.12 * 4.0 * std::sqrt(std::acos(-1.0));

void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <class Error, class F> void expectError(F run)
{
    try
    {
        run();
    }
    catch (const Error&)
    {
        return;
    }
    throw std::runtime_error("Expected a validation error");
}

void checkGrowth()
{
    const ParisLaw law;
    // m = 3 : 1/sqrt(a) dépend linéairement de N, avec k en MPa.
    const double expected = 1.0 / std::pow(1.0 / std::sqrt(seed.lengthM) - 0.5e-6 * k * k * k * 100000, 2);
    const auto full = law.advance(seed, daily, 100000);
    const auto first = law.advance(seed, daily, 40000);
    const auto split = law.advance(first, daily, 60000);
    check(!full.critical && std::abs(full.lengthM - expected) < 1e-14, "Analytic m=3 solution");
    check(!split.critical && std::abs(split.lengthM - expected) < 1e-14, "Split cycle blocks");
    check(law.advance(seed, {-40e6, 4e6}, 100000).lengthM == full.lengthM, "Compression affected growth");

    for (double m : {2.0, 2.0 + 1e-12, 2.0 - 1e-12})
    {
        ParisParameters p;
        p.exponent = m;
        const auto sol = ParisLaw(p).advance(seed, daily, 1000);
        const double exponential = seed.lengthM * std::exp(1e-6 * k * k * 1000);
        check(!sol.critical && std::abs(sol.lengthM - exponential) < 1e-14, "Limit near m=2");
    }
    std::cout << "100000 cycles at 4 MPa, length = " << full.lengthM * 1000 << " mm\n";
}

void checkLimits()
{
    const ParisLaw law;
    for (const StressCycle load : {StressCycle{-6e6, -2e6}, StressCycle{2e6, 2e6}, StressCycle{0, 1e6}})
    {
        const auto result = law.advance(seed, load, 1000000000);
        check(result.lengthM == seed.lengthM && !result.critical, "Unexpected fatigue");
    }
    check(law.advance(seed, daily, 0).lengthM == seed.lengthM, "Zero cycles");
    check(law.advance({0.0}, daily, 500).lengthM == 0.0, "Artificial nucleation");
    const auto overload = law.advance(seed, {30e6, 30e6}, 1);
    check(overload.critical && overload.lengthM == seed.lengthM, "Initial overload");
    check(!law.advance(seed, daily, 146923).critical, "Premature failure");
    const double limit = 1.0 / (k * k);
    for (const auto n : {146924, 1000000000})
    {
        const auto hit = law.advance(seed, daily, n);
        check(hit.critical && std::abs(hit.lengthM - limit) < 1e-14, "Critical length");
        const auto after = law.advance(hit, {0, 2e6}, 100);
        check(after.critical && after.lengthM == hit.lengthM, "Failure state lost");
    }
    // Même pic de 4 MPa, étendue de 3 MPa. La croissance ralentit et la limite reste identique.
    check(!law.advance(seed, {1e6, 4e6}, 146924).critical, "Confusion between peak and range");
    const auto tension = law.advance(seed, {1e6, 4e6}, 1000000);
    check(tension.critical && std::abs(tension.lengthM - limit) < 1e-14, "Peak stress criterion");
}

class FlatGrid : public Terrain
{
  public:
    FlatGrid()
    {
        mWidth = 7;
        mHeight = 5;
        mData.assign(mWidth * mHeight, 0.0f);
    }
};

void checkField()
{
    const ParisLaw law;
    FlatGrid terrain;
    TerrainHeatField heat(terrain);
    omp_set_dynamic(0);
    omp_set_num_threads(1);
    auto loads = ThermalStress().advanceDay(heat, 0);
    check(loads.size() == 35, "Wrong field dimensions");
    const std::vector<CrackState> initial(loads.size(), seed);
    const auto day = law.advanceField(initial, loads, 100000);
    for (const auto& crack : day)
        check(std::abs(crack.lengthM - law.advance(seed, daily, 100000).lengthM) < 1e-12, "Thermal coupling");

    for (std::size_t i = 0; i < loads.size(); ++i)
        loads[i].maxPa = 0.25e6 * i;
    const auto serial = law.advanceField(initial, loads, 100000);
    omp_set_num_threads(4);
    const auto parallel = law.advanceField(initial, loads, 100000);
    for (std::size_t i = 0; i < serial.size(); ++i)
    {
        const auto cell = law.advance(seed, loads[i], 100000);
        check(cell.lengthM == serial[i].lengthM && cell.critical == serial[i].critical, "Cell ordering");
        check(cell.lengthM == parallel[i].lengthM && cell.critical == parallel[i].critical, "Parallel result");
    }
    expectError<std::invalid_argument>([&] { law.advanceField({}, loads, 1); });
    loads[8].maxPa = std::numeric_limits<double>::quiet_NaN();
    expectError<std::runtime_error>([&] { law.advanceField(initial, loads, 1); });
}

void checkInputs()
{
    const ParisLaw law;
    expectError<std::invalid_argument>([&] { law.advance({-1.0}, daily, 1); });
    expectError<std::invalid_argument>([&] { law.advance(seed, {3.0, 2.0}, 1); });
    ParisParameters p;
    p.threshold = p.toughness;
    expectError<std::invalid_argument>([&] { ParisLaw invalid(p); });
    p.threshold = 0.0;
    p.exponent = 0.0;
    expectError<std::invalid_argument>([&] { ParisLaw invalid(p); });
}
} // namespace

int main()
{
    try
    {
        checkGrowth();
        checkLimits();
        checkField();
        checkInputs();
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
