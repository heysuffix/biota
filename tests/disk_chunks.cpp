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
struct Temp {
    fs::path path;
    Temp(){path=fs::temp_directory_path()/ ("eco-disk-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));check(fs::create_directory(path),"temp directory");}
    ~Temp(){std::error_code ec;fs::remove_all(path,ec);}
};
void run(){
    Temp temp;streaming::Atlas a,b;
    for(int x=14;x<19;++x){landscape::Cell c;c.surface=5000;c.elevation=40-x;a.insert({x,0},c);b.insert({x,0},c);}
    a.spill({1,0},temp.path);check(a.disk_backed({1,0})&&!a.resident({1,0}),"disk residency");
    auto copy=a; // Immutable disk revisions must remain valid across copies.
    for(int d=0;d<5;++d){a.step(2);b.step();check(a.disk_backed({1,0}),"persistent spill");for(int x=14;x<19;++x)check(a.read({x,0})->surface==b.read({x,0})->surface,"disk seam");}
    check(copy.day()==0&&copy.read({16,0})->surface==5000,"copy isolation");
    a.load({1,0});check(a.resident({1,0})&&!a.disk_backed({1,0}),"disk reload");
    try{a.spill({1,0},temp.path/"absent");throw std::runtime_error("invalid path accepted");}catch(const std::invalid_argument&){}
    check(a.resident({1,0}),"failed spill rollback");
    a.spill({1,0},temp.path);
    for(const auto& item:fs::directory_iterator(temp.path)){
        std::ofstream out(item.path()/"state.eco",std::ios::binary|std::ios::trunc);out<<"corrupted";
    }
    auto day=a.day();try{a.step();throw std::runtime_error("corruption accepted");}catch(const std::invalid_argument&){}
    check(a.day()==day&&a.disk_backed({1,0}),"failed step rollback");
}
}
int main(){try{run();std::cout<<"disk chunk regression passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
