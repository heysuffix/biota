#include <eco/chunks.hpp>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-focus-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temp");}~Temp(){std::error_code e;fs::remove_all(path,e);}};
void run(){
    Temp t;streaming::Atlas a;
    for(int x=-3;x<=3;++x){landscape::Cell c;c.surface=1000+100*x;a.insert({x*16,0},c);}
    auto reference=a;auto totals=a.totals();
    a.focus({{-48,0},{48,0}},2,t.path);
    check(a.resident_chunks()==2&&a.resident({-3,0})&&a.resident({3,0})&&a.disk_backed({0,0}),"multiple interests");
    a.focus({{0,0}},2,t.path);
    check(a.resident({0,0})&&a.resident({-1,0})&&!a.resident({1,0}),"deterministic tie");
    try{a.focus({{48,0}},1,t.path/"missing");throw std::runtime_error("invalid path accepted");}catch(const std::invalid_argument&){}
    check(a.resident_chunks()==2&&a.resident({0,0})&&a.totals().water==totals.water,"failed focus rollback");
    a.focus({},0,t.path);check(a.resident_chunks()==0&&a.stored_chunks()==7,"all cold");
    for(int d=0;d<3;++d){a.step(2);reference.step(1);a.focus({{d*16,0}},1,t.path);check(a.resident_chunks()==1,"budget maintained");}
    for(int x=-3;x<=3;++x){auto u=a.read({x*16,0}),v=reference.read({x*16,0});check(u->surface==v->surface&&u->groundwater==v->groundwater&&u->snow==v->snow,"residency independent simulation");}
    a.focus({{0,0}},7,t.path);check(a.resident_chunks()==7&&a.day()==3,"restore entire working set");
}
}
int main(){try{run();std::cout<<"residency policy passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
