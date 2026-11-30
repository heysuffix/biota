#include "detail.hpp"
#include <limits>
#include <utility>

namespace eco {
using namespace detail;

void World::update_animals() {
    const auto count = animals_.size();
    const double phase = static_cast<double>(day_ % config_.days_per_year) / config_.days_per_year;
    const double seasonal_target = 20 + 8 * std::cos(2 * pi * phase);
    const double base_temperature = 18 + 12 * std::sin(2 * pi * phase) + weather_.temperature_offset;
    std::vector<std::vector<std::size_t>> occupants(cells_.size());
    std::vector<std::vector<unsigned>> routes(species_.size());
    const bool summer = day_ % config_.days_per_year < config_.days_per_year / 2;
    std::vector<bool> active(species_.size(),false);
    for (const auto& animal : animals_) active[animal.species-1]=true;
    for (const auto& route : routes_)
        if (active[route.species-1] && lookup(species_,route.species).migration > 0)
            routes[route.species-1] = migration_distances(summer ? route.summer : route.winter);
    std::vector<bool> dead(count, false);
    std::vector<std::pair<Position, Species>> births;
    for (std::size_t i = 0; i < count; ++i) occupants[index(animals_[i].position)].push_back(i);
    std::vector<double> exposure(cells_.size(),0);
    for (const auto& animal : animals_) exposure[index(animal.position)] += animal.infection;
    auto kill = [&](std::size_t i) {
        if (dead[i]) return;
        dead[i] = true;
        auto& a = animals_[i];
        auto& c = cells_[index(a.position)];
        c.litter = unit(c.litter + 0.15);
        events_.push_back({EventKind::death, a.id, a.position});
    };
    for (std::size_t i = 0; i < count; ++i) {
        auto& a = animals_[i];
        const auto& s = lookup(species_, a.species);
        ++a.age;
        if (a.infection > 0) {
            a.energy = unit(a.energy - a.infection * 0.05);
            a.infection = std::max(0.0,a.infection - s.recovery);
            if (a.infection == 0) {
                a.immunity = 1;
                events_.push_back({EventKind::recovery,a.id,a.position});
            }
        } else if (s.susceptibility > 0 && exposure[index(a.position)] > 0 &&
            random() < unit(exposure[index(a.position)] * 0.2 * s.susceptibility * (1 - a.immunity))) {
            a.infection = 0.5;
            events_.push_back({EventKind::infection,a.id,a.position});
        }
        a.immunity = std::max(0.0,a.immunity - 0.005);
        a.energy = unit(a.energy - s.metabolism);
        a.hydration = unit(a.hydration - s.thirst);
        if (a.age >= s.lifespan || a.energy == 0 || a.hydration == 0) kill(i);
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (dead[i]) continue;
        auto& a = animals_[i];
        const auto& s = lookup(species_, a.species);
        const auto origin = index(a.position);
        auto candidates = neighbors(origin);
        candidates.push_back(origin);
        auto best = origin;
        double best_score = -std::numeric_limits<double>::infinity();
        for (auto n : candidates) {
            const auto& c = cells_[n];
            if (n != origin && c.barrier >= 1) continue;
            const double local_temperature = base_temperature - 0.0065 * c.elevation + biomes_[c.biome].temperature_offset;
            double score = (1 - a.hydration) * c.water * 3 - (c.fire ? 10 : 0)
                - std::abs(local_temperature - s.preferred_temperature) * 0.02;
            if (n != origin) score -= biomes_[c.biome].movement_cost + c.barrier * 4;
            if (s.preferred_biome != 0 && c.biome == s.preferred_biome) score += 0.3;
            if (s.diet != Diet::carnivore) score += (1 - a.energy) * edible(c,s.browse_mask) * 3;
            score -= s.migration * std::abs(local_temperature - seasonal_target) * 0.1;
            for (auto j : occupants[n]) {
                if (dead[j] || j == i) continue;
                if (animals_[j].species == a.species) score += s.sociability * 0.15;
                score += (1 - a.energy) * 2 * predation(a.species, animals_[j].species);
                score -= 2 * predation(animals_[j].species, a.species);
            }
            const auto& distances = routes[a.species-1];
            if (!distances.empty() && a.energy > 0.3 && a.hydration > 0.3) {
                const auto here = distances[origin], there = distances[n];
                if (there < here) score += 12 * s.migration;
                else if (there > here) score -= 12 * s.migration;
            }
            score += random() * 0.15;
            if (score > best_score) { best = n; best_score = score; }
        }
        if (best != origin) {
            auto& old = occupants[origin];
            old.erase(std::find(old.begin(), old.end(), i));
            occupants[best].push_back(i);
            a.position = position(best);
        }
        auto& c = cells_[best];
        if (c.fire) { a.energy = unit(a.energy - 0.4); }
        const double drink = std::min(c.water, (1 - a.hydration) * 0.25);
        hydrology_.drinking += drink;
        c.water -= drink;
        a.hydration = unit(a.hydration + drink * 3);
        if (s.diet != Diet::herbivore && a.energy < 0.7) {
            for (auto j : occupants[best]) {
                if (j == i || dead[j]) continue;
                const double suitability = predation(a.species, animals_[j].species);
                if (suitability == 0) continue;
                if (random() < s.attack_chance * suitability) {
                    events_.push_back({EventKind::predation, a.id, a.position, animals_[j].id});
                    kill(j);
                    a.energy = unit(a.energy + s.food_gain);
                }
                break;
            }
        }
        if (s.diet != Diet::carnivore && a.energy < 0.9) {
            double budget = 0.15 * (1 - a.energy);
            for (unsigned n = 0; n < stratum_count && budget > 0; ++n) {
                if (!(s.browse_mask & (1u << n))) continue;
                const double eaten = harvest(a.position,static_cast<Stratum>(n),budget);
                budget -= eaten;
                a.energy = unit(a.energy + eaten * s.food_gain * 5);
            }
        }
        if (a.energy == 0) { kill(i); continue; }
        if (a.age >= s.maturity && a.energy > 0.75 && a.hydration > 0.6 &&
            count + births.size() < config_.animal_limit &&
            random() < s.reproduction_chance) {
            bool mate = false;
            for (auto j : occupants[best])
                if (j != i && !dead[j] && animals_[j].species == a.species &&
                    animals_[j].age >= s.maturity && animals_[j].energy > 0.6) { mate = true; break; }
            if (mate) {
                births.emplace_back(a.position, a.species);
                a.energy -= 0.25;
            }
        }
    }
    std::size_t out = 0;
    for (std::size_t i = 0; i < count; ++i)
        if (!dead[i]) animals_[out++] = animals_[i];
    animals_.resize(out);
    for (const auto& b : births)
        if (next_id_ < std::numeric_limits<Id>::max()) spawn(b.first, b.second);
}
} // namespace eco
