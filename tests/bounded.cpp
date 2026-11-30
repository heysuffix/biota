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
struct Temp{fs::path path=fs::temp_directory_path()/("eco-bounded-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temp");}~Temp(){std::error_code e;fs::remove_all(path,e);}};
void run(){
    Temp t;landscape::Config cfg;cfg.seed=81;cfg.ignition=10;streaming::Atlas a(cfg);
    landscape::Species p;p.id=1;p.maturity=0;p.seed_rate=100;p.dispersal=1000;a.register_species(p);
    for(int y=-18;y<19;++y)for(int x=-18;x<19;++x){if((x*x+y*y)%11==0&&(x||y))continue;landscape::Cell c;c.elevation=x+y;c.surface=3000;c.groundwater=200+x+18;c.mineral_n=500;c.cohorts.push_back({1,1000,100,30,static_cast<unsigned>((x*x+y*y)%1000)});if(x==0&&y==0)c.fire=3;a.insert({x,y},c);}
    auto b=a;a.focus({{0,0}},1,t.path);
    for(int d=0;d<5;++d){
        if(d%2){auto tick=a.begin_bounded(t.path);auto old=a.day();check(tick.advance(0)==0,"zero budget");
            try{(void)tick.finish();throw std::runtime_error("premature publish");}catch(const std::invalid_argument&){}
            while(tick.remaining()){auto left=tick.remaining();check(tick.advance(1,2)==1&&tick.remaining()==left-1&&a.day()==old,"bounded progress");}
            a=tick.finish();
        }else a.step_bounded(t.path,2);
        b.step(1);auto af=a.flux(),bf=b.flux();check(af.precipitation==bf.precipitation&&af.evaporation==bf.evaporation&&af.transpiration==bf.transpiration&&af.overflow==bf.overflow&&af.fire_water==bf.fire_water&&af.assimilation==bf.assimilation&&af.respiration==bf.respiration&&af.combustion==bf.combustion&&af.nitrogen_emission==bf.nitrogen_emission,"flux equality");check(a.resident_chunks()==1,"resident budget");}
    a.focus({{0,0}},a.stored_chunks(),t.path);a.save_catalog(t.path/"a");b.save_catalog(t.path/"b");
    for(auto& e:fs::directory_iterator(t.path/"a")){std::ifstream x(e.path(),std::ios::binary),y(t.path/"b"/e.path().filename(),std::ios::binary);check(std::string(std::istreambuf_iterator<char>(x),{})==std::string(std::istreambuf_iterator<char>(y),{}),"catalog byte equality");}
    a.unload({0,0});auto day=a.day();try{a.step_bounded(t.path);throw std::runtime_error("RAM cold accepted");}catch(const std::invalid_argument&){}check(a.day()==day,"rollback on precondition");
    a.focus({},0,t.path);for(auto& e:fs::directory_iterator(t.path))if(e.path().filename().string().find("eco-chunk-")==0){std::ofstream out(e.path()/"state.eco",std::ios::app);out<<'x';break;}
    try{a.step_bounded(t.path);throw std::runtime_error("bad file accepted");}catch(const std::invalid_argument&){}check(a.day()==day&&a.resident_chunks()==0,"corruption rollback");
}
void compare_catalogs(const fs::path& a,const fs::path& b){
    for(const auto& e:fs::directory_iterator(a)){
        std::ifstream x(e.path(),std::ios::binary),y(b/e.path().filename(),std::ios::binary);
        check(bool(x)&&bool(y)&&std::string(std::istreambuf_iterator<char>(x),{})==std::string(std::istreambuf_iterator<char>(y),{}),"large catalog mismatch");
    }
}
streaming::Atlas large_fixture(const fs::path& path){
    landscape::Config cfg;cfg.seed=734;streaming::Atlas a(cfg);
    landscape::Species p;p.id=1;p.maturity=0;p.seed_rate=100;p.dispersal=1000;a.register_species(p);
    for(int cy=-8;cy<8;++cy)for(int cx=-16;cx<16;++cx){
        for(int j=0;j<16;++j)for(int i=0;i<16;++i){int x=cx*16+i,y=cy*16+j;landscape::Cell c;
            c.elevation=x+y;c.surface=3000;c.groundwater=200+(x*x+y*y)%1000;c.mineral_n=1000;c.cohorts.push_back({1,1000,100,30,0});a.insert({x,y},std::move(c));}
        a.spill({cx,cy},path);
    }
    return a;
}
void large(bool bounded,bool full){
    Temp t;auto a=large_fixture(t.path);check(a.cell_count()==131072&&a.resident_chunks()==0,"large disk fixture");
    if(bounded&&full){auto b=a;a.step_bounded(t.path,1);b.step(4);a.save_catalog(t.path/"a");b.save_catalog(t.path/"b");compare_catalogs(t.path/"a",t.path/"b");}
    else if(bounded)a.step_bounded(t.path,1);else a.step(1);
    check(a.day()==1&&a.resident_chunks()==0,"large disk state");std::cout<<"131072 connected disk cells advanced\n";
}
}
int main(int argc,char** argv){try{if(argc==2){std::string mode=argv[1];if(mode=="--large")large(true,true);else if(mode=="--profile-bounded")large(true,false);else if(mode=="--profile-full")large(false,true);else throw std::invalid_argument("unknown mode");return 0;}run();std::cout<<"bounded tick passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
