#include <eco/regions.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-regions-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temp");}~Temp(){std::error_code e;fs::remove_all(path,e);}};
ecosystem::Ecosystem fixture(int x){landscape::Config cfg;cfg.ignition=0;landscape::Landscape l(cfg);landscape::Species p;p.id=1;l.register_species(p);landscape::Cell c;c.surface=3000;c.mineral_n=500;c.cohorts.push_back({1,1000,100});l.insert({x,0},c);ecosystem::Ecosystem e(std::move(l));ecosystem::Species s;s.id=1;s.breeding=0;e.register_species(s);fauna::Animal a;a.species=1;a.position={std::int64_t(x)*1024+512,512};a.carbon=200;a.nitrogen=20;a.energy=500;e.spawn(a);aquatic::Body water;water.water=1000;water.oxygen=300;water.producer={200,20};water.mineral_n=50;e.add_water_body(1,water);e.set_water_port({x,0},1,100);return e;}
void run(){Temp t;streaming::CoupledRegions regions(t.path);auto a=fixture(0),b=fixture(64),c=fixture(-64);regions.add(1,ecosystem::Ecosystem::load(a.save()));regions.add(2,ecosystem::Ecosystem::load(b.save()));regions.add(3,ecosystem::Ecosystem::load(c.save()));try{regions.add(4,fixture(16));throw std::runtime_error("adjacent region accepted");}catch(const std::invalid_argument&){}check(regions.size()==3,"invalid add rollback");
    regions.focus({{64,0}},1);check(regions.resident_count()==1&&regions.resident(2),"coupled focus");for(int i=0;i<5;++i){regions.step(2);a.step();b.step();c.step();regions.focus({{i%2?64:-64,0}},1);check(regions.read(1).save()==a.save()&&regions.read(2).save()==b.save()&&regions.read(3).save()==c.save(),"coupled disk replay");}
    auto totals=regions.totals();check(totals.water==a.totals().water+b.totals().water+c.totals().water&&totals.carbon==a.totals().carbon+b.totals().carbon+c.totals().carbon,"regional totals");regions.save_catalog(t.path/"catalog");auto restored=streaming::CoupledRegions::open_catalog(t.path/"catalog",t.path);check(restored.day()==5&&restored.resident_count()==1&&restored.read(2).save()==b.save(),"coupled catalog");restored.step();regions.step(4);check(restored.read(3).save()==regions.read(3).save(),"catalog continuation");
    {std::ofstream out(t.path/"catalog"/"region-1.eco",std::ios::app);out<<'x';}try{(void)streaming::CoupledRegions::open_catalog(t.path/"catalog",t.path);throw std::runtime_error("corrupt catalog accepted");}catch(const std::invalid_argument&){}
    regions.focus({},0);auto day=regions.day();for(auto& e:fs::directory_iterator(t.path))if(e.path().filename().string().find("eco-region-")==0){std::ofstream out(e.path()/"state.eco",std::ios::app);out<<'x';}
    try{regions.step();throw std::runtime_error("corrupt spill accepted");}catch(const std::invalid_argument&){}check(regions.day()==day&&regions.resident_count()==0,"coupled rollback");
}
}
int main(){try{run();std::cout<<"coupled regions passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
