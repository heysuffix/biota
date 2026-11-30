#include <eco/system_native.h>
#include <eco/coupled_atlas.hpp>
#include <eco/frame.hpp>
#include <eco/journal.hpp>
#include <algorithm>
#include <type_traits>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <filesystem>
#include <vector>

namespace land=eco::landscape;
namespace eco_system=eco::ecosystem;
namespace fauna=eco::fauna;
namespace water=eco::aquatic;
namespace stream=eco::streaming;
struct eco_sim {
    std::unique_ptr<eco_system::Ecosystem> resident;
    std::unique_ptr<stream::CoupledAtlas> atlas;
    uint64_t revision=0;
    const fauna::Population& population()const{return atlas?atlas->population():resident->population();}
};
namespace {
thread_local char error_text[512]{};
struct Stale {};
struct Buffer {};
void need(bool b,const char* text){if(!b)throw std::invalid_argument(text);}
void message(const char* s)noexcept{std::snprintf(error_text,sizeof(error_text),"%s",s);}
template<class F> int32_t guard(F fn)noexcept{
    error_text[0]=0;
    try{fn();return ECO_OK;}
    catch(const Stale&){message("stale revision");return ECO_LAND_STALE;}
    catch(const Buffer&){message("insufficient buffer");return ECO_LAND_BUFFER;}
    catch(const std::out_of_range& e){message(e.what());return ECO_NOT_FOUND;}
    catch(const std::invalid_argument& e){message(e.what());return ECO_INVALID;}
    catch(const std::exception& e){message(e.what());return ECO_FAILURE;}
    catch(...){message("unknown native failure");return ECO_FAILURE;}
}
void current(const eco_sim* h,uint64_t revision){
    need(h,"null simulation");if(h->revision!=revision)throw Stale{};
}
template<class F> void mutate(eco_sim* h,uint64_t rev,F fn){
    current(h,rev);need(rev!=std::numeric_limits<uint64_t>::max(),"revision limit");
    if(h->atlas)fn(*h->atlas);else fn(*h->resident);
    ++h->revision;
}
template<class F> void mutate_atlas(eco_sim* h,uint64_t rev,F fn){
    current(h,rev);need(bool(h->atlas),"atlas operation required");need(rev!=std::numeric_limits<uint64_t>::max(),"revision limit");
    fn(*h->atlas);++h->revision;
}
land::Coord coord(eco_sim_coord p){return {p.x,p.y};}
fauna::Handle handle(eco_sim_handle h){return {h.slot,h.generation};}
eco_sim_handle view(fauna::Handle h){return {h.slot,h.generation};}
std::filesystem::path path(const char* p){
    need(p&&*p,"missing path");std::size_t n=0;while(n<32768&&p[n])++n;
    need(n<32768,"path length");return std::filesystem::u8path(p,p+n);
}
std::string payload(const void* data,uint64_t size,eco::wire::Kind kind){
    need(data&&size<=eco::wire::header_size+eco::wire::max_payload,"invalid frame size");
    return std::string(eco::wire::decode({static_cast<const char*>(data),static_cast<std::size_t>(size)},kind));
}
std::size_t capacity(uint64_t n){need(n&&n<=fauna::population_limit,"population capacity");return static_cast<std::size_t>(n);}
eco_land_cell view(land::Coord p,const land::Cell& c){
    return {p.x,p.y,c.elevation,c.temperature_offset,c.rain_factor,c.permeability,c.fire,c.fire_count,
        c.surface_capacity,c.groundwater_capacity,c.surface,c.groundwater,c.snow,c.mineral_n,c.litter_c,c.litter_n,
        c.last_burn,static_cast<uint32_t>(c.cohorts.size()),static_cast<uint32_t>(c.seeds.size())};
}
eco_sim_species view(const eco_system::Species& s){
    return {s.id,s.prey,s.food,s.metabolism,s.thirst,s.body_capacity,s.offspring,s.maturity,s.lifespan,s.breeding,s.mutation,
        s.browse_mask,s.assimilation,s.social,s.gestation_days,s.juvenile_food,s.juvenile_metabolism,s.memory_days};
}
eco_system::Species species(const eco_sim_species& s){
    eco_system::Species r;r.id=s.id;r.prey=s.prey;r.food=s.food;r.metabolism=s.metabolism;r.thirst=s.thirst;
    r.body_capacity=s.body_capacity;r.offspring=s.offspring;r.maturity=s.maturity;r.lifespan=s.lifespan;r.breeding=s.breeding;
    r.mutation=s.mutation;r.browse_mask=s.browse_mask;r.assimilation=s.assimilation;r.social=s.social;
    r.gestation_days=s.gestation_days;r.juvenile_food=s.juvenile_food;r.juvenile_metabolism=s.juvenile_metabolism;r.memory_days=s.memory_days;return r;
}
eco_sim_animal view(const fauna::Animal& a){
    eco_sim_animal r{a.position.x,a.position.y,a.carbon,a.nitrogen,a.energy,view(a.mother),view(a.father),a.species,a.age,a.female?1u:0u,{}};
    for(unsigned i=0;i<6;++i)for(unsigned j=0;j<2;++j)r.alleles[2*i+j]=a.genome.alleles[i][j];
    return r;
}
fauna::Animal animal(const eco_sim_animal& a){
    need(a.female<=1,"invalid sex");fauna::Animal r;r.position={a.x,a.y};r.carbon=a.carbon;r.nitrogen=a.nitrogen;r.energy=a.energy;
    r.mother=handle(a.mother);r.father=handle(a.father);r.species=a.species;r.age=a.age;r.female=a.female!=0;
    for(unsigned i=0;i<6;++i)for(unsigned j=0;j<2;++j)r.genome.alleles[i][j]=a.alleles[2*i+j];
    return r;
}
eco_sim_water view(const water::Body& b){
    return {b.capacity,b.water,b.oxygen,b.mineral_n,b.producer.carbon,b.producer.nitrogen,b.grazer.carbon,b.grazer.nitrogen,
        b.predator.carbon,b.predator.nitrogen,b.detritus.carbon,b.detritus.nitrogen,b.production,b.grazing,b.hunting,b.respiration,b.aeration};
}
water::Body body(const eco_sim_water& b){
    return {b.capacity,b.water,b.oxygen,b.mineral_n,{b.producer_c,b.producer_n},{b.grazer_c,b.grazer_n},
        {b.predator_c,b.predator_n},{b.detritus_c,b.detritus_n},b.production,b.grazing,b.hunting,b.respiration,b.aeration};
}
}
extern "C" {
uint32_t eco_sim_abi(void){return 1;}
const char* eco_sim_error(void){return error_text;}
int32_t eco_sim_default_species(eco_sim_species* out){return guard([&]{need(out,"null output");*out=view(eco_system::Species{});});}
int32_t eco_sim_default_strain(eco_sim_strain* out){return guard([&]{
    need(out,"null output");eco_system::Strain s;*out={s.id,s.transmission,s.recovery,s.immunity_days,s.virulence,s.shedding,s.decay,s.environmental};
});}
int32_t eco_sim_default_animal(eco_sim_animal* out){return guard([&]{need(out,"null output");*out=view(fauna::Animal{});});}
int32_t eco_sim_default_water(eco_sim_water* out){return guard([&]{need(out,"null output");*out=view(water::Body{});});}
int32_t eco_sim_from_land(const void* data,uint64_t n,uint64_t cap,eco_sim** out){return guard([&]{
    need(out,"null output");auto limit=capacity(cap);auto terrain=land::Landscape::load(payload(data,n,eco::wire::Kind::landscape));
    auto h=std::make_unique<eco_sim>();h->resident=std::make_unique<eco_system::Ecosystem>(std::move(terrain),limit);*out=h.release();
});}
int32_t eco_sim_atlas_from_land(const void* data,uint64_t n,uint64_t cap,const char* scratch,eco_sim** out){return guard([&]{
    need(out,"null output");auto limit=capacity(cap);auto dir=path(scratch);need(std::filesystem::is_directory(dir),"invalid scratch");
    auto source=land::Landscape::load(payload(data,n,eco::wire::Kind::landscape));
    need(source.day()==0,"atlas initialization requires day zero");stream::Atlas terrain(source.config());
    for(const auto& e:source.species())terrain.register_species(e.second);
    for(const auto& e:source.weather_regions())terrain.schedule_weather(e.second);
    for(const auto& e:source.cells())terrain.insert(e.first,e.second);
    auto h=std::make_unique<eco_sim>();h->atlas=std::make_unique<stream::CoupledAtlas>(std::move(terrain),dir,limit);*out=h.release();
});}
int32_t eco_sim_load(const void* data,uint64_t n,eco_sim** out){return guard([&]{
    need(out,"null output");auto h=std::make_unique<eco_sim>();
    h->resident=std::make_unique<eco_system::Ecosystem>(eco_system::Ecosystem::load(payload(data,n,eco::wire::Kind::ecosystem)));*out=h.release();
});}
int32_t eco_sim_open_catalog(const char* catalog,const char* scratch,uint32_t paged,uint32_t cache,eco_sim** out){return guard([&]{
    need(out&&paged<=1&&cache<=1024,"invalid catalog argument");auto h=std::make_unique<eco_sim>();
    h->atlas=std::make_unique<stream::CoupledAtlas>(stream::CoupledAtlas::open_catalog(path(catalog),path(scratch),paged!=0,cache));*out=h.release();
});}
void eco_sim_destroy(eco_sim* h){delete h;}
int32_t eco_sim_get_clock(const eco_sim* h,uint64_t* revision,uint64_t* day,uint64_t* cells,uint64_t* individuals){return guard([&]{
    need(h&&revision&&day&&cells&&individuals,"null clock argument");
    *revision=h->revision;*day=h->atlas?h->atlas->terrain().day():h->resident->land().day();
    *cells=h->atlas?h->atlas->terrain().cell_count():h->resident->land().cells().size();*individuals=h->population().size();
});}
int32_t eco_sim_get_info(const eco_sim* h,eco_sim_info* out){return guard([&]{
    need(h&&out,"null info argument");auto t=h->atlas?h->atlas->totals():h->resident->totals();
    eco_sim_info v{};v.revision=h->revision;v.water=t.water;v.carbon=t.carbon;v.nitrogen=t.nitrogen;v.individuals=h->population().size();
    if(h->atlas){const auto& a=*h->atlas;v.mode=ECO_SIM_ATLAS;v.day=a.terrain().day();v.cells=a.terrain().cell_count();
        v.aggregated=a.aggregate_count();v.stored_chunks=a.terrain().stored_chunks();v.resident_chunks=a.terrain().resident_chunks();
        v.paged_water=a.water_is_paged();v.paged_fauna=a.fauna_is_paged();}
    else{v.day=h->resident->land().day();v.cells=h->resident->land().cells().size();}
    *out=v;
});}
int32_t eco_sim_read_flux(const eco_sim* h,uint64_t rev,eco_sim_flux* out){return guard([&]{
    current(h,rev);need(out,"null output");const auto& f=h->atlas?h->atlas->flux():h->resident->flux();
    const auto& l=f.land;const auto& a=f.aquatic;
    *out={l.precipitation,l.evaporation,l.transpiration,l.overflow,l.fire_water,l.assimilation,l.respiration,l.combustion,l.nitrogen_emission,
        a.carbon_in,a.carbon_out,a.water_out,a.nitrogen_out,a.oxygen_in,a.oxygen_out,
        f.drinking,f.respiration,f.births,f.deaths,f.predation,f.new_infections,f.groups,f.fissions,f.fusions};
});}
int32_t eco_sim_read_infection(const eco_sim* h,uint64_t rev,eco_sim_handle id,uint32_t strain,uint32_t* remaining,uint32_t* immune){return guard([&]{
    current(h,rev);need(strain&&remaining&&immune,"invalid infection query");
    const auto key=handle(id);const auto s=h->atlas?h->atlas->state(key):h->resident->state(key);
    auto it=s.infections.find(strain);*remaining=it==s.infections.end()?0:it->second.remaining;*immune=it==s.infections.end()?0:it->second.immune;
});}
int32_t eco_sim_step(eco_sim* h,uint64_t rev,uint32_t workers){return guard([&]{
    need(workers&&workers<=64,"worker limit");mutate(h,rev,[&](auto& w){w.step(workers);});
});}
int32_t eco_sim_apply_land(eco_sim* h,uint64_t rev,const eco_land_command* commands,uint64_t n){return guard([&]{
    current(h,rev);need(commands&&n&&n<=land::cell_limit,"command batch limit");std::vector<land::Command> v;v.reserve(static_cast<std::size_t>(n));
    for(uint64_t i=0;i<n;++i){const auto& c=commands[i];eco::wire::validate(eco::wire::Command{c.kind,c.x,c.y,c.species,c.carbon,c.nitrogen});
        v.push_back({static_cast<land::Command::Kind>(c.kind),{c.x,c.y},c.species,c.carbon,c.nitrogen});}
    mutate(h,rev,[&](auto& w){w.apply_land(v);});
});}
int32_t eco_sim_read_cells(const eco_sim* h,uint64_t rev,const eco_sim_coord* points,uint64_t n,eco_land_cell* out,uint8_t* present){return guard([&]{
    current(h,rev);need(n<=4096&&(!n||(points&&out&&present)),"cell read limit");if(!n)return;
    std::vector<land::Coord> p;for(uint64_t i=0;i<n;++i)p.push_back(coord(points[i]));
    std::map<land::Coord,land::Cell> loaded;const std::map<land::Coord,land::Cell>* cells;
    if(h->atlas){loaded=h->atlas->terrain().read_cells(p);cells=&loaded;}else cells=&h->resident->land().cells();
    std::vector<eco_land_cell> values(static_cast<std::size_t>(n));std::vector<uint8_t> flags(static_cast<std::size_t>(n));
    for(std::size_t i=0;i<p.size();++i){auto it=cells->find(p[i]);if(it!=cells->end()){values[i]=view(it->first,it->second);flags[i]=1;}}
    std::copy(values.begin(),values.end(),out);std::copy(flags.begin(),flags.end(),present);
});}
int32_t eco_sim_read_animals(const eco_sim* h,uint64_t rev,uint64_t offset,eco_sim_individual* out,uint64_t cap,uint64_t* written){return guard([&]{
    current(h,rev);const auto& p=h->population();need(written&&offset<=p.size()&&cap<=4096&&(!cap||out),"animal page limit");
    const auto n=std::min<uint64_t>(cap,p.size()-offset);if(!n){*written=0;return;}
    const auto handles=p.handles();std::vector<eco_sim_individual> next;next.reserve(static_cast<std::size_t>(n));
    for(uint64_t i=0;i<n;++i){auto id=handles[static_cast<std::size_t>(offset+i)];next.push_back({view(id),view(p.get(id))});}
    std::copy(next.begin(),next.end(),out);*written=n;
});}
int32_t eco_sim_read_animal(const eco_sim* h,uint64_t rev,eco_sim_handle id,eco_sim_animal* out){return guard([&]{
    current(h,rev);need(out,"null output");*out=view(h->population().get(handle(id)));
});}
int32_t eco_sim_read_water(const eco_sim* h,uint64_t rev,uint32_t id,eco_sim_water* out){return guard([&]{
    current(h,rev);need(out,"null output");*out=view(h->atlas?h->atlas->water_body(id):h->resident->waters().bodies().at(id));
});}
int32_t eco_sim_register_species(eco_sim* h,uint64_t rev,const eco_sim_species* s){return guard([&]{
    need(s,"null species");auto v=species(*s);mutate(h,rev,[&](auto& w){w.register_species(v);});
});}
int32_t eco_sim_register_strain(eco_sim* h,uint64_t rev,const eco_sim_strain* s){return guard([&]{
    need(s,"null strain");eco_system::Strain v{s->id,s->transmission,s->recovery,s->immunity_days,s->virulence,s->shedding,s->decay,s->environmental};
    mutate(h,rev,[&](auto& w){w.register_strain(v);});
});}
int32_t eco_sim_spawn(eco_sim* h,uint64_t rev,const eco_sim_animal* a,eco_sim_handle* out){return guard([&]{
    need(a&&out,"null animal argument");auto v=animal(*a);fauna::Handle id;
    mutate(h,rev,[&](auto& w){id=w.spawn(v);});*out=view(id);
});}
int32_t eco_sim_infect(eco_sim* h,uint64_t rev,eco_sim_handle a,uint32_t strain){return guard([&]{mutate(h,rev,[&](auto& w){w.infect(handle(a),strain);});});}
int32_t eco_sim_barrier(eco_sim* h,uint64_t rev,eco_sim_coord p,uint32_t cost){return guard([&]{mutate(h,rev,[&](auto& w){w.set_barrier(coord(p),cost);});});}
int32_t eco_sim_route(eco_sim* h,uint64_t rev,uint32_t s,eco_sim_coord a,eco_sim_coord b){return guard([&]{mutate(h,rev,[&](auto& w){w.set_route(s,coord(a),coord(b));});});}
int32_t eco_sim_add_water(eco_sim* h,uint64_t rev,uint32_t id,const eco_sim_water* b){return guard([&]{
    need(b,"null water body");auto v=body(*b);mutate(h,rev,[&](auto& w){w.add_water_body(id,v);});
});}
int32_t eco_sim_connect_water(eco_sim* h,uint64_t rev,uint32_t s,uint32_t t,uint32_t f){return guard([&]{mutate(h,rev,[&](auto& w){w.connect_water({s,t,f});});});}
int32_t eco_sim_water_port(eco_sim* h,uint64_t rev,eco_sim_coord p,uint32_t id,uint32_t f){return guard([&]{mutate(h,rev,[&](auto& w){w.set_water_port(coord(p),id,f);});});}
int32_t eco_sim_focus(eco_sim* h,uint64_t rev,const eco_sim_coord* p,uint64_t n,uint64_t budget){return guard([&]{
    need(n<=64&&budget<=65536&&(!n||p),"focus limit");std::vector<land::Coord> v;for(uint64_t i=0;i<n;++i)v.push_back(coord(p[i]));
    mutate_atlas(h,rev,[&](auto& w){w.focus(v,static_cast<std::size_t>(budget));});
});}
int32_t eco_sim_page_water(eco_sim* h,uint64_t rev,uint32_t enabled){return guard([&]{need(enabled<=1,"paging flag");mutate_atlas(h,rev,[&](auto& w){w.set_paged_water(enabled!=0);});});}
int32_t eco_sim_page_fauna(eco_sim* h,uint64_t rev,uint32_t enabled,uint32_t cache){return guard([&]{
    need(enabled<=1&&cache<=1024&&(!enabled||cache),"paging limit");mutate_atlas(h,rev,[&](auto& w){w.set_paged_fauna(enabled!=0,cache);});
});}
int32_t eco_sim_focus_cohorts(eco_sim* h,uint64_t rev,const eco_sim_coord* p,uint64_t n,uint32_t radius,
        uint32_t minimum_group,uint32_t days,uint32_t tolerance,uint32_t workers,eco_sim_cohort_audit* out){return guard([&]{
    current(h,rev);need(bool(h->atlas),"atlas operation required");
    need(out&&n&&n<=64&&p&&minimum_group>=2&&minimum_group<=fauna::population_limit&&workers&&workers<=64&&days&&days<=30&&tolerance<=2000,"cohort audit limits");
    const auto work=h->atlas->terrain().cell_count()+h->population().capacity();
    need(!work||days<=16777216u/(2u*work),"cohort audit work budget");
    std::vector<land::Coord> interests;for(uint64_t i=0;i<n;++i)interests.push_back(coord(p[i]));
    eco_sim_cohort_audit value{};
    static_assert(static_cast<unsigned>(eco::scaling::CohortMetric::count)==12,"audit ABI metric count");
    mutate_atlas(h,rev,[&](auto& w){
        auto a=w.focus_cohorts(interests,radius,minimum_group,days,tolerance,workers);
        std::copy(a.worst_permille.begin(),a.worst_permille.end(),value.worst_permille);
        value.first_exceeded_day=a.first_exceeded_day;value.candidate_failed=a.candidate_failed;value.accepted=a.accepted()&&!a.candidate_failed;
    });
    *out=value;
});}
int32_t eco_sim_promote(eco_sim* h,uint64_t rev){return guard([&]{mutate_atlas(h,rev,[&](auto& w){w.promote_cohorts();});});}
int32_t eco_sim_digest(const eco_sim* h,uint64_t rev,uint64_t* out){return guard([&]{
    current(h,rev);need(out,"null digest");*out=h->atlas?h->atlas->digest():eco::wire::fnv1a64(h->resident->save());
});}
int32_t eco_sim_replay(eco_sim* h,uint64_t rev,const void* data,uint64_t n,uint32_t workers){return guard([&]{
    current(h,rev);need(data&&n<=eco::wire::journal_limit+eco::wire::header_size&&workers&&workers<=64,"invalid journal argument");
    auto kind=h->atlas?eco::wire::Kind::atlas_commands:eco::wire::Kind::ecosystem_commands;
    auto j=eco::wire::decode_journal({static_cast<const char*>(data),static_cast<std::size_t>(n)},kind);
    const auto day=h->atlas?h->atlas->terrain().day():h->resident->land().day();
    const auto digest=h->atlas?h->atlas->digest():eco::wire::fnv1a64(h->resident->save());
    need(j.initial_day==day&&j.initial_digest==digest,"journal base mismatch");
    uint64_t steps=0;for(const auto& r:j.records)if(r.operation==eco::wire::Operation::step)++steps;
    const auto cells=h->atlas?h->atlas->terrain().cell_count():h->resident->land().cells().size();
    // Births may increase population up to its configured capacity.
    const auto work=cells+h->population().capacity();
    need(!work||steps<=16777216u/work,"journal work budget");
    mutate(h,rev,[&](auto& world){
        using W=std::decay_t<decltype(world)>;
        static_assert(std::is_nothrow_move_assignable<W>::value,"atomic publication requires noexcept move");
        auto staged=world.clone();
        for(const auto& r:j.records){
            if(r.operation==eco::wire::Operation::step){staged.step(workers);continue;}
            std::vector<land::Command> batch;batch.reserve(r.commands.size());
            for(const auto& c:r.commands)batch.push_back({static_cast<land::Command::Kind>(c.kind),{c.x,c.y},c.species,c.carbon,c.nitrogen});
            staged.apply_land(batch);
        }
        world=std::move(staged);
    });
});}
int32_t eco_sim_save(const eco_sim* h,uint64_t rev,void* out,uint64_t cap,uint64_t* n){return guard([&]{
    current(h,rev);need(h->resident&&n,"resident save required");auto bytes=eco::wire::encode(eco::wire::Kind::ecosystem,h->resident->save());
    *n=bytes.size();if(!out)return;if(cap<bytes.size())throw Buffer{};std::memcpy(out,bytes.data(),bytes.size());
});}
int32_t eco_sim_save_catalog(const eco_sim* h,uint64_t rev,const char* directory,uint32_t paged){return guard([&]{
    current(h,rev);need(h->atlas&&paged<=1,"atlas save required");auto dir=path(directory);
    if(paged)h->atlas->save_paged_catalog(dir);else h->atlas->save_catalog(dir);
});}
}
