#include <eco/land_native.h>
#include <eco/landscape.hpp>
#include <eco/frame.hpp>
#include <eco/journal.hpp>
#include <type_traits>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>

namespace land=eco::landscape;
struct eco_land {
    explicit eco_land(land::Landscape value):world(std::move(value)){}
    land::Landscape world;
    uint64_t revision=0;
};
namespace {
thread_local char error_text[512]{};
struct Stale {};
struct Buffer {};
void require(bool b,const char* what){if(!b)throw std::invalid_argument(what);}
void message(const char* s) noexcept {std::snprintf(error_text,sizeof(error_text),"%s",s);}
template<class F> int32_t guard(F fn) noexcept {
    error_text[0]=0;
    try{fn();return ECO_OK;}
    catch(const Stale&){message("stale revision");return ECO_LAND_STALE;}
    catch(const Buffer&){message("insufficient buffer");return ECO_LAND_BUFFER;}
    catch(const std::out_of_range& e){message(e.what());return ECO_NOT_FOUND;}
    catch(const std::invalid_argument& e){message(e.what());return ECO_INVALID;}
    catch(const std::exception& e){message(e.what());return ECO_FAILURE;}
    catch(...){message("unknown native failure");return ECO_FAILURE;}
}
void current(const eco_land* h,uint64_t revision){
    require(h,"null landscape");if(h->revision!=revision)throw Stale{};
}
template<class F> void mutate(eco_land* h,uint64_t revision,F fn){
    current(h,revision);require(revision!=std::numeric_limits<uint64_t>::max(),"revision limit");
    fn(h->world);++h->revision;
}
eco_land_cell view(land::Coord p,const land::Cell& c){
    return {p.x,p.y,c.elevation,c.temperature_offset,c.rain_factor,c.permeability,c.fire,c.fire_count,
        c.surface_capacity,c.groundwater_capacity,c.surface,c.groundwater,c.snow,c.mineral_n,c.litter_c,c.litter_n,
        c.last_burn,static_cast<uint32_t>(c.cohorts.size()),static_cast<uint32_t>(c.seeds.size())};
}
eco_land_species view(const land::Species& s){
    return {s.id,s.layer,s.capacity,s.growth,s.establishment,s.opacity,s.shade_tolerance,s.water_cost,s.nitrogen_cost,
        s.min_temperature,s.max_temperature,s.seasonal,s.senescence,s.maturity,s.lifespan,s.seed_rate,s.dispersal,s.seed_decay,
        s.flammability,s.susceptibility,s.recovery,s.pioneer_affinity,s.acclimation_limit,s.acclimation_rate};
}
land::Species species(const eco_land_species& s){
    land::Species r;
    r.id=s.id;r.layer=s.layer;r.capacity=s.capacity;r.growth=s.growth;r.establishment=s.establishment;
    r.opacity=s.opacity;r.shade_tolerance=s.shade_tolerance;r.water_cost=s.water_cost;r.nitrogen_cost=s.nitrogen_cost;
    r.min_temperature=s.min_temperature;r.max_temperature=s.max_temperature;r.seasonal=s.seasonal;
    r.senescence=s.senescence;r.maturity=s.maturity;r.lifespan=s.lifespan;r.seed_rate=s.seed_rate;
    r.dispersal=s.dispersal;r.seed_decay=s.seed_decay;r.flammability=s.flammability;r.susceptibility=s.susceptibility;
    r.recovery=s.recovery;r.pioneer_affinity=s.pioneer_affinity;r.acclimation_limit=s.acclimation_limit;r.acclimation_rate=s.acclimation_rate;
    return r;
}
}
extern "C" {
uint32_t eco_land_abi(void){return 1;}
const char* eco_land_error(void){return error_text;}
int32_t eco_land_default_config(eco_land_config* out){return guard([&]{
    require(out,"null output");land::Config c;*out={c.seed,c.rain,c.evaporation,c.year_days,c.ignition,c.spread,c.mean_temperature,c.seasonal_amplitude};
});}
int32_t eco_land_default_species(eco_land_species* out){return guard([&]{require(out,"null output");*out=view(land::Species{});});}
int32_t eco_land_default_cell(eco_land_cell* out){return guard([&]{require(out,"null output");*out=view({},land::Cell{});});}
int32_t eco_land_create(const eco_land_config* c,eco_land** out){return guard([&]{
    require(c&&out,"null create argument");land::Config v;
    v.seed=c->seed;v.rain=c->rain;v.evaporation=c->evaporation;v.year_days=c->year_days;
    v.ignition=c->ignition;v.spread=c->spread;v.mean_temperature=c->mean_temperature;v.seasonal_amplitude=c->seasonal_amplitude;
    auto h=std::make_unique<eco_land>(land::Landscape(v));*out=h.release();
});}
void eco_land_destroy(eco_land* h){delete h;}
int32_t eco_land_register(eco_land* h,uint64_t rev,const eco_land_species* s){return guard([&]{
    require(s,"null species");mutate(h,rev,[&](auto& w){w.register_species(species(*s));});
});}
int32_t eco_land_insert(eco_land* h,uint64_t rev,const eco_land_cell* c){return guard([&]{
    require(c&&!c->cohort_count&&!c->seed_count,"invalid initial cell");
    land::Cell v;v.elevation=c->elevation;v.temperature_offset=c->temperature_offset;v.rain_factor=c->rain_factor;
    v.permeability=c->permeability;v.fire=c->fire;v.fire_count=c->fire_count;v.last_burn=c->last_burn;
    v.surface_capacity=c->surface_capacity;v.groundwater_capacity=c->groundwater_capacity;v.surface=c->surface;
    v.groundwater=c->groundwater;v.snow=c->snow;v.mineral_n=c->mineral_n;v.litter_c=c->litter_c;v.litter_n=c->litter_n;
    mutate(h,rev,[&](auto& w){w.insert({c->x,c->y},std::move(v));});
});}
int32_t eco_land_apply(eco_land* h,uint64_t rev,const eco_land_command* commands,uint64_t count){return guard([&]{
    current(h,rev);require(count&&count<=land::cell_limit&&commands,"invalid command batch");
    std::vector<land::Command> batch;batch.reserve(static_cast<std::size_t>(count));
    for(uint64_t i=0;i<count;++i){
        const auto& c=commands[i];eco::wire::validate(eco::wire::Command{c.kind,c.x,c.y,c.species,c.carbon,c.nitrogen});
        batch.push_back({static_cast<land::Command::Kind>(c.kind),{c.x,c.y},c.species,c.carbon,c.nitrogen});
    }
    mutate(h,rev,[&](auto& w){w.apply(batch);});
});}
int32_t eco_land_step(eco_land* h,uint64_t rev,uint32_t workers){return guard([&]{mutate(h,rev,[&](auto& w){w.step(workers);});});}
int32_t eco_land_get_clock(const eco_land* h,uint64_t* rev,uint64_t* day,uint64_t* cells){return guard([&]{
    require(h&&rev&&day&&cells,"null clock argument");*rev=h->revision;*day=h->world.day();*cells=h->world.cells().size();
});}
int32_t eco_land_get_info(const eco_land* h,eco_land_info* out){return guard([&]{
    require(h&&out,"null info argument");auto t=h->world.totals();*out={h->revision,h->world.day(),h->world.cells().size(),t.water,t.carbon,t.nitrogen};
});}
int32_t eco_land_read_cells(const eco_land* h,uint64_t rev,uint64_t offset,eco_land_cell* out,uint64_t capacity,uint64_t* written){return guard([&]{
    current(h,rev);const auto& cells=h->world.cells();
    require(written&&offset<=cells.size()&&capacity<=land::cell_limit&&(!capacity||out),"invalid cell page");
    auto it=cells.begin();for(uint64_t i=0;i<offset;++i)++it;
    uint64_t n=0;for(;n<capacity&&it!=cells.end();++n,++it)out[n]=view(it->first,it->second);
    *written=n;
});}
int32_t eco_land_read_cohorts(const eco_land* h,uint64_t rev,int32_t x,int32_t y,eco_land_cohort* out,uint64_t capacity,uint64_t* count){return guard([&]{
    current(h,rev);require(count,"null cohort count");const auto& cs=h->world.cell({x,y}).cohorts;
    if(out&&capacity<cs.size()){*count=cs.size();throw Buffer{};}
    if(out)for(std::size_t i=0;i<cs.size();++i){const auto& c=cs[i];out[i]={c.species,c.age,c.infection,c.thermal_offset,c.carbon,c.nitrogen};}
    *count=cs.size();
});}
int32_t eco_land_save(const eco_land* h,uint64_t rev,void* out,uint64_t capacity,uint64_t* size){return guard([&]{
    current(h,rev);require(size,"null size");const auto bytes=eco::wire::encode(eco::wire::Kind::landscape,h->world.save());
    *size=bytes.size();if(!out)return;if(capacity<bytes.size())throw Buffer{};
    std::memcpy(out,bytes.data(),bytes.size());
});}
int32_t eco_land_load(const void* data,uint64_t size,eco_land** out){return guard([&]{
    require(data&&out&&size<=eco::wire::header_size+eco::wire::max_payload,"invalid load argument");
    const auto payload=eco::wire::decode({static_cast<const char*>(data),static_cast<std::size_t>(size)},eco::wire::Kind::landscape);
    auto h=std::make_unique<eco_land>(land::Landscape::load(std::string(payload)));*out=h.release();
});}
int32_t eco_land_digest(const eco_land* h,uint64_t rev,uint64_t* digest){return guard([&]{
    current(h,rev);require(digest,"null digest");*digest=h->world.digest();
});}
int32_t eco_land_replay(eco_land* h,uint64_t rev,const void* data,uint64_t size,uint32_t workers){return guard([&]{
    current(h,rev);require(data&&size<=eco::wire::journal_limit+eco::wire::header_size&&workers&&workers<=64,"invalid journal argument");
    const auto j=eco::wire::decode_journal({static_cast<const char*>(data),static_cast<std::size_t>(size)});
    require(j.initial_day==h->world.day()&&j.initial_digest==h->world.digest(),"journal base mismatch");
    uint64_t steps=0;for(const auto& r:j.records)if(r.operation==eco::wire::Operation::step)++steps;
    const auto cells=h->world.cells().size();
    require(!cells||steps<=16777216u/cells,"journal cell-day budget");
    static_assert(std::is_nothrow_move_assignable<land::Landscape>::value,"atomic publication requires noexcept move");
    mutate(h,rev,[&](auto& world){
        auto staged=world;
        for(const auto& r:j.records){
            if(r.operation==eco::wire::Operation::step){staged.step(workers);continue;}
            std::vector<land::Command> batch;batch.reserve(r.commands.size());
            for(const auto& c:r.commands)batch.push_back({static_cast<land::Command::Kind>(c.kind),{c.x,c.y},c.species,c.carbon,c.nitrogen});
            staged.apply(batch);
        }
        world=std::move(staged);
    });
});}
}
