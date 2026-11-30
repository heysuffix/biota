#include "detail.hpp"

namespace eco {
using namespace detail;

void World::update_land() {
    hydrology_ = {};
    const double phase = static_cast<double>(day_ % config_.days_per_year) / config_.days_per_year;
    const double wave = std::sin(2 * pi * phase);
    const double season = 0.5 + 0.5 * wave;
    const double base_temperature = 18.0 + 12.0 * wave + weather_.temperature_offset;
    const auto local_temperature = [&](const Cell& cell) {
        return base_temperature - 0.0065 * cell.elevation + biomes_[cell.biome].temperature_offset;
    };
    const double rain = config_.rainfall * weather_.rainfall_multiplier * (0.5 + random()) *
        (1.0 + 0.4 * std::cos(2 * pi * phase));
    const auto previous = cells_;
    std::vector<double> runoff(cells_.size(), 0);
    std::vector<double> pollinators(cells_.size(), 0);
    for (const auto& animal : animals_)
        pollinators[index(animal.position)] += lookup(species_,animal.species).pollination;

    for (std::size_t i = 0; i < cells_.size(); ++i) {
        const auto& old = previous[i];
        auto lowest = i;
        for (auto n : neighbors(i))
            if (previous[n].elevation < previous[lowest].elevation) lowest = n;
        if (lowest != i) {
            const double flow = old.water * 0.08;
            runoff[i] -= flow;
            runoff[lowest] += flow;
        }
    }
    for (std::size_t i = 0; i < cells_.size(); ++i) {
        auto& c = cells_[i];
        const auto& old = previous[i];
        const double temp = local_temperature(c);
        const auto& biome = biomes_[c.biome];
        const double precipitation = rain * biome.rainfall_multiplier;
        hydrology_.precipitation += precipitation;
        double liquid = old.water + runoff[i];
        if (temp < 0) {
            c.snow += precipitation;
            hydrology_.overflow += std::max(0.0,c.snow - 1);
            c.snow = unit(c.snow);
        } else {
            const auto melt = std::min(c.snow,temp * 0.02);
            c.snow -= melt;
            liquid += precipitation + melt;
        }
        const double evaporation = std::min(liquid,config_.evaporation * weather_.evaporation_multiplier *
            biome.evaporation_multiplier * std::max(0.0,temp / 20.0));
        liquid -= evaporation;
        hydrology_.evaporation += evaporation;
        const double infiltration = std::min({liquid * c.permeability * 0.15,1 - c.groundwater,liquid});
        liquid -= infiltration; c.groundwater += infiltration;
        hydrology_.infiltration += infiltration;
        const double release = std::min(c.groundwater * 0.02,std::max(0.0,1 - liquid));
        c.groundwater -= release; liquid += release;
        hydrology_.overflow += std::max(0.0,liquid - 1);
        c.water = unit(liquid);

        const double decay = c.litter * (0.01 + 0.05 * c.water);
        c.litter -= decay;
        const double retained = std::min(decay * c.permeability * 0.3,1 - c.organic);
        c.organic += retained;
        const double mineralized = c.organic * (0.002 + 0.01 * c.water);
        c.organic -= mineralized;
        c.nutrients = unit(c.nutrients + (decay - retained + mineralized) * 0.7 * biome.fertility);
        bool burning = old.fire > 0;
        if (!burning && edible(old,15) > 0.05) {
            double chance = config_.fire_chance * (1 - c.water);
            for (auto n : neighbors(i)) if (previous[n].fire) chance += 0.2 * (1 - c.water);
            if (random() < unit(chance * biome.fire_susceptibility)) {
                c.fire = 3; burning = true;
                events_.push_back({EventKind::ignition,0,position(i)});
            }
        }
        // Use the previous canopy for light, and allocate finite water and nutrients from top to bottom.
        for (unsigned n = stratum_count; n-- > 0;) {
            auto stand = read_stand(c,n);
            if (!stand.species && !stand.seed_species) continue;
            if (burning) {
                if (stand.species) {
                    const auto& s = lookup(plants_,stand.species);
                    const double burned = stand.biomass * s.flammability;
                    stand.biomass -= burned;
                    c.nutrients = unit(c.nutrients + burned * 0.15);
                }
                stand.seeds *= 0.5;
            } else if (stand.species) {
                const auto& s = lookup(plants_,stand.species);
                const double illumination = s.shade_tolerance == 1 ? 1 : layer_light(old,n);
                const double light_factor = s.shade_tolerance + (1 - s.shade_tolerance) * illumination;
                const double available = c.water + c.groundwater * s.root_depth;
                if (temp >= s.min_temperature && temp <= s.max_temperature && available >= s.water_need) {
                    double gain = std::min(s.max_biomass - stand.biomass,
                        s.growth * unit(available) * c.nutrients * biome.fertility * (0.25 + stand.biomass) *
                        light_factor * (1 - s.seasonal_growth * (1 - season)));
                    if (s.water_need > 0) gain = std::min(gain,available / s.water_need);
                    gain = std::min(gain,c.nutrients / 0.3);
                    stand.biomass += gain;
                    const double demand = s.water_need * gain;
                    const double surface = std::min(c.water,demand);
                    hydrology_.plant_uptake += demand;
                    c.water -= surface;
                    c.groundwater = std::max(0.0,c.groundwater - (demand - surface));
                    c.nutrients = unit(c.nutrients - gain * 0.3);
                } else {
                    const double loss = stand.biomass * 0.05;
                    stand.biomass -= loss;
                    c.litter = unit(c.litter + loss);
                }
            }
            if (stand.biomass < 0.000001) { stand.biomass = 0; stand.species = 0; }
            if (!burning && !stand.species && stand.seed_species) {
                const auto& s = lookup(plants_,stand.seed_species);
                if (temp >= s.min_temperature && temp <= s.max_temperature && c.water >= s.water_need &&
                    random() < (1 - s.seed_dormancy) * stand.seeds) {
                    stand.species = stand.seed_species;
                    stand.biomass = std::min(0.02,s.max_biomass);
                    stand.seeds *= 0.5;
                }
            }
            if (stand.seed_species) stand.seeds *= 0.995;
            if (stand.seeds < 0.000001) { stand.seeds = 0; stand.seed_species = 0; }
            write_stand(c,n,stand);
        }
        if (burning) { hydrology_.fire_loss += c.water * 0.2; c.water *= 0.8; --c.fire; }
    }
    // Dispersal uses yesterday's stands, preventing multiple generations within one tick.
    for (std::size_t i = 0; i < cells_.size(); ++i) {
        const auto adjacent = neighbors(i);
        if (adjacent.empty() || previous[i].fire || cells_[i].fire) continue;
        for (unsigned n = 0; n < stratum_count; ++n) {
            const auto old = read_stand(previous[i],n);
            if (!old.species || old.biomass < 0.2 || read_stand(cells_[i],n).species != old.species) continue;
            const auto& s = lookup(plants_,old.species);
            const double pollen = 1 - s.pollinator_dependence * (1 - unit(pollinators[i]));
            if (random() >= s.seed_chance * pollen * (1 - s.seasonal_growth * (1 - season))) continue;
            const auto target_index = adjacent[static_cast<std::size_t>(random() * adjacent.size())];
            auto& target = cells_[target_index];
            if (target.fire) continue;
            if (s.seed_dormancy > 0) { seed(position(target_index),old.species,0.25); continue; }
            const double temp = local_temperature(target);
            if (target.water < s.water_need || temp < s.min_temperature || temp > s.max_temperature) continue;
            auto stand = read_stand(target,n);
            bool establishes = !stand.species;
            if (stand.species && stand.species != old.species && stand.biomass < 0.15) {
                const auto& resident = lookup(plants_,stand.species);
                establishes = s.competitive_strength > resident.competitive_strength &&
                    random() < unit((s.competitive_strength - resident.competitive_strength) * (1 - stand.biomass));
            }
            if (establishes) {
                target.litter = unit(target.litter + stand.biomass);
                stand.species = old.species; stand.biomass = std::min(0.02,s.max_biomass);
                write_stand(target,n,stand);
            }
        }
    }
}
} // namespace eco
