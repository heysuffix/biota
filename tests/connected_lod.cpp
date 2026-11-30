#include <eco/coupled_atlas.hpp>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-connected-lod-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"scratch");}~Temp(){std::error_code ec;fs::remove_all(path,ec);}};
streaming::CoupledAtlas fixture(const fs::path& scratch,bool mixed){landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;streaming::Atlas a(cfg);for(int x=14;x<=18;++x)a.insert({x,0},{});streaming::CoupledAtlas w(std::move(a),scratch,128);ecosystem::Species s;s.id=1;s.food=0;s.thirst=0;s.metabolism=1;s.breeding=0;w.register_species(s);w.set_route(1,{18,0},{14,0});for(unsigned i=0;i<64;++i){fauna::Animal v;v.species=1;v.position={15*1024+512,512};v.carbon=200;v.nitrogen=20;v.energy=mixed&&i%2?0:500;v.age=30;w.spawn(v);}w.focus({},0);w.set_paged_fauna(true,1);return w;}
void run(){Temp t;ecosystem::MotionLod p;p.interests={{-100,0}};p.exact_radius=4;
    auto exact=fixture(t.path,true),grouped=fixture(t.path,true);exact.step(1);auto s=grouped.step_lod(p,4);check(s.evaluated==2&&s.reused==62&&grouped.materialize().save()==exact.materialize().save(),"exact grouped movement");
    auto near=fixture(t.path,true),near_ref=fixture(t.path,true);auto q=p;q.interests={{16,0}};s=near.step_lod(q);near_ref.step();check(s.evaluated==64&&!s.reused&&near.materialize().save()==near_ref.materialize().save(),"near zone full resolution");
    p.approximate=true;auto rejected=fixture(t.path,true);auto report=rejected.step_checked_lod(p,0,0,2);check(!report.accepted&&report.displaced==32&&report.maximum_tile_error==1&&report.displaced_permille==500&&rejected.materialize().save()==exact.materialize().save(),"checked rejection and exact fallback");
    auto admitted=fixture(t.path,true);report=admitted.step_checked_lod(p,500,1,2);check(report.accepted&&report.nonposition_equal&&report.motion.evaluated==1&&report.motion.reused==63,"bounded position approximation");
    auto same=fixture(t.path,false),same_ref=fixture(t.path,false);report=same.step_checked_lod(p,0,0);same_ref.step();check(report.accepted&&!report.displaced&&same.materialize().save()==same_ref.materialize().save(),"zero error accepted");
    std::cout<<"connected exact grouping and checked movement LOD passed\n";
}
}
int main(){try{run();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
