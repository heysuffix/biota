#include <eco/coarse.hpp>
#include <eco/regions.hpp>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-audit-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temporary directory");}~Temp(){std::error_code ec;fs::remove_all(path,ec);}};
ecosystem::Ecosystem fixture(int x,bool divergent){
    landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;
    landscape::Landscape land(cfg);landscape::Cell c;c.surface=1000;c.permeability=0;land.insert({x,0},c);
    ecosystem::Ecosystem world(std::move(land),64);ecosystem::Species s;s.id=1;s.breeding=0;s.food=0;s.metabolism=divergent?1:0;s.thirst=0;world.register_species(s);
    for(int i=0;i<16;++i){fauna::Animal a;a.species=1;a.position={x*1024+512,512};a.age=30;a.carbon=200;a.nitrogen=20;a.energy=500;if(divergent)a.genome.alleles[0]={static_cast<unsigned short>(i%2?1500:500),static_cast<unsigned short>(i%2?1500:500)};world.spawn(a);}
    return world;
}
void run(){
    auto exact=fixture(0,false),divergent=fixture(64,true);const auto snapshot=divergent.save();
    auto good=scaling::CohortWorld::audit(exact,3,0);check(good.accepted(),"zero error audit");
    auto bad=scaling::CohortWorld::audit(divergent,3,0);check(!bad.accepted()&&bad.first_exceeded_day==1&&bad.worst_permille[static_cast<unsigned>(scaling::CohortMetric::animal_carbon)]>0,"detect aggregate trait rounding");
    auto copy=scaling::CohortWorld::audit(divergent,3,0,4);check(copy.worst_permille==bad.worst_permille&&copy.first_exceeded_day==bad.first_exceeded_day&&divergent.save()==snapshot,"audit deterministic and nonmutating");
    Temp t;streaming::CoupledRegions regions(t.path);regions.add(1,std::move(exact));regions.add(2,std::move(divergent));regions.allow_coarse(1,true);regions.allow_coarse(2,true);
    regions.focus_checked({},0,3,0);check(regions.is_coarse(1)&&!regions.is_coarse(2),"checked promotion and fallback");
    regions.step();regions.save_catalog(t.path/"catalog");auto restored=streaming::CoupledRegions::open_catalog(t.path/"catalog",t.path);
    check(restored.is_coarse(1)&&!restored.is_coarse(2),"checked catalog");
    restored.step(2);check(restored.is_coarse(1),"before expiry");restored.step(4);check(!restored.is_coarse(1)&&restored.day()==3,"expiry returns to individuals");
    std::cout<<"checked cohort audit: first divergence day "<<bad.first_exceeded_day<<", animal carbon "<<bad.worst_permille[static_cast<unsigned>(scaling::CohortMetric::animal_carbon)]<<" permille\n";
}
}
int main(){try{run();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
