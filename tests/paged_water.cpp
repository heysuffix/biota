#include <eco/paged_water.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <tuple>
namespace {
using namespace eco::aquatic;
namespace fs=std::filesystem;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-water-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temp");}~Temp(){std::error_code e;fs::remove_all(path,e);}};
auto stocks(const Body& b){return std::make_tuple(b.capacity,b.water,b.oxygen,b.mineral_n,b.producer.carbon,b.producer.nitrogen,b.grazer.carbon,b.grazer.nitrogen,b.predator.carbon,b.predator.nitrogen,b.detritus.carbon,b.detritus.nitrogen,b.production,b.grazing,b.hunting,b.respiration,b.aeration);}
auto flows(Flux f){return std::make_tuple(f.carbon_in,f.carbon_out,f.water_out,f.nitrogen_out,f.oxygen_in,f.oxygen_out);}
void equal(const Hydroscape& a,const Hydroscape& b){check(a.bodies().size()==b.bodies().size()&&flows(a.flux())==flows(b.flux()),"watershed flux");for(const auto& e:a.bodies())check(stocks(e.second)==stocks(b.bodies().at(e.first)),"watershed body");}
void rollback_late(){
    Temp t;Hydroscape reference;Body body;body.capacity=10000;body.water=1000;body.mineral_n=eco::landscape::stock_limit;body.production=0;
    reference.insert(1,body);reference.insert(512,body);reference.connect({1,512,1000});
    auto paged=PagedHydroscape::create(reference,t.path);auto initial=paged.materialize();
    try{paged.step();throw std::runtime_error("invalid nitrogen accumulation accepted");}catch(const std::invalid_argument&){}
    equal(initial,paged.materialize());std::size_t directories=0;for(const auto& e:fs::directory_iterator(t.path))if(e.is_directory())++directories;
    check(directories==1,"failed revision cleaned up");
    Hydroscape empty;auto empty_paged=PagedHydroscape::create(empty,t.path);empty_paged.step();equal(empty,empty_paged.materialize());
}
void run(){Temp t;Hydroscape reference;constexpr unsigned count=1024;
    for(unsigned i=1;i<=count;++i){Body b;b.capacity=10000;b.water=i%5?1000+i*3:0;b.oxygen=b.water/2;b.mineral_n=i%31;b.producer={200,20};b.grazer={100,10};b.predator={50,5};reference.insert(i,b);}
    for(unsigned i=1;i<=count;++i){reference.connect({i,(i+511)%count+1,450});reference.connect({i,(i+255)%count+1,250});}
    auto paged=PagedHydroscape::create(reference,t.path);auto snapshot=paged;check(paged.page_count()==5,"page partition");auto initial=reference;
    for(int day=0;day<10;++day){reference.step();paged.step();equal(reference,paged.materialize());check(stocks(paged.read(512))==stocks(reference.bodies().at(512)),"selective body");}
    equal(initial,snapshot.materialize());check(flows(paged.flux())==flows(reference.flux()),"published flux");
    auto prior=paged.flux();for(const auto& e:fs::directory_iterator(t.path))for(const auto& p:fs::directory_iterator(e.path()))if(p.path().filename()=="water-4.eco"){std::ofstream out(p.path(),std::ios::app);out<<'x';}
    try{paged.step();throw std::runtime_error("corrupt water page accepted");}catch(const std::invalid_argument&){}
    check(flows(paged.flux())==flows(prior)&&stocks(paged.read(1))==stocks(reference.bodies().at(1)),"failure leaves prior revision");
    std::cout<<count<<" bodies, 2048 cross-page links, 10 exact daily steps passed\n";
}
}
int main(){try{run();rollback_late();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
