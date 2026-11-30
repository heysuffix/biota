#include <eco/ecosystem.hpp>
#include <eco/chunks.hpp>
#include <iostream>
#include <stdexcept>
#include <limits>
namespace {
using namespace eco;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
template<class F>void rejects(F fn){try{fn();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid input accepted");}
void migration(){
    landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;landscape::Landscape land(cfg);
    for(int y=0;y<2;++y)for(int x=0;x<5;++x)land.insert({x,y},{});
    ecosystem::Ecosystem world(std::move(land));ecosystem::Species s;s.id=1;s.social=1;s.food=0;s.metabolism=0;s.thirst=0;s.breeding=0;world.register_species(s);
    fauna::Animal a;a.species=1;a.position={512,512};a.carbon=200;a.energy=500;auto leader=world.spawn(a);a.position.y+=1024;auto follower=world.spawn(a);
    world.step();check(world.state(follower).group==leader,"initial group");
    world.set_route(1,{4,0},{0,0});world.step();
    auto pos=[&](fauna::Handle h){auto p=fauna::tile_at(world.population().get(h).position);return landscape::Coord{p.x,p.y};};
    check(pos(leader)==landscape::Coord{1,0}&&pos(follower)==landscape::Coord{1,1},"synchronized displacement");
    world.set_barrier({2,1},1000);auto copy=ecosystem::Ecosystem::load(world.save());
    world.step(1);copy.step(4);check(world.save()==copy.save(),"coordinated replay");
    check(pos(leader)==landscape::Coord{2,0}&&pos(follower)==landscape::Coord{1,0},"safe fallback around obstruction");
    for(int i=0;i<6;++i)world.step();
    check(pos(leader)==landscape::Coord{4,0}&&pos(follower)==landscape::Coord{4,0},"group arrival");
}
void front(){
    landscape::Config cfg;cfg.ignition=0;landscape::Landscape world(cfg);streaming::Atlas atlas(cfg);
    landscape::WeatherRegion front;front.id=1;front.min={-17,-1};front.max={-16,1};front.first_day=1;front.last_day=12;front.forcing={3000,100,900,0};front.drift_x=1500;front.drift_y=-500;
    world.schedule_weather(front);atlas.schedule_weather(front);
    for(int x=-20;x<8;++x)for(int y=-7;y<=2;++y){world.insert({x,y},{});atlas.insert({x,y},{});}
    check(world.weather({-17,0},1).rain_factor==3000&&world.weather({-17,0},2).rain_factor==1000,"moving front departure");
    check(world.weather({-14,-2},3).rain_factor==3000&&world.weather({-14,1},3).rain_factor==1000,"fractional diagonal drift");
    auto restored=landscape::Landscape::load(world.save());check(restored.save()==world.save()&&world.save().find("ECO-LAND 4")==0,"front checkpoint");
    atlas.unload({-1,-1});
    for(int day=1;day<=13;++day){world.step(1);restored.step(4);atlas.step(4);check(world.save()==restored.save(),"front replay");for(const auto& e:world.cells()){auto cell=atlas.read(e.first).value();check(cell.surface==e.second.surface&&cell.snow==e.second.snow&&cell.groundwater==e.second.groundwater,"front crosses chunk seam");}}
    check(world.weather({0,-5},13).rain_factor==1000,"front expiry");
    front.id=2;front.min.x=INT32_MAX;front.max.x=INT32_MAX;rejects([&]{world.schedule_weather(front);});
    front.min.x=0;front.max.x=0;front.last_day=std::numeric_limits<std::uint64_t>::max();rejects([&]{world.schedule_weather(front);});
}
}
int main(){try{migration();front();std::cout<<"coordination and moving fronts passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
