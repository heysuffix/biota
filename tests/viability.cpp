#include <eco/ecosystem.hpp>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
ecosystem::Ecosystem scenario(std::uint64_t seed){
    landscape::Config cfg;cfg.seed=seed;cfg.rain=500;cfg.evaporation=80;cfg.ignition=0;cfg.spread=0;
    landscape::Landscape land(cfg);landscape::Species grass;grass.id=1;grass.growth=250;grass.senescence=3;grass.seed_rate=10;grass.water_cost=50;grass.nitrogen_cost=20;land.register_species(grass);
    for(int y=0;y<12;++y)for(int x=0;x<12;++x){landscape::Cell c;c.surface=5000;c.mineral_n=50000;c.cohorts.push_back({1,4000,400});land.insert({x,y},c);}
    ecosystem::Ecosystem world(std::move(land),512);
    ecosystem::Species prey;prey.id=1;prey.food=20;prey.metabolism=2;prey.thirst=3;prey.body_capacity=400;prey.offspring=40;prey.lifespan=500;prey.maturity=20;prey.breeding=50;prey.gestation_days=8;prey.memory_days=30;prey.mutation=100;world.register_species(prey);
    ecosystem::Species predator=prey;predator.id=2;predator.prey=1;predator.food=20;predator.browse_mask=0;predator.metabolism=8;predator.breeding=0;world.register_species(predator);
    for(int i=0;i<32;++i){fauna::Animal a;a.species=1;a.position={((i/2)%12)*1024+512,((i/2)/12)*1024+512};a.carbon=200;a.nitrogen=20;a.energy=500;a.age=30;a.female=i%2;world.spawn(a);}
    for(int i=0;i<2;++i){fauna::Animal a;a.species=2;a.position={i*1024+512,512};a.carbon=200;a.nitrogen=20;a.energy=500;a.age=30;world.spawn(a);}
    return world;
}
void long_run(){
    for(auto seed:{11u,29u,73u}){
        auto world=scenario(seed);std::size_t births=0,predation=0,minimum=world.population().size();
        for(int day=1;day<=720;++day){auto b=world.totals();world.step();auto a=world.totals();auto f=world.flux();check(b.carbon+f.land.assimilation+f.aquatic.carbon_in==a.carbon+f.land.respiration+f.land.combustion+f.respiration+f.aquatic.carbon_out&&b.nitrogen==a.nitrogen+f.land.nitrogen_emission+f.aquatic.nitrogen_out&&b.water+f.land.precipitation==a.water+f.land.evaporation+f.land.transpiration+f.land.overflow+f.land.fire_water+f.drinking+f.aquatic.water_out,"long-run resource balance");births+=f.births;predation+=f.predation;minimum=std::min(minimum,world.population().size());
            if(day%180==0){auto saved=world.save();auto copy=ecosystem::Ecosystem::load(saved);check(copy.save()==saved,"long-run checkpoint");world=std::move(copy);}
        }
        std::cout<<"seed "<<seed<<": 720 days, survivors "<<world.population().size()<<", minimum "<<minimum<<", births "<<births<<", predation "<<predation<<'\n';
        check(births&&predation&&minimum>0,"viability fixture extinct or inactive");
    }
}
void dense_kin(){
    landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;landscape::Landscape l(cfg);l.insert({0,0},{});
    ecosystem::Ecosystem world(std::move(l),20000);ecosystem::Species s;s.id=1;s.food=0;s.metabolism=0;s.thirst=0;s.breeding=1000;world.register_species(s);
    for(int i=0;i<10000;++i){fauna::Animal a;a.species=1;a.carbon=200;a.nitrogen=20;a.energy=500;a.age=30;a.female=i%2;a.mother={20000,1};world.spawn(a);}
    world.step();check(world.population().size()==10000&&!world.flux().births,"dense sibling exclusion");
}
}
int main(){try{long_run();dense_kin();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
