#ifndef ECO_LAND_NATIVE_H
#define ECO_LAND_NATIVE_H
#include <eco/native.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct eco_land eco_land;
enum { ECO_LAND_STALE=4, ECO_LAND_BUFFER=5 };
enum { ECO_LAND_WATER=0, ECO_LAND_NUTRIENTS=1, ECO_LAND_PLANT=2, ECO_LAND_SEED=3,
       ECO_LAND_HARVEST=4, ECO_LAND_IGNITE=5, ECO_LAND_EXTINGUISH=6, ECO_LAND_INOCULATE=7 };
typedef struct eco_land_config {
    uint64_t seed, rain, evaporation;
    uint32_t year_days, ignition, spread;
    int32_t mean_temperature, seasonal_amplitude;
} eco_land_config;
typedef struct eco_land_species {
    uint32_t id, layer;
    uint64_t capacity, growth, establishment;
    uint32_t opacity, shade_tolerance, water_cost, nitrogen_cost;
    int32_t min_temperature, max_temperature;
    uint32_t seasonal, senescence, maturity, lifespan, seed_rate, dispersal, seed_decay;
    uint32_t flammability, susceptibility, recovery;
    int32_t pioneer_affinity;
    uint32_t acclimation_limit, acclimation_rate;
} eco_land_species;
typedef struct eco_land_cell {
    int32_t x,y,elevation,temperature_offset;
    uint32_t rain_factor,permeability,fire,fire_count;
    uint64_t surface_capacity,groundwater_capacity,surface,groundwater,snow,mineral_n,litter_c,litter_n,last_burn;
    uint32_t cohort_count,seed_count;
} eco_land_cell;
typedef struct eco_land_cohort {
    uint32_t species,age,infection;
    int32_t thermal_offset;
    uint64_t carbon,nitrogen;
} eco_land_cohort;
typedef struct eco_land_command {
    uint32_t kind;
    int32_t x,y;
    uint32_t species;
    uint64_t carbon,nitrogen;
} eco_land_command;
typedef struct eco_land_info {
    uint64_t revision,day,cell_count,water,carbon,nitrogen;
} eco_land_info;

/* Independent ABI, single-owner handles. Error text belongs to the calling thread.
   Revision tokens are local to a handle, start at zero, and are not persisted. */
ECO_API uint32_t eco_land_abi(void);
ECO_API const char* eco_land_error(void);
ECO_API int32_t eco_land_default_config(eco_land_config*);
ECO_API int32_t eco_land_default_species(eco_land_species*);
ECO_API int32_t eco_land_default_cell(eco_land_cell*);
ECO_API int32_t eco_land_create(const eco_land_config*,eco_land**);
ECO_API void eco_land_destroy(eco_land*);
ECO_API int32_t eco_land_register(eco_land*,uint64_t revision,const eco_land_species*);
ECO_API int32_t eco_land_insert(eco_land*,uint64_t revision,const eco_land_cell*);
ECO_API int32_t eco_land_apply(eco_land*,uint64_t revision,const eco_land_command*,uint64_t count);
ECO_API int32_t eco_land_step(eco_land*,uint64_t revision,uint32_t workers);
/* Cheap clock query; unlike get_info, does not sum resource stocks. */
ECO_API int32_t eco_land_get_clock(const eco_land*,uint64_t* revision,uint64_t* day,uint64_t* cells);
ECO_API int32_t eco_land_get_info(const eco_land*,eco_land_info*);
/* Canonical y,x order; caller-owned buffers, no partial output on invalid arguments.
   A stale revision rejects the entire read. A zero-capacity page is valid. */
ECO_API int32_t eco_land_read_cells(const eco_land*,uint64_t revision,uint64_t offset,
                                    eco_land_cell*,uint64_t capacity,uint64_t* written);
ECO_API int32_t eco_land_read_cohorts(const eco_land*,uint64_t revision,int32_t x,int32_t y,
                                      eco_land_cohort*,uint64_t capacity,uint64_t* count);
/* Binary frame; null buffer queries size. ECO_LAND_BUFFER returns required size.
   Load accepts only a checked frame and the standalone landscape capacity. */
ECO_API int32_t eco_land_save(const eco_land*,uint64_t revision,void*,uint64_t capacity,uint64_t* size);
ECO_API int32_t eco_land_load(const void*,uint64_t size,eco_land**);
/* Replay a bounded canonical journal atomically. Initial day/digest must match;
   any rejected operation leaves the original handle and revision unchanged. */
ECO_API int32_t eco_land_digest(const eco_land*,uint64_t revision,uint64_t* digest);
ECO_API int32_t eco_land_replay(eco_land*,uint64_t revision,const void*,uint64_t size,uint32_t workers);
#ifdef __cplusplus
}
#endif
#endif
