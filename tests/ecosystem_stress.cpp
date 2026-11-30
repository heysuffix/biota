#include <eco/ecosystem.hpp>
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
using namespace eco;
ecosystem::Ecosystem scenario() {
    landscape::Config config;
    config.seed=42; config.rain=20; config.evaporation=10; config.ignition=0;
    landscape::Landscape land(config);
    landscape::Species plant; plant.id=1; plant.growth=50; plant.seed_rate=0;
    land.register_species(plant);
    for(int y=0;y<256;++y)for(int x=0;x<256;++x) {
        landscape::Cell cell;cell.surface=3000;cell.mineral_n=1000;cell.cohorts.push_back({1,1000,100});
        land.insert({x,y},std::move(cell));
    }
    ecosystem::Ecosystem result(std::move(land),110000);
    ecosystem::Species prey;prey.id=1;prey.food=10;prey.metabolism=3;prey.thirst=2;prey.breeding=0;prey.social=10;
    result.register_species(prey);
    auto predator=prey;predator.id=2;predator.prey=1;predator.browse_mask=0;predator.social=0;result.register_species(predator);
    result.register_strain({1,50,3,10,1,30,100,100});
    for(int i=0;i<100000;++i) {
        fauna::Animal a;a.species=i%20?1:2;a.female=i%2;a.age=30;a.carbon=200;a.nitrogen=20;a.energy=500;
        a.position={std::int64_t(i%256)*1024+512,std::int64_t((i/256)%256)*1024+512};
        auto h=result.spawn(a);if(i%1000==0)result.infect(h,1);
    }
    aquatic::Body body;body.capacity=10000;body.water=4000;body.oxygen=3000;body.mineral_n=100;body.producer={200,20};body.grazer={100,10};
    result.add_water_body(1,body);result.add_water_body(2,body);result.connect_water({1,2,100});result.set_water_port({0,0},1,100);
    return result;
}
}
int main() {
    try {
        auto a=scenario(),b=scenario();
        auto start=std::chrono::steady_clock::now();
        for(int i=0;i<3;++i)a.step(1);
        auto single=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        start=std::chrono::steady_clock::now();
        for(int i=0;i<3;++i)b.step(4);
        auto parallel=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        if(a.state_image()!=b.state_image())throw std::runtime_error("large replay mismatch");
        std::cout<<"65536 cells, 100000 initial animals, 3 days: 1 worker "<<single<<" s, 4 workers "<<parallel<<" s, survivors "<<a.population().size()<<'\n';
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
