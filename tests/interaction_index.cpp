#include <eco/coupled_atlas.hpp>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-index-parity-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"scratch");}~Temp(){std::error_code ec;fs::remove_all(path,ec);}};
streaming::CoupledAtlas fixture(const fs::path& scratch){
    landscape::Config cfg;cfg.seed=42;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;
    streaming::Atlas atlas(cfg);landscape::Species p;p.id=1;p.growth=0;atlas.register_species(p);
    for(int y=-2;y<=2;++y)for(int x=-18;x<=18;++x){landscape::Cell c;c.surface=5000;c.mineral_n=500;c.cohorts.push_back({1,1000,100});atlas.insert({x,y},c);}
    streaming::CoupledAtlas w(std::move(atlas),scratch,4096);
    ecosystem::Species prey;prey.id=1;prey.food=4;prey.metabolism=1;prey.breeding=1000;prey.gestation_days=2;prey.social=20;prey.memory_days=4;w.register_species(prey);
    auto predator=prey;predator.id=2;predator.prey=1;predator.food=40;predator.browse_mask=0;predator.breeding=100;w.register_species(predator);w.register_strain({1,100,3,5,1});w.set_route(1,{17,0},{-17,0});w.set_route(2,{17,0},{-17,0});
    for(unsigned i=0;i<900;++i){fauna::Animal a;a.species=i%9?1:2;a.position={15*1024+512,static_cast<std::int64_t>(i%3)*1024-1024+512};a.carbon=200;a.nitrogen=20;a.energy=500;a.age=30;a.female=i%2;auto h=w.spawn(a);if(i%17==0)w.infect(h,1);}
    return w;
}
void run(){Temp t;auto exact=fixture(t.path),paged=fixture(t.path);paged.focus({},0);paged.set_paged_fauna(true,2);std::uint64_t digest=UINT64_C(14695981039346656037);std::size_t births=0,predation=0,infected=0;
    for(int d=0;d<8;++d){exact.step(2);paged.step(2);auto image=exact.materialize().save();check(image==paged.materialize().save(),"indexed checkpoint mismatch");for(unsigned char c:image){digest^=c;digest*=UINT64_C(1099511628211);}births+=exact.flux().births;predation+=exact.flux().predation;infected+=exact.flux().new_infections;check(paged.population().cached_pages()<=2&&paged.cached_behavior_pages()<=2,"fauna cache budget");for(auto& e:fs::directory_iterator(t.path))check(e.path().filename().string().find("eco-tick-index-")!=0,"temporary index leak");}
    check(births&&predation&&infected,"fixture must exercise interaction stages");
    check(digest==UINT64_C(114247793498474157),"pre-index reference digest mismatch");
    std::cout<<"900 animals, 8 days, pre-index parity, births "<<births<<", predation "<<predation<<", infections "<<infected<<'\n';
}
}
int main(){try{run();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
