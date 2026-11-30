#include <eco/native.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, eco_error()); goto cleanup; } } while (0)

int main(void) {
    eco_world *w = NULL, *restored = NULL;
    char *data = NULL;
    uint32_t grass=0,tree=0,animal=0,count=0;
    uint64_t id=0,size=0,day=0;
    int32_t width=0,height=0;
    eco_plant_desc plant;
    eco_animal_desc desc;
    eco_cell_view view, region[4];
    eco_config_desc config;
    eco_biome_desc biome;
    eco_hydrology_view flux;
    eco_stand_view stand;
    eco_region_view stats;
    uint32_t biome_id=0;
    double harvested=0;
    eco_animal_view individual;
    eco_event_view event;
    int result=1;
    CHECK(eco_abi_version()==1 && eco_api_revision()==2);
    CHECK(eco_create(0,1,1,&w)==ECO_INVALID && w==NULL);
    CHECK(eco_default_config(&config)==ECO_OK);
    config.width=4; config.height=4; config.seed=12;
    CHECK(eco_create_config(&config,&w)==ECO_OK);
    CHECK(eco_default_biome(&biome)==ECO_OK);
    CHECK(eco_add_biome(w,&biome,&biome_id)==ECO_OK && biome_id>0);
    CHECK(eco_set_biome(w,1,1,biome_id)==ECO_OK);
    CHECK(eco_set_barrier(w,0,0,1)==ECO_OK);
    CHECK(eco_default_plant(&plant)==ECO_OK);
    CHECK(eco_add_plant(w,&plant,&grass)==ECO_OK);
    plant.stratum=ECO_CANOPY;
    CHECK(eco_add_plant(w,&plant,&tree)==ECO_OK);
    CHECK(eco_plant_at(w,1,1,grass,0.4)==ECO_OK);
    CHECK(eco_plant_at(w,1,1,tree,0.8)==ECO_OK);
    CHECK(eco_read_cell(w,1,1,&view)==ECO_OK && view.biomass[3]==0.8 && view.species[0]==grass);
    CHECK(eco_read_cells(w,0,0,2,2,region,4)==ECO_OK && region[3].biome==biome_id && region[3].species[3]==tree);
    CHECK(eco_read_cells(w,0,0,2,2,region,3)==ECO_INVALID);
    CHECK(eco_harvest(w,1,1,ECO_CANOPY,0.1,&harvested)==ECO_OK && harvested==0.1);
    CHECK(eco_seed_at(w,2,2,tree,0.4)==ECO_OK);
    CHECK(eco_read_stand(w,2,2,ECO_CANOPY,&stand)==ECO_OK && stand.seed_species==tree && stand.seeds==0.4);
    CHECK(eco_read_stand(w,2,2,4,&stand)==ECO_INVALID);
    CHECK(eco_ignite(w,1,1)==ECO_OK && eco_extinguish(w,1,1)==ECO_OK);
    CHECK(eco_read_cell(w,-1,1,&view)==ECO_NOT_FOUND);
    CHECK(eco_read_cell(w,1,1,NULL)==ECO_INVALID);
    CHECK(eco_default_animal(&desc)==ECO_OK);
    CHECK(eco_add_animal(w,&desc,&animal)==ECO_OK);
    CHECK(eco_set_migration_route(w,animal,3,3,0,0)==ECO_OK);
    CHECK(eco_clear_migration_route(w,animal)==ECO_OK);
    CHECK(eco_clear_migration_route(w,animal)==ECO_NOT_FOUND);
    CHECK(eco_spawn(w,1,1,animal,&id)==ECO_OK && id!=0);
    CHECK(eco_read_region(w,0,0,3,3,&stats)==ECO_OK && stats.animals==1 && stats.layer_biomass[3]>0);
    CHECK(eco_read_population(w,0,0,3,3,animal,&count)==ECO_OK && count==1);
    CHECK(eco_read_population(w,0,0,0,0,animal,&count)==ECO_OK && count==0);
    CHECK(eco_read_region(w,3,3,0,0,&stats)==ECO_INVALID);
    CHECK(eco_event_count(w,&count)==ECO_OK && count==2);
    CHECK(eco_read_event(w,1,&event)==ECO_OK && event.subject==id);
    CHECK(eco_infect(w,id,0.2)==ECO_OK);
    CHECK(eco_step(w,2)==ECO_OK);
    CHECK(eco_read_hydrology(w,&flux)==ECO_OK && flux.precipitation>=0);
    CHECK(eco_save(w,NULL,0,&size)==ECO_OK && size>0);
    data=(char*)malloc((size_t)size);
    CHECK(data!=NULL);
    CHECK(eco_save(w,data,size-1,&size)==ECO_INVALID);
    CHECK(eco_save(w,data,size,&size)==ECO_OK);
    CHECK(eco_load(data,size,&restored)==ECO_OK);
    CHECK(eco_dimensions(restored,&width,&height,&day)==ECO_OK && width==4 && height==4 && day==2);
    CHECK(eco_animal_count(restored,&count)==ECO_OK && count==1);
    CHECK(eco_read_animal(restored,0,&individual)==ECO_OK && individual.id==id);
    CHECK(eco_read_animal(restored,1,&individual)==ECO_NOT_FOUND);
    CHECK(eco_remove(restored,id)==ECO_OK && eco_remove(restored,id)==ECO_NOT_FOUND);
    result=0;
cleanup:
    free(data);
    eco_destroy(restored);
    eco_destroy(w);
    return result;
}
