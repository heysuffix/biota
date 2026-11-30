#include <eco/coupled_atlas.hpp>
#include <eco/state_pages.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-coupled-atlas-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temp");}~Temp(){std::error_code e;fs::remove_all(path,e);}};
template<class World>void populate(World& e){ecosystem::Species s;s.id=1;s.food=10;s.metabolism=1;s.thirst=1;s.breeding=1000;s.gestation_days=2;s.memory_days=10;s.social=20;e.register_species(s);e.register_strain({1,100,3,5,0});fauna::Animal a;a.species=1;a.position={14*1024+512,512};a.carbon=200;a.nitrogen=20;a.energy=500;a.age=30;a.female=true;auto h=e.spawn(a);a.female=false;e.spawn(a);e.infect(h,1);e.set_route(1,{18,0},{14,0});aquatic::Body b;b.water=1000;b.oxygen=200;b.mineral_n=100;b.producer={100,10};e.add_water_body(1,b);e.add_water_body(512,b);e.connect_water({1,512,200});e.set_water_port({15,0},1,500);e.set_water_port({17,0},512,500);e.set_barrier({16,1},1000);}
void run(){Temp t;landscape::Config cfg;cfg.ignition=0;landscape::Landscape land(cfg);streaming::Atlas atlas(cfg);landscape::Species p;p.id=1;land.register_species(p);atlas.register_species(p);for(int x=12;x<21;++x)for(int y=0;y<2;++y){landscape::Cell c;c.surface=5000;c.mineral_n=500;c.cohorts.push_back({1,1000,100});land.insert({x,y},c);atlas.insert({x,y},c);}ecosystem::Ecosystem reference(std::move(land),64);streaming::CoupledAtlas world(std::move(atlas),t.path,64);populate(reference);populate(world);world.focus({{14,0}},1);world.set_paged_water(true);world.set_paged_fauna(true,1);
    check(world.fauna_is_paged()&&world.population().cached_pages()<=1&&world.water_is_paged()&&world.water_body(512).water==1000,"live water pages");
    for(int i=0;i<5;++i){world.step(2);reference.step(1);check(world.materialize().save()==reference.save()&&world.water_body(512).water==reference.waters().bodies().at(512).water,"connected exact replay");}
    world.set_paged_fauna(false);check(!world.fauna_is_paged(),"resident fauna promotion");world.set_paged_fauna(true,1);
    world.set_paged_water(false);check(!world.water_is_paged()&&world.waters().bodies().size()==2,"resident promotion");world.set_paged_water(true);
    world.save_catalog(t.path/"catalog");auto copy=streaming::CoupledAtlas::open_catalog(t.path/"catalog",t.path);check(copy.materialize().save()==world.materialize().save(),"coupled catalog");world.step(1);copy.step(4);check(copy.materialize().save()==world.materialize().save(),"coupled catalog continuation");
    {std::ofstream out(t.path/"catalog"/"ecosystem.eco",std::ios::app);out<<'x';}try{(void)streaming::CoupledAtlas::open_catalog(t.path/"catalog",t.path);throw std::runtime_error("corrupt coupled catalog accepted");}catch(const std::invalid_argument&){}
    world.save_paged_catalog(t.path/"paged");
    auto pages=streaming::StatePages::open(t.path/"paged"/"state");
    check(!pages.read({streaming::StatePageKind::aquatic,0,0}).empty(),"selective aquatic catalog read");
    auto paged=streaming::CoupledAtlas::open_catalog(t.path/"paged",t.path,true,1);check(paged.fauna_is_paged()&&paged.water_is_paged(),"paged runtime restore");
    check(paged.materialize().save()==world.materialize().save(),"paged catalog replay");
    paged.step(4);world.step(1);
    check(paged.materialize().save()==world.materialize().save(),"paged catalog continuation");
    {std::ofstream out(t.path/"paged"/"state"/"page-0.eco",std::ios::app);out<<'x';}
    try{(void)streaming::CoupledAtlas::open_catalog(t.path/"paged",t.path);throw std::runtime_error("corrupt paged catalog accepted");}catch(const std::invalid_argument&){}
    auto day=world.terrain().day();auto old=world.materialize().save();try{world.step(0);throw std::runtime_error("invalid workers accepted");}catch(const std::invalid_argument&){}check(world.terrain().day()==day&&world.materialize().save()==old,"coupled rollback");
}
void rollback_water(){
    Temp t;landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;
    streaming::Atlas atlas(cfg);atlas.insert({0,0},{});
    streaming::CoupledAtlas world(std::move(atlas),t.path);
    aquatic::Body body;body.water=1000;body.mineral_n=landscape::stock_limit;body.production=0;
    world.add_water_body(1,body);world.add_water_body(512,body);world.connect_water({1,512,1000});
    world.focus({},0);world.set_paged_water(true);world.set_paged_fauna(true,1);auto snapshot=world.materialize().save();
    auto count=[&]{std::size_t n=0;for(const auto& e:fs::directory_iterator(t.path))if(e.is_directory())++n;return n;};
    auto files=count();
    try{world.add_water_body(2,body);throw std::runtime_error("paged topology mutation accepted");}catch(const std::invalid_argument&){}
    try{world.set_water_port({0,0},2,100);throw std::runtime_error("missing paged water body accepted");}catch(const std::invalid_argument&){}
    try{world.step(2);throw std::runtime_error("invalid coupled water stock accepted");}catch(const std::invalid_argument&){}
    check(world.terrain().day()==0&&world.water_is_paged()&&world.materialize().save()==snapshot&&count()==files,"coupled water rollback and revision cleanup");
}
void paged_animals(){
    Temp t;landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;
    landscape::Landscape land(cfg);streaming::Atlas atlas(cfg);
    for(int x=14;x<=18;++x){landscape::Cell c;c.surface=1000+x*100;land.insert({x,0},c);atlas.insert({x,0},c);}
    ecosystem::Ecosystem reference(std::move(land),2048);streaming::CoupledAtlas world(std::move(atlas),t.path,2048);
    ecosystem::Species s;s.id=1;s.food=0;s.thirst=0;s.metabolism=1;s.breeding=1000;s.gestation_days=2;s.social=10;s.memory_days=5;
    reference.register_species(s);world.register_species(s);
    for(unsigned i=0;i<600;++i){fauna::Animal a;a.species=1;a.position={15*1024+512,512};a.carbon=200;a.nitrogen=20;a.energy=500;a.age=30;a.female=i%2;check(reference.spawn(a)==world.spawn(a),"initial handle parity");}
    world.focus({},0);world.set_paged_fauna(true,1);
    for(int day=0;day<4;++day){reference.step(1);world.step(2);check(world.materialize().save()==reference.save()&&world.population().cached_pages()<=1&&world.cached_behavior_pages()<=1,"live fauna exact replay");}
    check(world.population().size()>600,"paged births");
    world.save_paged_catalog(t.path/"fauna");auto copy=streaming::CoupledAtlas::open_catalog(t.path/"fauna",t.path,false,1);copy.step(4);reference.step(1);
    check(copy.fauna_is_paged()&&copy.materialize().save()==reference.save(),"paged fauna restart");
}
void large(){Temp t;landscape::Config cfg;cfg.ignition=0;streaming::Atlas atlas(cfg);for(int cy=0;cy<16;++cy)for(int cx=0;cx<17;++cx){for(int y=0;y<16;++y)for(int x=0;x<16;++x){landscape::Cell c;c.surface=1000+(cx*16+x);atlas.insert({cx*16+x,cy*16+y},c);}atlas.spill({cx,cy},t.path);}streaming::CoupledAtlas world(std::move(atlas),t.path,64);ecosystem::Species s;s.id=1;s.food=0;s.metabolism=0;s.thirst=0;s.breeding=0;world.register_species(s);fauna::Animal a;a.species=1;a.position={15*1024+512,512};a.carbon=200;a.energy=500;world.spawn(a);aquatic::Body b;b.water=1000;world.add_water_body(1,b);world.set_water_port({16,0},1,100);world.set_paged_water(true);auto old=world.totals();world.step();auto now=world.totals();auto f=world.flux();check(world.terrain().cell_count()==69632&&world.terrain().day()==1&&world.population().size()==1,"large connected coupled step");check(old.water+f.land.precipitation==now.water+f.land.evaporation+f.land.transpiration+f.land.overflow+f.land.fire_water+f.drinking+f.aquatic.water_out,"large coupled water ledger");world.save_catalog(t.path/"large");auto copy=streaming::CoupledAtlas::open_catalog(t.path/"large",t.path);check(copy.terrain().cell_count()==69632&&copy.population().size()==1&&copy.totals().water==now.water,"large coupled restart");}
}
int main(){try{run();rollback_water();paged_animals();large();std::cout<<"connected coupled atlas passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
