#include "detail.hpp"
#include <limits>
#include <utility>

namespace eco {
using namespace detail;

World::World(Config config) : config_(config), random_(config.seed) {
    validate(config_);
    cells_.resize(static_cast<std::size_t>(config_.width) * config_.height);
}
std::size_t World::index(Position p) const {
    if (p.x < 0 || p.y < 0 || p.x >= config_.width || p.y >= config_.height)
        throw std::out_of_range("position outside world");
    return static_cast<std::size_t>(p.y) * config_.width + p.x;
}
Position World::position(std::size_t i) const noexcept {
    return {static_cast<int>(i % config_.width), static_cast<int>(i / config_.width)};
}
World::Neighborhood World::neighbors(std::size_t i) const {
    const auto p = position(i);
    Neighborhood result;
    if (p.x > 0) result.push_back(i - 1);
    if (p.x + 1 < config_.width) result.push_back(i + 1);
    if (p.y > 0) result.push_back(i - config_.width);
    if (p.y + 1 < config_.height) result.push_back(i + config_.width);
    return result;
}
double World::random() {
    auto z = (random_ += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return static_cast<double>((z ^ (z >> 31)) >> 11) * 0x1.0p-53;
}
unsigned World::add_biome(Biome b) {
    validate(b);
    require(biomes_.size() < species_limit, "biome limit");
    biomes_.push_back(b);
    return static_cast<unsigned>(biomes_.size() - 1);
}
void World::set_biome(Position p, unsigned biome) {
    require(biome < biomes_.size(), "unknown biome");
    cells_[index(p)].biome = biome;
}
Species World::add_plant_species(PlantSpecies p) {
    validate(p);
    require(plants_.size() < species_limit, "plant species limit");
    plants_.push_back(p);
    return static_cast<Species>(plants_.size());
}
Species World::add_animal_species(AnimalSpecies a) {
    validate(a);
    require(a.preferred_biome < biomes_.size(), "unknown preferred biome");
    require(species_.size() < species_limit, "animal species limit");
    species_.push_back(a);
    return static_cast<Species>(species_.size());
}
void World::set_terrain(Position p, double elevation, double water, double nutrients) {
    require(range(elevation, -1000, 10000) && range(water, 0, 1) &&
        range(nutrients, 0, 1), "invalid terrain");
    auto& c = cells_[index(p)];
    c.elevation = elevation;
    c.water = water;
    c.nutrients = nutrients;
}
Stand World::stand(Position p, Stratum layer) const {
    const auto n = static_cast<unsigned>(layer);
    require(n < stratum_count, "invalid vegetation layer");
    return read_stand(cell(p), n);
}
double World::layer_light(const Cell& c, unsigned layer) const {
    double light = 1;
    for (unsigned n = layer + 1; n < stratum_count; ++n) {
        const auto s = read_stand(c, n);
        if (s.species) light *= 1 - s.biomass * lookup(plants_, s.species).opacity;
    }
    return light;
}
double World::light(Position p, Stratum layer) const {
    const auto n = static_cast<unsigned>(layer);
    require(n < stratum_count, "invalid vegetation layer");
    return layer_light(cell(p), n);
}
double World::edible(const Cell& c, unsigned mask) const {
    double total = 0;
    for (unsigned n = 0; n < stratum_count; ++n)
        if (mask & (1u << n)) total += read_stand(c, n).biomass;
    return total;
}
void World::plant(Position p, Species id, double biomass) {
    const auto& s = lookup(plants_, id);
    require(range(biomass, 0.000001, s.max_biomass), "invalid biomass");
    auto& c = cells_[index(p)];
    const auto layer = static_cast<unsigned>(s.stratum);
    auto stand = read_stand(c, layer);
    require(stand.species == 0 || stand.species == id, "layer occupied by another plant");
    stand.species = id; stand.biomass = biomass;
    write_stand(c, layer, stand);
}
void World::seed(Position p, Species id, double quantity) {
    const auto& s = lookup(plants_, id);
    require(range(quantity, 0, 1), "invalid seed quantity");
    auto& c = cells_[index(p)];
    const auto layer = static_cast<unsigned>(s.stratum);
    auto stand = read_stand(c, layer);
    if (quantity == 0) return;
    if (stand.seed_species == id) stand.seeds = unit(stand.seeds + quantity);
    else if (quantity > stand.seeds) { stand.seed_species = id; stand.seeds = quantity; }
    write_stand(c, layer, stand);
}
void World::set_soil(Position p, double permeability, double groundwater, double organic) {
    require(range(permeability, 0, 1) && range(groundwater, 0, 1) && range(organic, 0, 1), "invalid soil");
    auto& c = cells_[index(p)];
    c.permeability = permeability; c.groundwater = groundwater; c.organic = organic;
}
void World::set_barrier(Position p, double cost) {
    require(range(cost, 0, 1), "invalid barrier");
    cells_[index(p)].barrier = cost;
}
void World::infect(Id id, double severity) {
    require(range(severity, 0, 1), "invalid infection");
    auto it = std::lower_bound(animals_.begin(), animals_.end(), id,
        [](const Animal& a, Id value) { return a.id < value; });
    require(it != animals_.end() && it->id == id, "unknown animal");
    if (severity > 0 && it->infection == 0) events_.push_back({EventKind::infection, id, it->position});
    it->infection = severity;
}
Id World::spawn(Position p, Species id) {
    lookup(species_, id);
    index(p);
    require(animals_.size() < config_.animal_limit &&
        next_id_ < std::numeric_limits<Id>::max(), "animal capacity exhausted");
    const auto new_id = next_id_;
    animals_.push_back({new_id, id, p, 0.8, 0.8, 0});
    ++next_id_;
    events_.push_back({EventKind::birth, new_id, p});
    return new_id;
}
void World::ignite(Position p) {
    auto& c = cells_[index(p)];
    if (c.fire == 0 && edible(c, 15) > 0.05) {
        c.fire = 3;
        events_.push_back({EventKind::ignition, 0, p});
    }
}
bool World::extinguish(Position p) {
    auto& c = cells_[index(p)];
    if (!c.fire) return false;
    c.fire = 0;
    return true;
}
double World::harvest(Position p, double amount) {
    return harvest(p, Stratum::ground, amount);
}
double World::harvest(Position p, Stratum layer, double amount) {
    const auto n = static_cast<unsigned>(layer);
    require(n < stratum_count && range(amount, 0, 1), "invalid harvest");
    auto& c = cells_[index(p)];
    auto s = read_stand(c, n);
    const auto taken = std::min(amount, s.biomass);
    s.biomass -= taken;
    if (s.biomass < 0.000001) {
        c.litter = unit(c.litter + s.biomass); s.biomass = 0; s.species = 0;
    }
    write_stand(c, n, s);
    return taken;
}
bool World::remove_animal(Id id) {
    const auto it = std::lower_bound(animals_.begin(), animals_.end(), id,
        [](const Animal& animal, Id value) { return animal.id < value; });
    if (it == animals_.end() || it->id != id) return false;
    events_.push_back({EventKind::death, id, it->position});
    auto& c = cells_[index(it->position)];
    c.litter = unit(c.litter + 0.15);
    animals_.erase(it);
    return true;
}
void World::set_migration_route(Species species, Position summer, Position winter) {
    lookup(species_,species);
    index(summer); index(winter);
    const auto it = std::lower_bound(routes_.begin(),routes_.end(),species,
        [](const MigrationRoute& route, Species id) { return route.species < id; });
    if (it != routes_.end() && it->species == species) { *it = {species,summer,winter}; return; }
    require(routes_.size() < 32,"migration route limit");
    routes_.insert(it,{species,summer,winter});
}
bool World::clear_migration_route(Species species) {
    const auto it = std::lower_bound(routes_.begin(),routes_.end(),species,
        [](const MigrationRoute& route, Species id) { return route.species < id; });
    if (it == routes_.end() || it->species != species) return false;
    routes_.erase(it); return true;
}
std::vector<unsigned> World::migration_distances(Position target) const {
    constexpr auto unreachable = std::numeric_limits<unsigned>::max();
    std::vector<unsigned> distances(cells_.size(),unreachable);
    const auto destination = index(target);
    if (cells_[destination].barrier >= 1 || cells_[destination].fire) return distances;
    std::vector<std::size_t> queue;
    queue.reserve(cells_.size()); queue.push_back(destination); distances[destination]=0;
    for (std::size_t head=0;head<queue.size();++head) {
        const auto current=queue[head];
        for (auto n:neighbors(current)) {
            if (distances[n]!=unreachable || cells_[n].barrier>=1 || cells_[n].fire) continue;
            distances[n]=distances[current]+1; queue.push_back(n);
        }
    }
    return distances;
}
void World::set_weather(Weather weather) {
    validate(weather);
    weather_ = weather;
}
void World::set_predation(Species predator, Species prey, double suitability) {
    const auto& hunter = lookup(species_, predator);
    lookup(species_, prey);
    require(hunter.diet != Diet::herbivore && range(suitability, 0, 1), "invalid feeding rule");
    const auto key = std::make_pair(predator, prey);
    auto it = std::lower_bound(feeding_rules_.begin(), feeding_rules_.end(), key,
        [](const FeedingRule& rule, const auto& value) {
            return std::make_pair(rule.predator, rule.prey) < value;
        });
    if (it != feeding_rules_.end() && it->predator == predator && it->prey == prey) {
        it->suitability = suitability;
        return;
    }
    require(feeding_rules_.size() < 65536, "feeding rule limit");
    feeding_rules_.insert(it, {predator, prey, suitability});
}
double World::predation(Species predator, Species prey) const {
    const auto& hunter = lookup(species_, predator);
    const auto& victim = lookup(species_, prey);
    if (hunter.diet == Diet::herbivore) return 0;
    const auto key = std::make_pair(predator, prey);
    const auto it = std::lower_bound(feeding_rules_.begin(), feeding_rules_.end(), key,
        [](const FeedingRule& rule, const auto& value) {
            return std::make_pair(rule.predator, rule.prey) < value;
        });
    if (it != feeding_rules_.end() && it->predator == predator && it->prey == prey)
        return it->suitability;
    return predator != prey && victim.diet != Diet::carnivore ? 1.0 : 0.0;
}
const Cell& World::cell(Position p) const { return cells_[index(p)]; }
const Biome& World::biome(unsigned id) const {
    require(id < biomes_.size(), "unknown biome");
    return biomes_[id];
}
const PlantSpecies& World::plant_species(Species id) const { return lookup(plants_, id); }
const AnimalSpecies& World::animal_species(Species id) const { return lookup(species_, id); }
const Animal* World::animal(Id id) const noexcept {
    const auto it = std::lower_bound(animals_.begin(), animals_.end(), id,
        [](const Animal& a, Id value) { return a.id < value; });
    return it != animals_.end() && it->id == id ? &*it : nullptr;
}
double World::temperature(Position p) const {
    const double phase = static_cast<double>(day_ % config_.days_per_year) / config_.days_per_year;
    return 18.0 + 12.0 * std::sin(2 * pi * phase) - 0.0065 * cell(p).elevation + biomes_[cell(p).biome].temperature_offset + weather_.temperature_offset;
}
void World::step() {
    if (day_ == std::numeric_limits<std::uint64_t>::max())
        throw std::overflow_error("simulation clock exhausted");
    events_.clear();
    ++day_;
    update_land();
    update_animals();
}
std::vector<Id> World::nearby(Position p, unsigned radius) const {
    index(p);
    std::vector<Id> result;
    for (const auto& a : animals_) {
        const auto distance = static_cast<unsigned>(std::abs(a.position.x - p.x) + std::abs(a.position.y - p.y));
        if (distance <= radius) result.push_back(a.id);
    }
    return result;
}
Statistics World::statistics() const {
    return statistics({{0,0}, {config_.width - 1, config_.height - 1}});
}
Statistics World::statistics(Region region) const {
    index(region.min); index(region.max);
    require(region.min.x <= region.max.x && region.min.y <= region.max.y, "invalid region");
    Statistics result;
    result.day = day_;
    result.population.resize(species_.size());
    std::vector<double> mass(plants_.size());
    for (int y = region.min.y; y <= region.max.y; ++y)
        for (int x = region.min.x; x <= region.max.x; ++x) {
            const auto& c = cell({x,y});
            for (unsigned n = 0; n < stratum_count; ++n) {
                const auto s = read_stand(c,n);
                result.layer_biomass[n] += s.biomass;
                result.biomass += s.biomass;
                if (s.species) mass[s.species - 1] += s.biomass;
            }
            result.water += c.water; result.nutrients += c.nutrients; result.litter += c.litter;
            result.snow += c.snow; result.groundwater += c.groundwater; result.organic += c.organic;
            if (c.fire) ++result.burning;
        }
    for (const auto& a : animals_) {
        if (a.position.x < region.min.x || a.position.x > region.max.x ||
            a.position.y < region.min.y || a.position.y > region.max.y) continue;
        ++result.population[a.species - 1];
        if (a.infection > 0) ++result.infected;
    }
    if (result.biomass > 0)
        for (double m : mass) if (m > 0) {
            const auto share = m / result.biomass;
            result.plant_diversity -= share * std::log(share);
        }
    return result;
}
Snapshot World::snapshot() const {
    return {day_, config_.width, config_.height, cells_, animals_, events_};
}
} // namespace eco
