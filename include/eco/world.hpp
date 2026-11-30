#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <vector>

namespace eco {

using Id = std::uint64_t;
using Species = std::uint32_t;

struct Position {
    int x = 0;
    int y = 0;
};

struct Config {
    int width = 32;
    int height = 32;
    std::uint64_t seed = 1;
    unsigned days_per_year = 360;
    unsigned animal_limit = 10000;
    double rainfall = 0.035;
    double evaporation = 0.025;
    double fire_chance = 0.0001;
};

struct Weather {
    double rainfall_multiplier = 1;
    double evaporation_multiplier = 1;
    double temperature_offset = 0;
};

struct Biome {
    double temperature_offset = 0;
    double rainfall_multiplier = 1;
    double evaporation_multiplier = 1;
    double fertility = 1;
    double movement_cost = 0;
    double fire_susceptibility = 1;
};

enum class Stratum : unsigned { ground, shrub, understory, canopy };
constexpr unsigned stratum_count = 4;

struct Stand {
    Species species = 0;
    double biomass = 0;
    Species seed_species = 0;
    double seeds = 0;
};

struct PlantSpecies {
    double growth = 0.04;
    double water_need = 0.03;
    double seed_chance = 0.02;
    double max_biomass = 1.0;
    double min_temperature = 0.0;
    double max_temperature = 40.0;
    double competitive_strength = 1.0;
    Stratum stratum = Stratum::ground;
    double shade_tolerance = 1;
    double opacity = 0.5;
    double flammability = 0.55;
    double seed_dormancy = 0;
    double pollinator_dependence = 0;
    double seasonal_growth = 0;
    double root_depth = 0;
};

enum class Diet : unsigned { herbivore, carnivore, omnivore };

struct AnimalSpecies {
    Diet diet = Diet::herbivore;
    double metabolism = 0.035;
    double thirst = 0.04;
    double food_gain = 0.35;
    double reproduction_chance = 0.02;
    double attack_chance = 0.4;
    double preferred_temperature = 20.0;
    unsigned preferred_biome = 0;
    unsigned maturity = 20;
    unsigned lifespan = 400;
    unsigned browse_mask = 1;
    double pollination = 0;
    double sociability = 0;
    double migration = 0;
    double susceptibility = 0;
    double recovery = 0.1;
};

struct Cell {
    double elevation = 0.0;
    double water = 0.5;
    double nutrients = 0.5;
    double litter = 0.0;
    double biomass = 0.0;
    Species plant = 0;
    unsigned fire = 0;
    unsigned biome = 0;
    // Ground biomass and plant retain their original API fields.
    std::array<Stand, 3> upper{};
    Species ground_seed_species = 0;
    double ground_seeds = 0;
    double snow = 0;
    double groundwater = 0;
    double organic = 0;
    double permeability = 0;
    double barrier = 0;
};

struct Animal {
    Id id = 0;
    Species species = 0;
    Position position;
    double energy = 0.8;
    double hydration = 0.8;
    unsigned age = 0;
    double infection = 0;
    double immunity = 0;
};

enum class EventKind { birth, death, predation, ignition, infection, recovery };
struct Event {
    EventKind kind;
    Id subject;
    Position position;
    Id other = 0;
};

struct Statistics {
    std::uint64_t day = 0;
    double biomass = 0;
    double water = 0;
    double nutrients = 0;
    std::vector<unsigned> population;
    unsigned burning = 0;
    double litter = 0;
    std::array<double, stratum_count> layer_biomass{};
    double snow = 0;
    double groundwater = 0;
    double organic = 0;
    unsigned infected = 0;
    double plant_diversity = 0;
};

struct Region {
    Position min;
    Position max; // inclusive
};

struct MigrationRoute {
    Species species;
    Position summer;
    Position winter;
};

struct Hydrology {
    double precipitation = 0;
    double evaporation = 0;
    double overflow = 0;
    double infiltration = 0;
    double plant_uptake = 0;
    double drinking = 0;
    double fire_loss = 0;
};

struct Snapshot {
    std::uint64_t day;
    int width;
    int height;
    std::vector<Cell> cells;
    std::vector<Animal> animals;
    std::vector<Event> events;
};

class World {
public:
    explicit World(Config config = {});
    unsigned add_biome(Biome biome);
    void set_biome(Position position, unsigned biome);
    Species add_plant_species(PlantSpecies species);
    Species add_animal_species(AnimalSpecies species);
    void set_terrain(Position position, double elevation, double water, double nutrients);
    void plant(Position position, Species species, double biomass = 0.1);
    Stand stand(Position position, Stratum layer) const;
    double light(Position position, Stratum layer) const;
    void seed(Position position, Species species, double quantity);
    void set_soil(Position position, double permeability, double groundwater, double organic);
    void set_barrier(Position position, double cost);
    void infect(Id id, double severity);
    void set_migration_route(Species species, Position summer, Position winter);
    bool clear_migration_route(Species species);
    const std::vector<MigrationRoute>& migration_routes() const noexcept { return routes_; }
    const Hydrology& hydrology() const noexcept { return hydrology_; }
    Id spawn(Position position, Species species);
    void ignite(Position position);
    bool extinguish(Position position);
    double harvest(Position position, double amount);
    double harvest(Position position, Stratum layer, double amount);
    bool remove_animal(Id id);
    void set_weather(Weather weather);
    const Weather& weather() const noexcept { return weather_; }
    void set_predation(Species predator, Species prey, double suitability);
    double predation(Species predator, Species prey) const;
    void step();

    const Config& config() const noexcept { return config_; }
    std::uint64_t day() const noexcept { return day_; }
    const Cell& cell(Position position) const;
    const Biome& biome(unsigned id) const;
    const PlantSpecies& plant_species(Species id) const;
    const AnimalSpecies& animal_species(Species id) const;
    const Animal* animal(Id id) const noexcept;
    const std::vector<Animal>& animals() const noexcept { return animals_; }
    const std::vector<Event>& events() const noexcept { return events_; }
    std::vector<Id> nearby(Position center, unsigned radius) const;
    Statistics statistics() const;
    Statistics statistics(Region region) const;
    Snapshot snapshot() const;
    double temperature(Position position) const;
    void save(std::ostream& output) const;
    static World load(std::istream& input);

private:
    Config config_;
    Weather weather_;
    Hydrology hydrology_;
    std::uint64_t day_ = 0;
    std::uint64_t random_;
    Id next_id_ = 1;
    std::vector<Cell> cells_;
    std::vector<Biome> biomes_{Biome{}};
    std::vector<PlantSpecies> plants_;
    std::vector<AnimalSpecies> species_;
    struct FeedingRule { Species predator; Species prey; double suitability; };
    std::vector<FeedingRule> feeding_rules_;
    std::vector<MigrationRoute> routes_;
    std::vector<unsigned> migration_distances(Position target) const;
    std::vector<Animal> animals_;
    std::vector<Event> events_;

    std::size_t index(Position position) const;
    Position position(std::size_t index) const noexcept;
    struct Neighborhood {
        std::array<std::size_t, 5> values{};
        std::size_t count = 0;
        void push_back(std::size_t value) { values[count++] = value; }
        bool empty() const noexcept { return count == 0; }
        std::size_t size() const noexcept { return count; }
        const std::size_t* begin() const noexcept { return values.data(); }
        const std::size_t* end() const noexcept { return values.data() + count; }
        std::size_t operator[](std::size_t i) const noexcept { return values[i]; }
    };
    Neighborhood neighbors(std::size_t index) const;
    double random();
    static Stand read_stand(const Cell& c, unsigned layer) noexcept {
        if (layer == 0) return {c.plant, c.biomass, c.ground_seed_species, c.ground_seeds};
        return c.upper[layer - 1];
    }
    static void write_stand(Cell& c, unsigned layer, Stand s) noexcept {
        if (layer == 0) {
            c.plant = s.species; c.biomass = s.biomass;
            c.ground_seed_species = s.seed_species; c.ground_seeds = s.seeds;
        } else c.upper[layer - 1] = s;
    }
    double layer_light(const Cell& cell, unsigned layer) const;
    double edible(const Cell& cell, unsigned mask) const;
    void update_land();
    void update_animals();
};

} // namespace eco
