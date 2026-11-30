#ifndef ECO_SYSTEM_NATIVE_H
#define ECO_SYSTEM_NATIVE_H
#include <eco/land_native.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct eco_sim eco_sim;
enum { ECO_SIM_RESIDENT=0, ECO_SIM_ATLAS=1 };
typedef struct eco_sim_coord { int32_t x,y; } eco_sim_coord;
typedef struct eco_sim_handle { uint32_t slot,generation; } eco_sim_handle;
typedef struct eco_sim_info {
    uint64_t revision,day,cells,individuals,aggregated,water,carbon,nitrogen;
    uint64_t stored_chunks,resident_chunks;
    uint32_t mode,paged_water,paged_fauna,reserved;
} eco_sim_info;
typedef struct eco_sim_species {
    uint32_t id,prey;
    uint64_t food,metabolism,thirst,body_capacity,offspring;
    uint32_t maturity,lifespan,breeding,mutation,browse_mask,assimilation,social;
    uint32_t gestation_days,juvenile_food,juvenile_metabolism,memory_days;
} eco_sim_species;
typedef struct eco_sim_strain {
    uint32_t id,transmission,recovery,immunity_days,virulence,shedding,decay,environmental;
} eco_sim_strain;
typedef struct eco_sim_animal {
    int64_t x,y;
    uint64_t carbon,nitrogen,energy;
    eco_sim_handle mother,father;
    uint32_t species,age,female;
    uint16_t alleles[12];
} eco_sim_animal;
typedef struct eco_sim_individual {
    eco_sim_handle handle;
    eco_sim_animal animal;
} eco_sim_individual;
typedef struct eco_sim_flux {
    uint64_t precipitation,evaporation,transpiration,overflow,fire_water,assimilation,respiration,combustion,nitrogen_emission;
    uint64_t aquatic_carbon_in,aquatic_carbon_out,aquatic_water_out,aquatic_nitrogen_out,oxygen_in,oxygen_out;
    uint64_t drinking,animal_respiration,births,deaths,predation,new_infections,groups,fissions,fusions;
} eco_sim_flux;
typedef struct eco_sim_cohort_audit {
    uint32_t worst_permille[12],first_exceeded_day,candidate_failed,accepted;
} eco_sim_cohort_audit;
typedef struct eco_sim_water {
    uint64_t capacity,water,oxygen,mineral_n;
    uint64_t producer_c,producer_n,grazer_c,grazer_n,predator_c,predator_n,detritus_c,detritus_n;
    uint32_t production,grazing,hunting,respiration,aeration;
} eco_sim_water;

/* Separate ABI. Single-owner handles; outputs are assigned only on success except
   the documented size query. Paths are trusted, UTF-8, NUL-terminated local paths.
   Revisions are local to a handle and reset after reopening a checkpoint/catalog. */
ECO_API uint32_t eco_sim_abi(void);
ECO_API const char* eco_sim_error(void);
ECO_API int32_t eco_sim_default_species(eco_sim_species*);
ECO_API int32_t eco_sim_default_strain(eco_sim_strain*);
ECO_API int32_t eco_sim_default_animal(eco_sim_animal*);
ECO_API int32_t eco_sim_default_water(eco_sim_water*);
ECO_API int32_t eco_sim_from_land(const void*,uint64_t size,uint64_t population_capacity,eco_sim**);
/* Atlas creation from a day-zero land frame only. Scratch must already exist. */
ECO_API int32_t eco_sim_atlas_from_land(const void*,uint64_t size,uint64_t population_capacity,const char* scratch,eco_sim**);
ECO_API int32_t eco_sim_load(const void*,uint64_t size,eco_sim**);
ECO_API int32_t eco_sim_open_catalog(const char* catalog,const char* scratch,uint32_t paged_water,uint32_t fauna_cache_pages,eco_sim**);
ECO_API void eco_sim_destroy(eco_sim*);
/* Constant-time clock/count query; get_info additionally reads resource totals. */
ECO_API int32_t eco_sim_get_clock(const eco_sim*,uint64_t* revision,uint64_t* day,uint64_t* cells,uint64_t* individuals);
ECO_API int32_t eco_sim_get_info(const eco_sim*,eco_sim_info*);
ECO_API int32_t eco_sim_read_flux(const eco_sim*,uint64_t revision,eco_sim_flux*);
ECO_API int32_t eco_sim_read_infection(const eco_sim*,uint64_t revision,eco_sim_handle,uint32_t strain,uint32_t* remaining,uint32_t* immune);
ECO_API int32_t eco_sim_step(eco_sim*,uint64_t revision,uint32_t workers);
ECO_API int32_t eco_sim_apply_land(eco_sim*,uint64_t revision,const eco_land_command*,uint64_t count);
/* Requested order, including duplicates; absent cells receive a zeroed cell and
   present=0. At most 4096 entries; no full-world terrain materialization. */
ECO_API int32_t eco_sim_read_cells(const eco_sim*,uint64_t revision,const eco_sim_coord*,uint64_t count,eco_land_cell*,uint8_t* present);
/* Stable handle order, at most 4096 output entries. The core may allocate its
   bounded sorted handle index (up to one million handles) for a page. */
ECO_API int32_t eco_sim_read_animals(const eco_sim*,uint64_t revision,uint64_t offset,eco_sim_individual*,uint64_t capacity,uint64_t* written);
ECO_API int32_t eco_sim_read_animal(const eco_sim*,uint64_t revision,eco_sim_handle,eco_sim_animal*);
ECO_API int32_t eco_sim_read_water(const eco_sim*,uint64_t revision,uint32_t id,eco_sim_water*);
ECO_API int32_t eco_sim_register_species(eco_sim*,uint64_t revision,const eco_sim_species*);
ECO_API int32_t eco_sim_register_strain(eco_sim*,uint64_t revision,const eco_sim_strain*);
ECO_API int32_t eco_sim_spawn(eco_sim*,uint64_t revision,const eco_sim_animal*,eco_sim_handle*);
ECO_API int32_t eco_sim_infect(eco_sim*,uint64_t revision,eco_sim_handle,uint32_t strain);
ECO_API int32_t eco_sim_barrier(eco_sim*,uint64_t revision,eco_sim_coord,uint32_t cost);
ECO_API int32_t eco_sim_route(eco_sim*,uint64_t revision,uint32_t species,eco_sim_coord summer,eco_sim_coord winter);
ECO_API int32_t eco_sim_add_water(eco_sim*,uint64_t revision,uint32_t id,const eco_sim_water*);
ECO_API int32_t eco_sim_connect_water(eco_sim*,uint64_t revision,uint32_t source,uint32_t target,uint32_t fraction);
ECO_API int32_t eco_sim_water_port(eco_sim*,uint64_t revision,eco_sim_coord,uint32_t body,uint32_t fraction);
ECO_API int32_t eco_sim_focus(eco_sim*,uint64_t revision,const eco_sim_coord*,uint64_t count,uint64_t resident_budget);
ECO_API int32_t eco_sim_page_water(eco_sim*,uint64_t revision,uint32_t enabled);
ECO_API int32_t eco_sim_page_fauna(eco_sim*,uint64_t revision,uint32_t enabled,uint32_t cache_pages);
/* An audit may decline compaction; the revision is advanced on a completed
   audit, and the caller must inspect accepted and candidate_failed.
   Tolerance is 0–2000 per mille (normalized L1), with a bounded audit work budget. */
ECO_API int32_t eco_sim_focus_cohorts(eco_sim*,uint64_t revision,const eco_sim_coord*,uint64_t count,uint32_t radius,
    uint32_t minimum_group,uint32_t days,uint32_t tolerance_permille,uint32_t workers,eco_sim_cohort_audit*);
ECO_API int32_t eco_sim_promote(eco_sim*,uint64_t revision);
/* Kind 4 for resident journals, kind 5 for Atlas journals. Digests cover
   logical persisted state, not residency or transient flux. Replay atomically
   stages terrain/animal/aquatic state; operations are land batches and days. */
ECO_API int32_t eco_sim_digest(const eco_sim*,uint64_t revision,uint64_t* digest);
ECO_API int32_t eco_sim_replay(eco_sim*,uint64_t revision,const void*,uint64_t size,uint32_t workers);
/* Resident framed save; Atlas uses a new, non-existing catalog directory. */
ECO_API int32_t eco_sim_save(const eco_sim*,uint64_t revision,void*,uint64_t capacity,uint64_t* size);
ECO_API int32_t eco_sim_save_catalog(const eco_sim*,uint64_t revision,const char* directory,uint32_t paged);
#ifdef __cplusplus
}
#endif
#endif
