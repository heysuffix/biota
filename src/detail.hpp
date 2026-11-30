#pragma once
#include "eco/world.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace eco::detail {
constexpr double pi = 3.14159265358979323846;
constexpr unsigned species_limit = 4096;
constexpr std::size_t cell_limit = 1000000;

inline double unit(double value) { return std::clamp(value, 0.0, 1.0); }
inline bool range(double value, double low, double high) {
    return std::isfinite(value) && value >= low && value <= high;
}
inline void require(bool condition, const char* message) {
    if (!condition) throw std::invalid_argument(message);
}
inline void validate(const Config& c) {
    require(c.width > 0 && c.height > 0 &&
        static_cast<std::uint64_t>(c.width) * c.height <= cell_limit, "invalid world dimensions");
    require(c.days_per_year >= 4 && c.days_per_year <= 100000 &&
        c.animal_limit > 0 && c.animal_limit <= 1000000, "invalid world limits");
    require(range(c.rainfall, 0, 1) && range(c.evaporation, 0, 1) &&
        range(c.fire_chance, 0, 1), "invalid climate parameters");
}
inline void validate(const Weather& w) {
    require(range(w.rainfall_multiplier, 0, 4) && range(w.evaporation_multiplier, 0, 4) &&
        range(w.temperature_offset, -100, 100), "invalid weather");
}
inline void validate(const Biome& b) {
    require(range(b.temperature_offset, -100, 100) && range(b.rainfall_multiplier, 0, 4) &&
        range(b.evaporation_multiplier, 0, 4) && range(b.fertility, 0, 4) &&
        range(b.movement_cost, 0, 1) && range(b.fire_susceptibility, 0, 4), "invalid biome");
}
inline void validate(const PlantSpecies& p) {
    require(range(p.growth, 0, 1) && range(p.water_need, 0, 1) &&
        range(p.seed_chance, 0, 1) && range(p.max_biomass, 0.001, 1) &&
        range(p.min_temperature, -100, 100) && range(p.max_temperature, p.min_temperature, 100) &&
        range(p.competitive_strength, 0, 4) && static_cast<unsigned>(p.stratum) < stratum_count &&
        range(p.shade_tolerance, 0, 1) && range(p.opacity, 0, 1) && range(p.flammability, 0, 1) &&
        range(p.seed_dormancy, 0, 1) && range(p.pollinator_dependence, 0, 1) &&
        range(p.seasonal_growth, 0, 1) && range(p.root_depth, 0, 1),
        "invalid plant species");
}
inline void validate(const AnimalSpecies& a) {
    require(static_cast<unsigned>(a.diet) <= 2 && range(a.metabolism, 0, 1) &&
        range(a.thirst, 0, 1) && range(a.food_gain, 0, 1) &&
        range(a.reproduction_chance, 0, 1) && range(a.attack_chance, 0, 1) &&
        range(a.preferred_temperature, -100, 100) && a.maturity < a.lifespan &&
        a.lifespan <= 1000000 && a.browse_mask <= 15 && range(a.pollination, 0, 1) &&
        range(a.sociability, 0, 1) && range(a.migration, 0, 1) &&
        range(a.susceptibility, 0, 1) && range(a.recovery, 0, 1), "invalid animal species");
}
template<class T> const T& lookup(const std::vector<T>& values, Species id) {
    require(id > 0 && id <= values.size(), "unknown species");
    return values[id - 1];
}
} // namespace eco::detail
