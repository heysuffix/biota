#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace eco::streaming { class Atlas; }

namespace eco::landscape {

using Amount = std::uint64_t;
using SpeciesId = std::uint32_t;
constexpr Amount stock_limit = 1'000'000'000;
constexpr std::size_t cell_limit = 65'536;
constexpr std::size_t extended_cell_limit = 16'777'216;
constexpr std::size_t species_limit = 64;
constexpr std::size_t cohort_limit = 32;
constexpr unsigned scale = 1000;

struct Coord {
    std::int32_t x = 0, y = 0;
    friend bool operator<(Coord a, Coord b) noexcept {
        return a.y < b.y || (a.y == b.y && a.x < b.x);
    }
    friend bool operator==(Coord a, Coord b) noexcept { return a.x == b.x && a.y == b.y; }
};

struct Config {
    std::uint64_t seed = 1;
    unsigned year_days = 360;
    int mean_temperature = 180; // tenths of a degree Celsius
    int seasonal_amplitude = 120;
    Amount rain = 300, evaporation = 100;
    unsigned ignition = 1, spread = 600;
};

struct Weather {
    unsigned rain_factor = 1000;
    int temperature_offset = 0, wind_x = 0, wind_y = 0;
};
struct WeatherRegion {
    unsigned id = 0;
    Coord min, max;
    std::uint64_t first_day = 0, last_day = 0;
    Weather forcing;
    int drift_x = 0, drift_y = 0; // thousandths of a cell per day
};

struct Species {
    SpeciesId id = 0;
    unsigned layer = 0;
    Amount capacity = 10000, growth = 100;
    unsigned opacity = 500, shade_tolerance = 100;
    unsigned water_cost = 500, nitrogen_cost = 100;
    int min_temperature = 0, max_temperature = 400;
    unsigned seasonal = 200, senescence = 5, maturity = 30, lifespan = 3600;
    unsigned seed_rate = 20, dispersal = 500, seed_decay = 5;
    Amount establishment = 20;
    unsigned flammability = 600, susceptibility = 500, recovery = 50;
    int pioneer_affinity = 0;
    unsigned acclimation_limit = 0, acclimation_rate = 0;
};

struct Cohort {
    SpeciesId species = 0;
    Amount carbon = 0, nitrogen = 0;
    unsigned age = 0, infection = 0;
    int thermal_offset = 0;
};

struct SeedBank {
    SpeciesId species = 0;
    Amount carbon = 0, nitrogen = 0;
};

struct Cell {
    int elevation = 0, temperature_offset = 0;
    unsigned rain_factor = 1000, permeability = 300;
    Amount surface_capacity = 10000, groundwater_capacity = 20000;
    Amount surface = 0, groundwater = 0, snow = 0;
    Amount mineral_n = 0, litter_c = 0, litter_n = 0;
    unsigned fire = 0;
    std::uint64_t last_burn = 0;
    unsigned fire_count = 0;
    std::vector<Cohort> cohorts;
    std::vector<SeedBank> seeds;
};

struct Totals { Amount water = 0, carbon = 0, nitrogen = 0; };
struct Flux {
    Amount precipitation = 0, evaporation = 0, transpiration = 0, overflow = 0, fire_water = 0;
    Amount assimilation = 0, respiration = 0, combustion = 0, nitrogen_emission = 0;
};

struct Command {
    enum class Kind : unsigned { water, nutrients, plant, seed, harvest, ignite, extinguish, inoculate };
    Kind kind;
    Coord position;
    SpeciesId species = 0;
    Amount carbon = 0, nitrogen = 0; // water/nutrients/harvest/inoculate use carbon as quantity
};

// A keyed stream is independent of traversal order and other random draws.
std::uint64_t random_key(std::uint64_t seed, std::uint64_t tick, Coord p,
                         SpeciesId species, unsigned purpose) noexcept;

class Landscape {
public:
    explicit Landscape(Config config = {});
    Landscape(Config config, std::uint64_t initial_day);
    Landscape(Config config, std::uint64_t initial_day, std::size_t capacity);
    const Config& config() const noexcept { return config_; }
    std::uint64_t day() const noexcept { return day_; }
    const std::map<Coord, Cell>& cells() const noexcept { return cells_; }
    const std::map<SpeciesId, Species>& species() const noexcept { return species_; }
    const Cell& cell(Coord position) const;
    const Flux& flux() const noexcept { return flux_; }
    Totals totals() const noexcept;
    void register_species(Species species);
    void schedule_weather(WeatherRegion region);
    Weather weather(Coord position,std::uint64_t day) const noexcept;
    const std::map<unsigned,WeatherRegion>& weather_regions() const noexcept { return weather_; }
    void insert(Coord position, Cell cell);
    void apply(const std::vector<Command>& commands);
    void replace_cells(std::vector<std::pair<Coord,Cell>> cells);
    void step(unsigned workers = 1);
    int temperature(Coord position) const;
    Amount precipitation(Coord position, std::uint64_t day) const;
    std::string save() const;
    static Landscape load(const std::string& checkpoint);
    static Landscape load(const std::string& checkpoint, std::size_t capacity);
    std::uint64_t digest() const;
private:
    Config config_;
    std::uint64_t day_ = 0;
    std::size_t capacity_ = cell_limit;
    std::map<Coord, Cell> cells_;
    std::map<SpeciesId, Species> species_;
    Flux flux_{};
    std::map<unsigned,WeatherRegion> weather_;
    void validate_cell(const Cell& cell) const;
    friend class eco::streaming::Atlas;
    Flux advance_partitions(std::vector<std::map<Coord,Cell>>& partitions,unsigned workers,
                            std::size_t core = static_cast<std::size_t>(-1)) const;
};

} // namespace eco::landscape
