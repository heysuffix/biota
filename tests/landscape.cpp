#include "eco/landscape.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace eco::landscape;
namespace {
void check(bool value,const char* message) { if (!value) throw std::runtime_error(message); }
template<class F> void rejects(F&& f,const char* message) {
    bool failed=false; try { f(); } catch (const std::exception&) { failed=true; }
    check(failed,message);
}
Config dry() { Config c; c.rain=0; c.evaporation=0; c.ignition=0; c.spread=0; c.seasonal_amplitude=0; return c; }
Species plant(SpeciesId id) {
    Species s; s.id=id; s.growth=0; s.seed_rate=0; s.senescence=0; s.seasonal=0; s.seed_decay=0; return s;
}
Cell soil() { Cell c; c.surface=1000; c.mineral_n=1000; c.permeability=0; return c; }
void balanced(Landscape& w,unsigned workers=1) {
    const auto b=w.totals(); w.step(workers); const auto a=w.totals(); const auto f=w.flux();
    check(b.water+f.precipitation==a.water+f.evaporation+f.transpiration+f.overflow+f.fire_water,"water ledger");
    check(b.carbon+f.assimilation==a.carbon+f.respiration+f.combustion,"carbon ledger");
    check(b.nitrogen==a.nitrogen+f.nitrogen_emission,"nitrogen ledger");
}
void bounds_and_topology() {
    Config bad; bad.year_days=0; rejects([&]{Landscape x(bad);},"invalid config accepted");
    Landscape w(dry()); auto s=plant(11); w.register_species(s);
    rejects([&]{w.register_species(s);},"duplicate species accepted");
    s.id=12; s.water_cost=1001; rejects([&]{w.register_species(s);},"invalid trait accepted");
    Cell invalid; invalid.mineral_n=std::numeric_limits<Amount>::max(); rejects([&]{w.insert({0,0},invalid);},"unbounded stock");
    invalid=soil(); invalid.cohorts=std::vector<Cohort>{{99,100,10}}; rejects([&]{w.insert({0,0},invalid);},"unknown species accepted");
    invalid.cohorts=std::vector<Cohort>{{11,100,10},{11,100,10}}; rejects([&]{w.insert({0,0},invalid);},"duplicate cohort accepted");
    const auto lo=std::numeric_limits<std::int32_t>::min(),hi=std::numeric_limits<std::int32_t>::max();
    auto high=soil(); high.elevation=20; auto low=soil(); low.surface=0;
    w.insert({lo,0},high); w.insert({lo+1,0},low); w.insert({hi,0},high); w.insert({-5,-6},soil());
    rejects([&]{w.insert({lo,0},low);},"duplicate cell accepted");
    balanced(w,4); check(w.cell({lo+1,0}).surface>0 && w.cell({hi,0}).surface==high.surface,"sealed holes or integer edge wrapping");
    check(w.cells().size()==4,"unexpected topology expansion");
    rejects([&]{w.step(0);},"invalid worker count accepted");
    auto key=random_key(9,7,{-4,3},11,1);
    check(key==random_key(9,7,{-4,3},11,1) && key!=random_key(9,7,{-4,3},11,2) && key!=random_key(9,8,{-4,3},11,1),"keyed stream");
}
void climate_and_water() {
    auto cfg=dry(); cfg.rain=800; cfg.evaporation=30; cfg.mean_temperature=0;
    Landscape w(cfg); Cell c; c.surface_capacity=10000; c.groundwater_capacity=10000; c.permeability=200;
    c.temperature_offset=-300; w.insert({0,0},c); c.temperature_offset=300; w.insert({1,0},c);
    balanced(w,2); check(w.cell({0,0}).snow>0 && w.cell({1,0}).snow==0 && w.cell({1,0}).groundwater>0,"local microclimate");
    check(w.temperature({0,0})<0 && w.temperature({1,0})>0,"temperature query");
    check(w.flux().precipitation==w.precipitation({0,0},1)+w.precipitation({1,0},1),"forcing query matches ledger");
    Landscape weather(cfg); c=soil();
    for(int x=-17;x<=17;++x) weather.insert({x,0},c);
    for(int x=-17;x<17;++x) {
        const auto a=weather.precipitation({x,0},19),b=weather.precipitation({x+1,0},19);
        check((a>b?a-b:b-a)<=60,"storm discontinuity across lattice boundary");
    }
    cfg=dry(); cfg.mean_temperature=300; Landscape melt(cfg); c=soil(); c.snow=900; c.surface=0; c.permeability=200; melt.insert({0,0},c);
    balanced(melt); check(melt.cell({0,0}).snow==0 && melt.cell({0,0}).groundwater>0,"snowmelt infiltration");
    Landscape flow(dry()); c=soil(); c.elevation=100; c.groundwater=800; flow.insert({0,0},c); c.elevation=0; c.surface=0; c.groundwater=0; c.mineral_n=0; flow.insert({1,0},c);
    balanced(flow,2); check(flow.cell({1,0}).surface>0 && flow.cell({1,0}).groundwater>0 && flow.cell({1,0}).mineral_n>0,"runoff, groundwater and nitrogen transport");
    auto wet=dry(); wet.rain=1000000; Landscape overflow(wet); c=soil(); c.surface_capacity=1000; c.groundwater_capacity=0; overflow.insert({0,0},c);
    balanced(overflow); check(overflow.flux().overflow>0 && overflow.cell({0,0}).surface<=1000,"overflow ledger");
    Landscape decomposition(dry()); c=soil(); c.litter_c=10000; c.litter_n=500; decomposition.insert({0,0},c);
    balanced(decomposition); check(decomposition.flux().respiration>0 && decomposition.cell({0,0}).mineral_n>1000,"decomposition and mineralization");
}
void vegetation() {
    Landscape w(dry()); auto a=plant(1); a.growth=100; a.water_cost=1000; a.nitrogen_cost=1000; a.shade_tolerance=0; w.register_species(a);
    auto b=a; b.id=2; w.register_species(b); auto canopy=plant(3); canopy.layer=3; canopy.opacity=1000; w.register_species(canopy);
    Cell c=soil(); c.cohorts=std::vector<Cohort>{{1,100,10},{2,100,10}}; c.surface=100; c.mineral_n=100; w.insert({0,0},c);
    c.cohorts.push_back({3,canopy.capacity,100}); w.insert({3,0},c);
    balanced(w,2);
    check(w.cell({0,0}).cohorts[0].carbon==150 && w.cell({0,0}).cohorts[1].carbon==150,"fair simultaneous resource allocation");
    check(w.cell({3,0}).cohorts[0].carbon==100 && w.cell({3,0}).cohorts[1].carbon==100,"canopy shade");
    check(w.cell({0,0}).surface==0 && w.cell({0,0}).mineral_n==0,"exact uptake");
    Landscape aging(dry()); a=plant(1); a.lifespan=2; a.maturity=1; aging.register_species(a); c=soil(); c.cohorts=std::vector<Cohort>{{1,1000,100,1,0}}; aging.insert({0,0},c);
    balanced(aging); check(aging.cell({0,0}).cohorts.empty() && aging.cell({0,0}).litter_c==1000 && aging.cell({0,0}).litter_n==100,"senescence returns stocks");
    auto seasonal=dry(); seasonal.seasonal_amplitude=100; seasonal.year_days=4; Landscape growth(seasonal);
    a=plant(1); a.growth=100; a.seasonal=1000; a.water_cost=0; a.nitrogen_cost=0; growth.register_species(a); c=soil(); c.cohorts=std::vector<Cohort>{{1,100,10}}; growth.insert({0,0},c);
    balanced(growth); check(growth.flux().assimilation==100,"summer growth"); balanced(growth); check(growth.flux().assimilation==50,"midseason growth"); balanced(growth); check(growth.flux().assimilation==0,"winter dormancy");
}
void seeds() {
    Landscape w(dry()); auto a=plant(1); a.seed_rate=500; a.dispersal=1000; a.maturity=0; a.nitrogen_cost=100; a.establishment=20; w.register_species(a);
    auto b=a; b.id=2; b.seed_rate=0; b.seed_decay=100; w.register_species(b);
    Cell c=soil(); c.cohorts=std::vector<Cohort>{{1,1000,200}}; c.seeds=std::vector<SeedBank>{{2,100,20}}; w.insert({0,0},c); w.insert({1,0},soil());
    balanced(w); check(w.cell({0,0}).cohorts.size()==2,"recruitment in occupied layer");
    check(w.cell({0,0}).cohorts[0].carbon==500,"reproductive allocation");
    const auto seed_count=[](const Landscape& x){Amount n=0;for(const auto& e:x.cells())for(const auto& p:e.second.seeds)if(p.species==1)n+=p.carbon;return n;};
    check(seed_count(w)==500,"seed dispersal conserves carbon");
    Landscape tiny(dry()); tiny.register_species(b); c=soil(); c.seeds=std::vector<SeedBank>{{2,1,1}}; tiny.insert({0,0},c);
    balanced(tiny); check(tiny.cell({0,0}).seeds.empty() && tiny.cell({0,0}).litter_c==1,"small seed stock decays");
    for(int i=0;i<10;++i) balanced(w,2);
    check(!w.cell({1,0}).cohorts.empty(),"neighbor recruitment");
    Landscape cap(dry()); c=soil(); for(unsigned i=1;i<=33;++i){auto s=plant(i);cap.register_species(s);if(i<=32)c.cohorts.push_back({i,100,10});else c.seeds.push_back({i,100,20});}
    cap.insert({0,0},c); balanced(cap); check(cap.cell({0,0}).cohorts.size()==32 && !cap.cell({0,0}).seeds.empty(),"finite recruitment capacity");
}
void fire_and_disease() {
    auto cfg=dry(); cfg.spread=1000; Landscape w(cfg); auto a=plant(1); a.flammability=700; w.register_species(a);
    Cell c=soil(); c.surface=0; c.cohorts=std::vector<Cohort>{{1,1000,100}}; c.seeds=std::vector<SeedBank>{{1,100,10}}; c.litter_c=100; c.litter_n=30;
    // Four burning neighbors produce a certain dry-cell spread trial.
    for (auto p:std::vector<Coord>{{0,0},{0,1},{0,-1},{-1,0},{1,0}}) w.insert(p,c);
    using K=Command::Kind;
    w.apply({{K::ignite,{0,1}},{K::ignite,{0,-1}},{K::ignite,{-1,0}},{K::ignite,{1,0}}}); balanced(w,3);
    check(w.cell({0,0}).fire==2 && w.flux().combustion>0 && w.flux().nitrogen_emission>0,"fire spread and ash ledger");
    Landscape disease(dry()); a=plant(1); a.susceptibility=1000; a.recovery=100; disease.register_species(a); auto b=plant(2); b.susceptibility=0; disease.register_species(b);
    c=soil(); c.cohorts=std::vector<Cohort>{{1,1000,100},{2,1000,100}}; disease.insert({0,0},c); disease.insert({1,0},c); disease.insert({2,0},c);
    disease.apply({{K::inoculate,{0,0},1,1000},{K::inoculate,{0,0},2,1000}}); balanced(disease,3);
    check(disease.cell({1,0}).cohorts[0].infection==1000 && disease.cell({1,0}).cohorts[1].infection==0,"species-specific susceptibility");
    check(disease.cell({2,0}).cohorts[0].infection==0 && disease.cell({0,0}).cohorts[0].infection==900,"staged transmission and recovery");
    balanced(disease); check(disease.cell({2,0}).cohorts[0].infection==1000,"next-day propagation");
}
void transaction_and_checkpoint() {
    Landscape w(dry()); auto a=plant(1); w.register_species(a); w.insert({-1,-1},soil()); w.insert({1,1},soil());
    using K=Command::Kind; auto initial=w.save();
    rejects([&]{w.apply({{K::plant,{-1,-1},1,100,20},{K::water,{1,1},0,stock_limit}});},"invalid batch accepted");
    check(w.save()==initial,"batch partial mutation");
    w.apply({{K::plant,{-1,-1},1,100,20},{K::seed,{1,1},1,100,20},{K::harvest,{-1,-1},1,25},{K::nutrients,{1,1},0,20}});
    check(w.cell({-1,-1}).cohorts[0].carbon==75 && w.cell({-1,-1}).cohorts[0].nitrogen==15,"harvest transfer");
    auto checkpoint=w.save(); auto restored=Landscape::load(checkpoint);
    check(restored.save()==checkpoint && restored.digest()==w.digest(),"canonical roundtrip");
    rejects([&]{Landscape::load(checkpoint+" ");},"trailing checkpoint bytes accepted");
    rejects([&]{Landscape::load(checkpoint.substr(0,checkpoint.size()-4));},"truncated checkpoint accepted");
    auto malformed=checkpoint; malformed.replace(0,10,"INVALID  1"); rejects([&]{Landscape::load(malformed);},"bad magic accepted");
    rejects([&]{Landscape::load("ECO-LAND 1\n0 1 360 180 120 0 0 0 0\n65\n");},"oversized species registry accepted");
    for(int i=0;i<30;++i){balanced(w); balanced(restored,4); check(w.save()==restored.save(),"checkpoint continuation divergence");}
    // Use a seed reservoir to exercise the hard element cap without decomposing litter.
    a=plant(1); a.growth=100; a.water_cost=0; a.nitrogen_cost=0;
    Landscape tight(dry()); tight.register_species(a);
    Cell c=soil(); c.cohorts=std::vector<Cohort>{{1,100,0}}; c.surface=0; c.seeds=std::vector<SeedBank>{{1,stock_limit-100,0}}; tight.insert({0,0},c);
    auto old=tight.save(); rejects([&]{tight.step(2);},"resource cap did not reject"); check(tight.save()==old && tight.day()==0,"failed step changed state");
}
Landscape scenario(int size,bool reverse) {
    Config cfg; cfg.seed=1337; cfg.rain=150; cfg.evaporation=25; cfg.ignition=4; cfg.spread=400;
    Landscape w(cfg); for(unsigned id=1;id<=6;++id){Species s; s.id=id; s.layer=(id-1)%4; s.capacity=10000; s.growth=40+id*10; s.seed_rate=30; s.maturity=3; s.senescence=3; w.register_species(s);}
    for(int j=0;j<size*size;++j){int k=reverse?size*size-1-j:j; Coord p{k%size-size/2,k/size-size/2}; Cell c=soil(); c.elevation=(k*17)%150; c.permeability=200; c.groundwater=500; c.litter_c=200; c.litter_n=20; c.cohorts=std::vector<Cohort>{{1,500,60},{2,600,75},{5,300,30}}; if(k%7==0)c.seeds=std::vector<SeedBank>{{3,100,20}}; w.insert(p,c);}
    return w;
}
void randomized_budgets() {
    // Vary the forcing, stock sizes, local terrain and cohort traits without a mutable RNG stream.
    for (unsigned seed=1;seed<=32;++seed) {
        Config cfg; cfg.seed=seed; cfg.rain=seed*17; cfg.evaporation=seed*3; cfg.ignition=seed;
        Landscape w(cfg);
        for (unsigned id=1;id<=8;++id) {
            Species p; p.id=id; p.layer=id%4; p.growth=id*23; p.seed_rate=id*11; p.seed_decay=id*7;
            p.maturity=2; p.water_cost=id*70; p.nitrogen_cost=id*35; p.senescence=id; w.register_species(p);
        }
        for (int y=-3;y<4;++y) for(int x=-3;x<4;++x) {
            const auto r=random_key(seed,0,{x,y},0,19);
            if (r%11==0) continue;
            Cell c=soil(); c.elevation=static_cast<int>(r%1000); c.temperature_offset=static_cast<int>(r%601)-300;
            c.surface=r%5000; c.groundwater=r%3000; c.snow=r%300; c.permeability=static_cast<unsigned>(r%1001);
            c.cohorts=std::vector<Cohort>{{1,100+r%300,40},{4,200+r%500,90},{8,300+r%500,100}}; c.seeds=std::vector<SeedBank>{{2,40+r%200,70}};
            w.insert({x,y},c);
        }
        for (unsigned d=0;d<35;++d) balanced(w,d%2?3:1);
        check(Landscape::load(w.save()).digest()==w.digest(),"randomized checkpoint");
    }
}
void replay_and_stress() {
    auto a=scenario(20,false), b=scenario(20,true), c=Landscape::load(a.save());
    check(a.save()==b.save(),"insertion order affects state");
    for(int day=0;day<60;++day){balanced(a,1);balanced(b,2);balanced(c,8);check(a.save()==b.save() && a.save()==c.save(),"worker count affects replay");}
    auto stress=scenario(64,false); const auto start=std::chrono::steady_clock::now();
    for(int day=0;day<30;++day)balanced(stress,4);
    const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    std::cout<<"4096 cells, 30 days, 4 workers: "<<seconds<<" s, digest "<<stress.digest()<<'\n';
}
}
void maximum_grid() {
    auto a=scenario(256,false), b=Landscape::load(a.save());
    check(a.cells().size()==cell_limit,"maximum grid fixture");
    rejects([&]{a.insert({1000,1000},soil());},"cell limit exceeded");
    auto start=std::chrono::steady_clock::now();
    for(int day=0;day<5;++day)balanced(a,1);
    auto single=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    start=std::chrono::steady_clock::now();
    for(int day=0;day<5;++day)balanced(b,4);
    auto multi=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    check(a.save()==b.save(),"maximum grid replay mismatch");
    std::cout<<"65536 cells, 5 days: 1 worker "<<single<<" s, 4 workers "<<multi<<" s, digest "<<a.digest()<<'\n';
}
int main(int argc,char** argv) {
    try { if(argc==2 && std::string(argv[1])=="--large") { maximum_grid(); return 0; } bounds_and_topology(); climate_and_water(); vegetation(); seeds(); fire_and_disease(); transaction_and_checkpoint(); randomized_budgets(); replay_and_stress(); }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Landscape tests passed\n";
}
