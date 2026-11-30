#include "detail.hpp"
#include <iomanip>
#include <istream>
#include <limits>
#include <locale>
#include <ostream>
#include <sstream>
#include <string>
#include <type_traits>

namespace eco {
using namespace detail;

void World::save(std::ostream& output) const {
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s << std::setprecision(std::numeric_limits<double>::max_digits10);
    const auto& c = config_;
    s << "ECO 5\n" << c.width << ' ' << c.height << ' ' << c.seed << ' ' << c.days_per_year
      << ' ' << c.animal_limit << ' ' << c.rainfall << ' ' << c.evaporation << ' ' << c.fire_chance << '\n';
    s << day_ << ' ' << random_ << ' ' << next_id_ << '\n';
    s << weather_.rainfall_multiplier << ' ' << weather_.evaporation_multiplier << ' ' << weather_.temperature_offset << '\n';
    s << biomes_.size() - 1 << '\n';
    for (std::size_t i = 1; i < biomes_.size(); ++i) {
        const auto& b = biomes_[i];
        s << b.temperature_offset << ' ' << b.rainfall_multiplier << ' ' << b.evaporation_multiplier
          << ' ' << b.fertility << ' ' << b.movement_cost << ' ' << b.fire_susceptibility << '\n';
    }
    s << plants_.size() << '\n';
    for (const auto& p : plants_)
        s << p.growth << ' ' << p.water_need << ' ' << p.seed_chance << ' ' << p.max_biomass << ' '
          << p.min_temperature << ' ' << p.max_temperature << ' ' << p.competitive_strength << ' ' << static_cast<unsigned>(p.stratum) << ' ' << p.shade_tolerance
          << ' ' << p.opacity << ' ' << p.flammability << ' ' << p.seed_dormancy << ' '
          << p.pollinator_dependence << ' ' << p.seasonal_growth << ' ' << p.root_depth << '\n';
    s << species_.size() << '\n';
    for (const auto& a : species_)
        s << static_cast<unsigned>(a.diet) << ' ' << a.metabolism << ' ' << a.thirst << ' ' << a.food_gain << ' '
          << a.reproduction_chance << ' ' << a.attack_chance << ' ' << a.preferred_temperature << ' '
          << a.preferred_biome << ' ' << a.maturity << ' ' << a.lifespan << ' ' << a.browse_mask << ' ' << a.pollination << ' ' << a.sociability << ' '
          << a.migration << ' ' << a.susceptibility << ' ' << a.recovery << '\n';
    s << feeding_rules_.size() << '\n';
    for (const auto& r : feeding_rules_) s << r.predator << ' ' << r.prey << ' ' << r.suitability << '\n';
    for (const auto& p : cells_) {
        s << p.elevation << ' ' << p.water << ' ' << p.nutrients << ' ' << p.litter << ' '
          << p.biomass << ' ' << p.plant << ' ' << p.fire << ' ' << p.biome << ' ' << p.ground_seed_species << ' ' << p.ground_seeds << ' '
          << p.snow << ' ' << p.groundwater << ' ' << p.organic << ' ' << p.permeability << ' ' << p.barrier;
        for (const auto& stand : p.upper)
            s << ' ' << stand.species << ' ' << stand.biomass << ' ' << stand.seed_species << ' ' << stand.seeds;
        s << '\n';
    }
    s << animals_.size() << '\n';
    for (const auto& a : animals_)
        s << a.id << ' ' << a.species << ' ' << a.position.x << ' ' << a.position.y << ' '
          << a.energy << ' ' << a.hydration << ' ' << a.age << ' ' << a.infection << ' ' << a.immunity << '\n';
    s << routes_.size() << '\n';
    for (const auto& route : routes_)
        s << route.species << ' ' << route.summer.x << ' ' << route.summer.y << ' '
          << route.winter.x << ' ' << route.winter.y << '\n';
    s << "END\n";
    const auto data = s.str();
    output.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!output) throw std::runtime_error("could not write world");
}
World World::load(std::istream& input) {
    // Parse using a private stream facade so the caller's formatting is unchanged.
    std::istream s(input.rdbuf());
    s.imbue(std::locale::classic());
    auto read_one = [&](auto& value) {
        using T = std::decay_t<decltype(value)>;
        s >> std::ws;
        if constexpr (std::is_unsigned_v<T>)
            require(s.peek() != '-', "negative unsigned save field");
        if constexpr (std::is_same_v<T, std::string>) s.width(16);
        require(static_cast<bool>(s >> value), "truncated or invalid save");
    };
    auto read = [&](auto&... values) { (read_one(values), ...); };
    std::string magic;
    unsigned version;
    read(magic, version);
    require(magic == "ECO" && (version == 3 || version == 4 || version == 5), "unsupported save version");
    Config c;
    read(c.width, c.height, c.seed, c.days_per_year, c.animal_limit, c.rainfall, c.evaporation, c.fire_chance);
    World w(c);
    read(w.day_, w.random_, w.next_id_);
    require(w.next_id_ != 0, "invalid next animal ID");
    Weather weather;
    read(weather.rainfall_multiplier, weather.evaporation_multiplier, weather.temperature_offset);
    w.set_weather(weather);
    unsigned count;
    read(count);
    require(count < species_limit, "biome limit");
    for (unsigned i = 0; i < count; ++i) {
        Biome b;
        read(b.temperature_offset, b.rainfall_multiplier, b.evaporation_multiplier,
            b.fertility, b.movement_cost, b.fire_susceptibility);
        w.add_biome(b);
    }
    read(count);
    require(count <= species_limit, "plant species limit");
    for (unsigned i = 0; i < count; ++i) {
        PlantSpecies p;
        read(p.growth, p.water_need, p.seed_chance, p.max_biomass, p.min_temperature, p.max_temperature, p.competitive_strength);
        if (version >= 4) {
            unsigned layer;
            read(layer, p.shade_tolerance, p.opacity, p.flammability, p.seed_dormancy,
                p.pollinator_dependence, p.seasonal_growth, p.root_depth);
            require(layer < stratum_count, "invalid stratum");
            p.stratum = static_cast<Stratum>(layer);
        }
        w.add_plant_species(p);
    }
    read(count);
    require(count <= species_limit, "animal species limit");
    for (unsigned i = 0; i < count; ++i) {
        AnimalSpecies a;
        unsigned diet;
        read(diet, a.metabolism, a.thirst, a.food_gain, a.reproduction_chance, a.attack_chance,
            a.preferred_temperature, a.preferred_biome, a.maturity, a.lifespan);
        require(diet <= 2, "invalid diet");
        a.diet = static_cast<Diet>(diet);
        if (version >= 4) read(a.browse_mask, a.pollination, a.sociability, a.migration, a.susceptibility, a.recovery);
        w.add_animal_species(a);
    }
    read(count);
    require(count <= 65536, "feeding rule limit");
    for (unsigned i = 0; i < count; ++i) {
        Species predator, prey;
        double suitability;
        read(predator, prey, suitability);
        w.set_predation(predator, prey, suitability);
        require(w.feeding_rules_.size() == i + 1, "duplicate feeding rule");
    }
    for (auto& p : w.cells_) {
        read(p.elevation, p.water, p.nutrients, p.litter, p.biomass, p.plant, p.fire, p.biome);
        require(range(p.elevation, -1000, 10000) && range(p.water, 0, 1) &&
            range(p.nutrients, 0, 1) && range(p.litter, 0, 1) && p.fire <= 3 && p.biome < w.biomes_.size(), "invalid cell");
        if (version >= 4) {
            read(p.ground_seed_species, p.ground_seeds, p.snow, p.groundwater, p.organic, p.permeability, p.barrier);
            for (auto& stand : p.upper) read(stand.species, stand.biomass, stand.seed_species, stand.seeds);
        }
        require(range(p.snow,0,1) && range(p.groundwater,0,1) && range(p.organic,0,1) &&
            range(p.permeability,0,1) && range(p.barrier,0,1), "invalid soil state");
        for (unsigned n = 0; n < stratum_count; ++n) {
            const auto s = w.read_stand(p,n);
            require(s.species ? static_cast<unsigned>(lookup(w.plants_,s.species).stratum) == n &&
                range(s.biomass,0.000001,lookup(w.plants_,s.species).max_biomass) : s.biomass == 0, "invalid plant state");
            require(s.seed_species ? static_cast<unsigned>(lookup(w.plants_,s.seed_species).stratum) == n &&
                s.seeds > 0 && range(s.seeds,0,1) : s.seeds == 0, "invalid seed bank");
        }
    }
    read(count);
    require(count <= c.animal_limit, "animal capacity exhausted");
    Id last = 0;
    for (unsigned i = 0; i < count; ++i) {
        Animal a;
        read(a.id, a.species, a.position.x, a.position.y, a.energy, a.hydration, a.age);
        if (version >= 4) read(a.infection,a.immunity);
        require(range(a.infection,0,1) && range(a.immunity,0,1), "invalid health");
        const auto& sp = lookup(w.species_, a.species);
        w.index(a.position);
        require(a.id > last && a.id < w.next_id_ && a.energy > 0 && range(a.energy, 0, 1) &&
            a.hydration > 0 && range(a.hydration, 0, 1) && a.age < sp.lifespan, "invalid animal state");
        last = a.id;
        w.animals_.push_back(a);
    }
    if (version >= 5) {
        read(count);
        require(count <= 32,"migration route limit");
        for (unsigned i=0;i<count;++i) {
            MigrationRoute route{};
            read(route.species,route.summer.x,route.summer.y,route.winter.x,route.winter.y);
            w.set_migration_route(route.species,route.summer,route.winter);
            require(w.routes_.size()==i+1,"duplicate migration route");
        }
    }
    read(magic);
    require(magic == "END", "missing save terminator");
    s >> std::ws;
    require(s.eof(), "trailing save data");
    return w;
}

} // namespace eco
