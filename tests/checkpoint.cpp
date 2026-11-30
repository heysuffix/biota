#include <eco/ecosystem.hpp>
#include <iostream>
#include <stdexcept>

namespace {
using namespace eco;
void check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
template<class F> void rejects(F&& fn){try{fn();}catch(const std::invalid_argument&){return;}throw std::runtime_error("accepted corrupt checkpoint");}
void population(){
    fauna::Population a(8);fauna::Animal x;x.species=1;x.carbon=100;
    auto h=a.spawn(x),dead=a.spawn(x),last=a.spawn(x);a.erase(dead);a.erase(h);
    auto b=fauna::Population::restore(a.state_image());
    check(b.contains(last)&&!b.contains(h)&&!b.contains(dead),"generation restore");
    check(a.spawn(x)==b.spawn(x)&&a.spawn(x)==b.spawn(x)&&a.state_image()==b.state_image(),"free order restore");
    rejects([]{fauna::Population::restore("3 1 1\n1 0\n0 \n");});
    rejects([]{fauna::Population::restore("1000001 0 0\n\n");});
    rejects([]{fauna::Population::restore("3 1 0\n1 1\n\n");});
}
void coupled(){
    landscape::Config cfg;cfg.rain=0;cfg.ignition=0;
    landscape::Landscape land(cfg);landscape::Species grass;grass.id=1;land.register_species(grass);
    for(int x=0;x<4;++x){landscape::Cell c;c.surface=5000;c.mineral_n=1000;c.cohorts.push_back({1,1000,100});land.insert({x,0},c);}
    ecosystem::Ecosystem a(std::move(land),32);ecosystem::Species s;s.id=1;s.social=100;s.breeding=1000;s.metabolism=1;a.register_species(s);
    a.register_strain({1,1000,3,10,1});fauna::Animal x;x.species=1;x.carbon=200;x.nitrogen=20;x.energy=500;x.age=30;
    x.female=true;auto h=a.spawn(x);x.female=false;a.spawn(x);a.infect(h,1);a.set_barrier({3,0},1000);a.set_route(1,{1,0},{0,0});
    aquatic::Body b;b.water=1000;b.oxygen=300;b.producer={100,10};a.add_water_body(1,b);a.add_water_body(2,b);a.connect_water({1,2,100});a.set_water_port({0,0},1,50);
    for(int i=0;i<3;++i)a.step();
    auto saved=a.save();auto restored=ecosystem::Ecosystem::load(saved);
    check(restored.save()==saved&&restored.population().contains(h),"canonical round trip");
    for(int i=0;i<30;++i){a.step(1);restored.step(4);check(a.state_image()==restored.state_image(),"restore continuation");}
    auto damaged=saved;damaged.back()='x';rejects([&]{ecosystem::Ecosystem::load(damaged);});
    rejects([&]{ecosystem::Ecosystem::load(saved.substr(0,saved.size()-1));});
    rejects([&]{ecosystem::Ecosystem::load(saved+"x");});
    for(std::size_t i=0;i<saved.size();i+=std::max<std::size_t>(1,saved.size()/100)){auto corrupt=saved;corrupt[i]^=1;rejects([&]{ecosystem::Ecosystem::load(corrupt);});}
}
}
int main(){try{population();coupled();std::cout<<"checkpoint regression passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
