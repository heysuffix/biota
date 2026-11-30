#include <eco/landscape.hpp>
#include <iostream>
#include <stdexcept>
using namespace eco::landscape;
namespace {
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
void fire(){Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;cfg.spread=0;Landscape w(cfg);Species p;p.id=1;p.flammability=0;p.growth=100;p.senescence=0;p.seed_rate=0;p.water_cost=0;p.nitrogen_cost=0;p.seasonal=0;p.pioneer_affinity=1000;w.register_species(p);p.id=2;p.pioneer_affinity=-1000;w.register_species(p);Cell c;c.fire=3;c.surface=5000;c.cohorts={{1,100,10},{2,100,10}};w.insert({0,0},c);for(int i=0;i<4;++i)w.step();auto x=w.cell({0,0});check(x.fire_count==1&&x.last_burn==3,"disturbance mosaic");check(x.cohorts[0].carbon>x.cohorts[1].carbon,"pioneer advantage");auto image=w.save();check(image.find("ECO-LAND 3")==0&&Landscape::load(image).save()==image,"disturbance persistence");}
void plasticity(){Config cfg;cfg.mean_temperature=350;cfg.seasonal_amplitude=0;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;Landscape w(cfg);Species p;p.id=1;p.max_temperature=300;p.growth=100;p.senescence=0;p.water_cost=0;p.nitrogen_cost=0;p.seed_rate=0;p.acclimation_limit=100;p.acclimation_rate=500;w.register_species(p);p.id=2;p.acclimation_limit=0;p.acclimation_rate=0;w.register_species(p);Cell c;c.surface=5000;c.cohorts={{1,500,50},{2,500,50}};w.insert({0,0},c);for(int i=0;i<10;++i)w.step();auto x=w.cell({0,0});check(x.cohorts[0].thermal_offset==50&&x.cohorts[0].carbon>x.cohorts[1].carbon,"thermal acclimation");auto b=Landscape::load(w.save());w.step(1);b.step(2);check(w.save()==b.save(),"acclimation replay");}
}
int main(){try{fire();plasticity();std::cout<<"succession regression passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
