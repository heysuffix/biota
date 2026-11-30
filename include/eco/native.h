#ifndef ECO_NATIVE_H
#define ECO_NATIVE_H

#include <stdint.h>
#if defined(_WIN32)
# if defined(ECO_NATIVE_BUILD)
#  define ECO_API __declspec(dllexport)
# else
#  define ECO_API __declspec(dllimport)
# endif
#else
# define ECO_API __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif

typedef struct eco_world eco_world;
enum { ECO_OK = 0, ECO_INVALID = 1, ECO_FAILURE = 2, ECO_NOT_FOUND = 3 };
enum { ECO_GROUND = 0, ECO_SHRUB = 1, ECO_UNDERSTORY = 2, ECO_CANOPY = 3 };
enum { ECO_HERBIVORE = 0, ECO_CARNIVORE = 1, ECO_OMNIVORE = 2 };

typedef struct eco_config_desc {
    int32_t width, height;
    uint64_t seed;
    uint32_t days_per_year, animal_limit;
    double rainfall, evaporation, fire_chance;
} eco_config_desc;

typedef struct eco_biome_desc {
    double temperature_offset, rainfall_multiplier, evaporation_multiplier;
    double fertility, movement_cost, fire_susceptibility;
} eco_biome_desc;

typedef struct eco_hydrology_view {
    double precipitation, evaporation, overflow, infiltration, plant_uptake, drinking, fire_loss;
} eco_hydrology_view;

typedef struct eco_stand_view {
    uint32_t species, seed_species;
    double biomass, seeds, light;
} eco_stand_view;

typedef struct eco_region_view {
    uint64_t day;
    double layer_biomass[4];
    double water, nutrients, litter, snow, groundwater, organic, plant_diversity;
    uint32_t burning, infected, animals;
} eco_region_view;

typedef struct eco_cell_view {
    double elevation, water, nutrients, snow, groundwater, organic;
    double biomass[4];
    uint32_t species[4];
    uint32_t fire, biome;
} eco_cell_view;

typedef struct eco_animal_view {
    uint64_t id;
    uint32_t species;
    int32_t x, y;
    uint32_t age;
    double energy, hydration, infection, immunity;
} eco_animal_view;

typedef struct eco_plant_desc {
    double growth, water_need, seed_chance, max_biomass;
    double min_temperature, max_temperature, competitive_strength;
    double shade_tolerance, opacity, flammability, seed_dormancy;
    double pollinator_dependence, seasonal_growth, root_depth;
    uint32_t stratum;
} eco_plant_desc;

typedef struct eco_animal_desc {
    double metabolism, thirst, food_gain, reproduction_chance, attack_chance, preferred_temperature;
    double pollination, sociability, migration, susceptibility, recovery;
    uint32_t diet, preferred_biome, maturity, lifespan, browse_mask;
} eco_animal_desc;

typedef struct eco_event_view {
    uint64_t subject, other;
    int32_t x, y;
    uint32_t kind;
} eco_event_view;

/* Error text is thread-local, valid until the next native call on that thread.
   Each world must be accessed from a single owning thread or externally locked. */
ECO_API uint32_t eco_abi_version(void);
ECO_API uint32_t eco_api_revision(void);
ECO_API const char* eco_error(void);
ECO_API int32_t eco_create(int32_t width, int32_t height, uint64_t seed, eco_world** out);
ECO_API int32_t eco_default_config(eco_config_desc* out);
ECO_API int32_t eco_create_config(const eco_config_desc*, eco_world** out);
ECO_API void eco_destroy(eco_world* world);
ECO_API int32_t eco_default_plant(eco_plant_desc* out);
ECO_API int32_t eco_default_animal(eco_animal_desc* out);
ECO_API int32_t eco_add_plant(eco_world*, const eco_plant_desc*, uint32_t* out);
ECO_API int32_t eco_add_animal(eco_world*, const eco_animal_desc*, uint32_t* out);
ECO_API int32_t eco_default_biome(eco_biome_desc* out);
ECO_API int32_t eco_add_biome(eco_world*, const eco_biome_desc*, uint32_t* out);
ECO_API int32_t eco_set_biome(eco_world*, int32_t x, int32_t y, uint32_t biome);
ECO_API int32_t eco_set_predation(eco_world*, uint32_t predator, uint32_t prey, double suitability);
ECO_API int32_t eco_set_migration_route(eco_world*, uint32_t species, int32_t summer_x, int32_t summer_y, int32_t winter_x, int32_t winter_y);
ECO_API int32_t eco_clear_migration_route(eco_world*, uint32_t species);
ECO_API int32_t eco_set_barrier(eco_world*, int32_t x, int32_t y, double cost);
ECO_API int32_t eco_seed_at(eco_world*, int32_t x, int32_t y, uint32_t species, double quantity);
ECO_API int32_t eco_infect(eco_world*, uint64_t id, double severity);
ECO_API int32_t eco_harvest(eco_world*, int32_t x, int32_t y, uint32_t stratum, double amount, double* out);
ECO_API int32_t eco_remove(eco_world*, uint64_t id);
ECO_API int32_t eco_extinguish(eco_world*, int32_t x, int32_t y);
ECO_API int32_t eco_read_hydrology(eco_world*, eco_hydrology_view* out);
ECO_API int32_t eco_terrain(eco_world*, int32_t x, int32_t y, double elevation, double water, double nutrients);
ECO_API int32_t eco_soil(eco_world*, int32_t x, int32_t y, double permeability, double groundwater, double organic);
ECO_API int32_t eco_plant_at(eco_world*, int32_t x, int32_t y, uint32_t species, double biomass);
ECO_API int32_t eco_spawn(eco_world*, int32_t x, int32_t y, uint32_t species, uint64_t* out);
ECO_API int32_t eco_weather(eco_world*, double rain, double evaporation, double temperature);
ECO_API int32_t eco_ignite(eco_world*, int32_t x, int32_t y);
ECO_API int32_t eco_step(eco_world*, uint32_t days);
ECO_API int32_t eco_dimensions(eco_world*, int32_t* width, int32_t* height, uint64_t* day);
ECO_API int32_t eco_read_cell(eco_world*, int32_t x, int32_t y, eco_cell_view* out);
/* Copies a row-major rectangle. No output is written if the rectangle or capacity is invalid. */
ECO_API int32_t eco_read_cells(eco_world*, int32_t x, int32_t y, int32_t width, int32_t height,
    eco_cell_view* out, uint64_t capacity);
ECO_API int32_t eco_read_stand(eco_world*, int32_t x, int32_t y, uint32_t layer, eco_stand_view* out);
/* Region bounds are inclusive; the population query takes a registered animal species ID. */
ECO_API int32_t eco_read_region(eco_world*, int32_t min_x, int32_t min_y, int32_t max_x, int32_t max_y, eco_region_view* out);
ECO_API int32_t eco_read_population(eco_world*, int32_t min_x, int32_t min_y, int32_t max_x, int32_t max_y, uint32_t species, uint32_t* out);
ECO_API int32_t eco_animal_count(eco_world*, uint32_t* out);
ECO_API int32_t eco_read_animal(eco_world*, uint32_t index, eco_animal_view* out);
ECO_API int32_t eco_event_count(eco_world*, uint32_t* out);
ECO_API int32_t eco_read_event(eco_world*, uint32_t index, eco_event_view* out);
/* Save bytes are UTF-8 text, without a terminating NUL. Query size using a null buffer.
   If capacity is too small, returns ECO_INVALID and writes the required size. */
ECO_API int32_t eco_save(eco_world*, char* buffer, uint64_t capacity, uint64_t* size);
ECO_API int32_t eco_load(const char* buffer, uint64_t size, eco_world** out);

#ifdef __cplusplus
}
#endif
#endif
