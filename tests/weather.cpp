#include <eco/landscape.hpp>
#include <iostream>
#include <stdexcept>
using namespace eco::landscape;
namespace {
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
void run(){Config cfg;cfg.rain=100;cfg.evaporation=0;cfg.ignition=0;Landscape a(cfg);Cell high;high.elevation=100;high.surface_capacity=500;high.surface=500;high.permeability=0;Cell low=high;low.elevation=0;low.surface_capacity=5000;low.surface=0;a.insert({0,0},high);a.insert({1,0},low);WeatherRegion e;e.id=1;e.min={0,0};e.max={0,0};e.first_day=1;e.last_day=2;e.forcing={4000,100,1000,0};a.schedule_weather(e);check(a.weather({0,0},1).wind_x==1000&&a.weather({1,0},1).wind_x==0&&a.weather({0,0},3).rain_factor==1000,"forcing bounds");auto image=a.save();check(image.find("ECO-LAND 2")==0,"versioned weather");auto b=Landscape::load(image);check(b.save()==image,"weather persistence");for(int i=0;i<5;++i){auto before=a.totals();a.step(1);b.step(4);auto f=a.flux();check(before.water+f.precipitation==a.totals().water+f.evaporation+f.transpiration+f.overflow+f.fire_water,"flood water balance");check(a.save()==b.save(),"weather replay");}check(a.cell({1,0}).surface>0,"downstream flood routing");}
void wind(){unsigned east=0,west=0;for(unsigned seed=1;seed<=100;++seed){Config cfg;cfg.seed=seed;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;Landscape a(cfg);Species p;p.id=1;p.growth=0;p.senescence=0;p.maturity=0;p.seed_rate=100;p.dispersal=1000;a.register_species(p);for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){Cell c;c.surface=5000;if(!x&&!y)c.cohorts.push_back({1,1000,100});a.insert({x,y},c);}WeatherRegion e;e.id=1;e.min={-1,-1};e.max={1,1};e.first_day=1;e.last_day=1;e.forcing.wind_x=1000;a.schedule_weather(e);a.step();east+=!a.cell({1,0}).seeds.empty();west+=!a.cell({-1,0}).seeds.empty();}check(east>20&&west==0,"directional wind transport");}
}
int main(){try{run();wind();std::cout<<"weather regression passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
