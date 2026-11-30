#include <eco/chunks.hpp>
#include <iostream>
#include <stdexcept>
using namespace eco;
namespace {
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
void run(){landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;streaming::Atlas a(cfg);landscape::Landscape reference(cfg);landscape::Species p;p.id=1;p.growth=0;p.seed_rate=0;p.senescence=0;a.register_species(p);reference.register_species(p);for(int x=-17;x<18;++x){landscape::Cell c;c.elevation=50-x;c.surface=500;c.mineral_n=100;c.cohorts={{1,100,10}};a.insert({x,0},c);reference.insert({x,0},c);}a.unload({0,0});check(a.resident_chunks()==3&&a.stored_chunks()==4,"resident counts");check(a.halo({-1,0}).size()==2,"cold halo");for(int i=0;i<6;++i){a.step(2);reference.step(1);}check(a.day()==reference.day(),"clock");for(auto& e:reference.cells()){auto c=a.read(e.first).value();check(c.surface==e.second.surface&&c.mineral_n==e.second.mineral_n&&c.cohorts[0].carbon==e.second.cohorts[0].carbon,"cross chunk replay");}auto t=a.totals(),r=reference.totals();check(t.water==r.water&&t.carbon==r.carbon&&t.nitrogen==r.nitrogen,"aggregate totals");a.load({0,0});check(a.resident_chunks()==4,"reload");}
void signed_coordinates(){for(auto p:{landscape::Coord{INT32_MIN,INT32_MAX},landscape::Coord{-1,-16},landscape::Coord{0,0}}){auto a=streaming::address(p);check(streaming::global(a.chunk,a.offset)==p,"signed coordinate roundtrip");}}
}
int main(){try{signed_coordinates();run();std::cout<<"chunk regression passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
