#include <eco/chunks.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
template<class F>void rejects(F fn){try{fn();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid catalog accepted");}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-catalog-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temp");}~Temp(){std::error_code e;fs::remove_all(path,e);}};
void run(){Temp temp;auto first=temp.path/"first",second=temp.path/"second";streaming::Atlas a;landscape::Species p;p.id=1;a.register_species(p);landscape::WeatherRegion w;w.id=1;w.min={-20,-1};w.max={20,1};w.last_day=100;w.forcing.rain_factor=500;a.schedule_weather(w);for(int x=-20;x<21;++x){landscape::Cell c;c.surface=2000;c.mineral_n=100;c.cohorts.push_back({1,100,10});a.insert({x,0},c);}a.spill({0,0},temp.path);a.unload({-1,0});for(int i=0;i<4;++i)a.step(2);a.save_catalog(first);rejects([&]{a.save_catalog(first);});auto b=streaming::Atlas::open_catalog(first);check(a.day()==b.day()&&a.cell_count()==b.cell_count()&&a.resident_chunks()==b.resident_chunks(),"catalog metadata");for(int i=0;i<8;++i){a.step(1);b.step(4);}a.save_catalog(second);auto c=streaming::Atlas::open_catalog(second);for(int x=-20;x<21;++x){auto u=a.read({x,0}),v=b.read({x,0}),z=c.read({x,0});check(u->surface==v->surface&&u->surface==z->surface&&u->mineral_n==v->mineral_n&&u->mineral_n==z->mineral_n&&u->cohorts[0].carbon==v->cohorts[0].carbon&&u->cohorts[0].carbon==z->cohorts[0].carbon,"catalog replay");}check(streaming::Atlas::open_catalog(first).day()==4,"snapshot immutable");{std::ofstream out(second/"chunk-0.eco",std::ios::app);out<<'x';}rejects([&]{(void)streaming::Atlas::open_catalog(second);});{std::ofstream out(first/"manifest.eco",std::ios::app);out<<'x';}rejects([&]{(void)streaming::Atlas::open_catalog(first);});}
}
int main(){try{run();std::cout<<"atlas catalog regression passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
