#include "eco/native.h"
#include "eco/world.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <utility>

struct eco_world {
    explicit eco_world(eco::World value) : value(std::move(value)) {}
    eco::World value;
};

namespace {
thread_local char error_text[512]{};
int32_t fail(int32_t status, const char* message) noexcept {
    std::snprintf(error_text,sizeof(error_text),"%s",message);
    return status;
}
template<class F> int32_t guard(F&& action) noexcept {
    error_text[0] = 0;
    try { action(); return ECO_OK; }
    catch (const std::invalid_argument& e) { return fail(ECO_INVALID,e.what()); }
    catch (const std::out_of_range& e) { return fail(ECO_NOT_FOUND,e.what()); }
    catch (const std::exception& e) { return fail(ECO_FAILURE,e.what()); }
    catch (...) { return fail(ECO_FAILURE,"unknown native failure"); }
}
template<class T> T& checked(T* ptr) {
    if (!ptr) throw std::invalid_argument("null argument");
    return *ptr;
}
eco::World& world(eco_world* ptr) { return checked(ptr).value; }
eco_cell_view cell_view(eco::World& v, int32_t x, int32_t y) {
    const auto& c=v.cell({x,y});
    eco_cell_view value{};value.elevation=c.elevation;value.water=c.water;value.nutrients=c.nutrients;
    value.snow=c.snow;value.groundwater=c.groundwater;value.organic=c.organic;value.fire=c.fire;value.biome=c.biome;
    for(unsigned n=0;n<4;++n){auto s=v.stand({x,y},static_cast<eco::Stratum>(n));value.biomass[n]=s.biomass;value.species[n]=s.species;}
    return value;
}
}

extern "C" {
uint32_t eco_abi_version(void) { return 1; }
uint32_t eco_api_revision(void) { return 2; }
const char* eco_error(void) { return error_text; }
int32_t eco_create(int32_t width,int32_t height,uint64_t seed,eco_world** out) {
    return guard([&] {
        checked(out) = nullptr;
        eco::Config c; c.width=width; c.height=height; c.seed=seed;
        auto result=std::make_unique<eco_world>(eco::World(c));
        *out=result.release();
    });
}
int32_t eco_default_config(eco_config_desc* out) {
    return guard([&]{eco::Config c;checked(out)={c.width,c.height,c.seed,c.days_per_year,c.animal_limit,c.rainfall,c.evaporation,c.fire_chance};});
}
int32_t eco_create_config(const eco_config_desc* desc,eco_world** out) {
    return guard([&]{checked(out)=nullptr;const auto& d=checked(desc);eco::Config c;
        c.width=d.width;c.height=d.height;c.seed=d.seed;c.days_per_year=d.days_per_year;
        c.animal_limit=d.animal_limit;c.rainfall=d.rainfall;c.evaporation=d.evaporation;c.fire_chance=d.fire_chance;
        auto result=std::make_unique<eco_world>(eco::World(c));*out=result.release();});
}
void eco_destroy(eco_world* ptr) { delete ptr; }
int32_t eco_default_plant(eco_plant_desc* out) {
    return guard([&] { eco::PlantSpecies p;
        checked(out)={p.growth,p.water_need,p.seed_chance,p.max_biomass,p.min_temperature,p.max_temperature,
            p.competitive_strength,p.shade_tolerance,p.opacity,p.flammability,p.seed_dormancy,
            p.pollinator_dependence,p.seasonal_growth,p.root_depth,static_cast<uint32_t>(p.stratum)};
    });
}
int32_t eco_default_animal(eco_animal_desc* out) {
    return guard([&] { eco::AnimalSpecies a;
        checked(out)={a.metabolism,a.thirst,a.food_gain,a.reproduction_chance,a.attack_chance,a.preferred_temperature,
            a.pollination,a.sociability,a.migration,a.susceptibility,a.recovery,static_cast<uint32_t>(a.diet),
            a.preferred_biome,a.maturity,a.lifespan,a.browse_mask};
    });
}
int32_t eco_add_plant(eco_world* w,const eco_plant_desc* desc,uint32_t* out) {
    return guard([&] {
        auto& result=checked(out); const auto& d=checked(desc); eco::PlantSpecies p;
        p.growth=d.growth; p.water_need=d.water_need; p.seed_chance=d.seed_chance; p.max_biomass=d.max_biomass;
        p.min_temperature=d.min_temperature; p.max_temperature=d.max_temperature; p.competitive_strength=d.competitive_strength;
        p.shade_tolerance=d.shade_tolerance; p.opacity=d.opacity; p.flammability=d.flammability; p.seed_dormancy=d.seed_dormancy;
        p.pollinator_dependence=d.pollinator_dependence; p.seasonal_growth=d.seasonal_growth; p.root_depth=d.root_depth;
        p.stratum=static_cast<eco::Stratum>(d.stratum); result=world(w).add_plant_species(p);
    });
}
int32_t eco_add_animal(eco_world* w,const eco_animal_desc* desc,uint32_t* out) {
    return guard([&] {
        auto& result=checked(out); const auto& d=checked(desc); eco::AnimalSpecies a;
        a.metabolism=d.metabolism; a.thirst=d.thirst; a.food_gain=d.food_gain; a.reproduction_chance=d.reproduction_chance;
        a.attack_chance=d.attack_chance; a.preferred_temperature=d.preferred_temperature; a.pollination=d.pollination;
        a.sociability=d.sociability; a.migration=d.migration; a.susceptibility=d.susceptibility; a.recovery=d.recovery;
        a.diet=static_cast<eco::Diet>(d.diet); a.preferred_biome=d.preferred_biome; a.maturity=d.maturity;
        a.lifespan=d.lifespan; a.browse_mask=d.browse_mask; result=world(w).add_animal_species(a);
    });
}
int32_t eco_default_biome(eco_biome_desc* out) {
    return guard([&]{eco::Biome b;checked(out)={b.temperature_offset,b.rainfall_multiplier,b.evaporation_multiplier,b.fertility,b.movement_cost,b.fire_susceptibility};});
}
int32_t eco_add_biome(eco_world* w,const eco_biome_desc* desc,uint32_t* out) {
    return guard([&]{auto& result=checked(out);const auto& d=checked(desc);
        result=world(w).add_biome({d.temperature_offset,d.rainfall_multiplier,d.evaporation_multiplier,d.fertility,d.movement_cost,d.fire_susceptibility});});
}
int32_t eco_set_biome(eco_world* w,int32_t x,int32_t y,uint32_t biome) {
    return guard([&]{world(w).set_biome({x,y},biome);});
}
int32_t eco_set_predation(eco_world* w,uint32_t predator,uint32_t prey,double suitability) {
    return guard([&]{world(w).set_predation(predator,prey,suitability);});
}
int32_t eco_set_migration_route(eco_world* w,uint32_t species,int32_t sx,int32_t sy,int32_t wx,int32_t wy) {
    return guard([&]{world(w).set_migration_route(species,{sx,sy},{wx,wy});});
}
int32_t eco_clear_migration_route(eco_world* w,uint32_t species) {
    return guard([&]{if(!world(w).clear_migration_route(species))throw std::out_of_range("unknown migration route");});
}
int32_t eco_set_barrier(eco_world* w,int32_t x,int32_t y,double cost) {
    return guard([&]{world(w).set_barrier({x,y},cost);});
}
int32_t eco_seed_at(eco_world* w,int32_t x,int32_t y,uint32_t species,double quantity) {
    return guard([&]{world(w).seed({x,y},species,quantity);});
}
int32_t eco_infect(eco_world* w,uint64_t id,double severity) {
    return guard([&]{world(w).infect(id,severity);});
}
int32_t eco_harvest(eco_world* w,int32_t x,int32_t y,uint32_t stratum,double amount,double* out) {
    return guard([&]{auto& result=checked(out);result=world(w).harvest({x,y},static_cast<eco::Stratum>(stratum),amount);});
}
int32_t eco_remove(eco_world* w,uint64_t id) {
    return guard([&]{if(!world(w).remove_animal(id))throw std::out_of_range("unknown animal");});
}
int32_t eco_extinguish(eco_world* w,int32_t x,int32_t y) {
    return guard([&]{if(!world(w).extinguish({x,y}))throw std::out_of_range("cell is not burning");});
}
int32_t eco_read_hydrology(eco_world* w,eco_hydrology_view* out) {
    return guard([&]{auto& result=checked(out);const auto& h=world(w).hydrology();
        result={h.precipitation,h.evaporation,h.overflow,h.infiltration,h.plant_uptake,h.drinking,h.fire_loss};});
}
int32_t eco_terrain(eco_world* w,int32_t x,int32_t y,double z,double water,double nutrients) {
    return guard([&]{world(w).set_terrain({x,y},z,water,nutrients);});
}
int32_t eco_soil(eco_world* w,int32_t x,int32_t y,double permeability,double groundwater,double organic) {
    return guard([&]{world(w).set_soil({x,y},permeability,groundwater,organic);});
}
int32_t eco_plant_at(eco_world* w,int32_t x,int32_t y,uint32_t species,double biomass) {
    return guard([&]{world(w).plant({x,y},species,biomass);});
}
int32_t eco_spawn(eco_world* w,int32_t x,int32_t y,uint32_t species,uint64_t* out) {
    return guard([&]{auto& result=checked(out);result=world(w).spawn({x,y},species);});
}
int32_t eco_weather(eco_world* w,double rain,double evaporation,double temperature) {
    return guard([&]{world(w).set_weather({rain,evaporation,temperature});});
}
int32_t eco_ignite(eco_world* w,int32_t x,int32_t y) { return guard([&]{world(w).ignite({x,y});}); }
int32_t eco_step(eco_world* w,uint32_t days) {
    return guard([&]{auto& value=world(w); if(days>10000) throw std::invalid_argument("step limit");
        for(uint32_t n=0;n<days;++n)value.step();});
}
int32_t eco_dimensions(eco_world* w,int32_t* width,int32_t* height,uint64_t* day) {
    return guard([&]{auto& x=checked(width);auto& y=checked(height);auto& d=checked(day);
        auto& v=world(w);x=v.config().width;y=v.config().height;d=v.day();});
}
int32_t eco_read_cell(eco_world* w,int32_t x,int32_t y,eco_cell_view* out) {
    return guard([&]{auto& result=checked(out);result=cell_view(world(w),x,y);});
}
int32_t eco_read_cells(eco_world* w,int32_t x,int32_t y,int32_t width,int32_t height,eco_cell_view* out,uint64_t capacity) {
    return guard([&]{auto& v=world(w);const auto& c=v.config();
        if(!out || x<0 || y<0 || width<=0 || height<=0 ||
            static_cast<int64_t>(x)+width>c.width || static_cast<int64_t>(y)+height>c.height ||
            static_cast<uint64_t>(width)*height>capacity)throw std::invalid_argument("invalid cell buffer or rectangle");
        for(int32_t row=0;row<height;++row)
            for(int32_t col=0;col<width;++col)
                out[static_cast<std::size_t>(row)*width+col]=cell_view(v,x+col,y+row);
    });
}
int32_t eco_read_stand(eco_world* w,int32_t x,int32_t y,uint32_t layer,eco_stand_view* out) {
    return guard([&]{auto& result=checked(out);auto& v=world(w);const auto n=static_cast<eco::Stratum>(layer);
        const auto s=v.stand({x,y},n);result={s.species,s.seed_species,s.biomass,s.seeds,v.light({x,y},n)};});
}
int32_t eco_read_region(eco_world* w,int32_t x,int32_t y,int32_t max_x,int32_t max_y,eco_region_view* out) {
    return guard([&]{auto& result=checked(out);const auto s=world(w).statistics({{x,y},{max_x,max_y}});
        eco_region_view v{};v.day=s.day;
        for(unsigned n=0;n<4;++n)v.layer_biomass[n]=s.layer_biomass[n];
        v.water=s.water;v.nutrients=s.nutrients;v.litter=s.litter;v.snow=s.snow;v.groundwater=s.groundwater;
        v.organic=s.organic;v.plant_diversity=s.plant_diversity;v.burning=s.burning;v.infected=s.infected;
        for(auto count:s.population)v.animals+=count;
        result=v;});
}
int32_t eco_read_population(eco_world* w,int32_t x,int32_t y,int32_t max_x,int32_t max_y,uint32_t species,uint32_t* out) {
    return guard([&]{auto& result=checked(out);auto& v=world(w);v.animal_species(species);
        result=v.statistics({{x,y},{max_x,max_y}}).population[species-1];});
}
int32_t eco_animal_count(eco_world* w,uint32_t* out) {
    return guard([&]{checked(out)=static_cast<uint32_t>(world(w).animals().size());});
}
int32_t eco_read_animal(eco_world* w,uint32_t index,eco_animal_view* out) {
    return guard([&]{auto& result=checked(out);const auto& a=world(w).animals().at(index);
        result={a.id,a.species,a.position.x,a.position.y,a.age,a.energy,a.hydration,a.infection,a.immunity};});
}
int32_t eco_event_count(eco_world* w,uint32_t* out) {
    return guard([&]{checked(out)=static_cast<uint32_t>(world(w).events().size());});
}
int32_t eco_read_event(eco_world* w,uint32_t index,eco_event_view* out) {
    return guard([&]{auto& result=checked(out);const auto& e=world(w).events().at(index);
        result={e.subject,e.other,e.position.x,e.position.y,static_cast<uint32_t>(e.kind)};});
}
int32_t eco_save(eco_world* w,char* buffer,uint64_t capacity,uint64_t* size) {
    return guard([&]{auto& required=checked(size);std::ostringstream stream;world(w).save(stream);
        const auto data=stream.str();required=data.size();if(!buffer)return;
        if(capacity<required)throw std::invalid_argument("save buffer too small");
        std::memcpy(buffer,data.data(),data.size());});
}
int32_t eco_load(const char* buffer,uint64_t size,eco_world** out) {
    return guard([&]{checked(out)=nullptr;
        if(!buffer || size>UINT64_C(1073741824))throw std::invalid_argument("invalid save buffer");
        std::istringstream stream(std::string(buffer,static_cast<std::size_t>(size)));
        auto result=std::make_unique<eco_world>(eco::World::load(stream));*out=result.release();});
}
}
