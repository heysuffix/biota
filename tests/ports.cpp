#include <eco/paged_water.hpp>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <tuple>
namespace {
using namespace eco::aquatic;
namespace land=eco::landscape;
namespace fs=std::filesystem;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-port-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temp");}~Temp(){std::error_code e;fs::remove_all(path,e);}};
auto stocks(const Body& b){return std::make_tuple(b.capacity,b.water,b.oxygen,b.mineral_n,b.producer.carbon,b.producer.nitrogen,b.grazer.carbon,b.grazer.nitrogen,b.predator.carbon,b.predator.nitrogen,b.detritus.carbon,b.detritus.nitrogen,b.production,b.grazing,b.hunting,b.respiration,b.aeration);}
auto flows(Flux f){return std::make_tuple(f.carbon_in,f.carbon_out,f.water_out,f.nitrogen_out,f.oxygen_in,f.oxygen_out);}
void equal(const Hydroscape& a,const Hydroscape& b){check(a.bodies().size()==b.bodies().size()&&flows(a.flux())==flows(b.flux()),"watershed flux");for(const auto& e:a.bodies())check(stocks(e.second)==stocks(b.bodies().at(e.first)),"watershed body");}
void equal_land(const land::Landscape& a,const land::Landscape& b){for(const auto& e:a.cells()){const auto& c=b.cell(e.first);check(e.second.surface==c.surface&&e.second.mineral_n==c.mineral_n,"land port replay");}}
void run(){
    Temp t;land::Landscape a;land::Species plant;plant.id=1;a.register_species(plant);
    for(int x=0;x<8;++x){land::Cell c;c.surface=x%2?100:8000;c.mineral_n=500;c.cohorts.push_back({1,1000,100});a.insert({x,0},c);}
    land::Cell untouched;untouched.surface=4321;untouched.mineral_n=123;a.insert({99,0},untouched);
    Hydroscape ref;
    for(auto id:{1u,256u,512u}){Body b;b.water=id==256?9000:1000;b.oxygen=b.water/3;b.mineral_n=100;b.producer={100,10};ref.insert(id,b);}
    ref.connect({1,256,150});ref.connect({256,512,100});ref.connect({512,1,100});
    Ports ports;for(int x=0;x<8;++x){ports[{{x,0},1}]=200;ports[{{x,0},256}]=300;ports[{{x,0},512}]=500;}
    auto b=a;auto paged=PagedHydroscape::create(ref,t.path);auto old=paged;
    for(int day=0;day<10;++day){
        auto lb=a.totals();auto wb=ref.totals();
        // Independent reference ordering, not the new shared step(land,ports) wrapper.
        for(const auto& p:ports){const auto& c=a.cell(p.first.first);const auto& water=ref.bodies().at(p.first.second);auto lp=c.surface*water.capacity,wp=water.water*c.surface_capacity;
            if(lp>wp){auto n=std::min({c.surface*p.second/1000,water.capacity-water.water,c.surface});ref.exchange(a,p.first.first,p.first.second,static_cast<std::int64_t>(n));}
            else if(wp>lp){auto n=std::min({water.water*p.second/1000,c.surface_capacity-c.surface,water.water-water.oxygen});ref.exchange(a,p.first.first,p.first.second,-static_cast<std::int64_t>(n));}}
        ref.step();paged.step(b,ports);equal(ref,paged.materialize());equal_land(a,b);
        auto la=a.totals();auto wa=ref.totals();auto f=ref.flux();check(lb.water+wb.water==la.water+wa.water+f.water_out&&lb.nitrogen+wb.nitrogen==la.nitrogen+wa.nitrogen+f.nitrogen_out,"port resource balance");
    }
    check(old.read(1).water==1000&&paged.contains(1)&&!paged.contains(2)&&!paged.contains(9999),"immutable old pages and membership");
    check(b.cell({99,0}).surface==4321&&b.cell({99,0}).mineral_n==123&&b.cell({0,0}).cohorts.at(0).carbon==1000,"untouched terrain and vegetation");
    auto prior=paged.materialize();auto prior_land=b;auto invalid=ports;invalid[{{7,0},512}]=1001;
    try{paged.step(b,invalid);throw std::runtime_error("invalid fraction accepted");}catch(const std::invalid_argument&){}
    equal(prior,paged.materialize());equal_land(prior_land,b);
    auto resident=prior;try{resident.step(b,invalid);throw std::runtime_error("invalid resident fraction accepted");}catch(const std::invalid_argument&){}
    equal(prior,resident);equal_land(prior_land,b);
    resident.step(prior_land,ports);paged.step(b,ports);equal(resident,paged.materialize());equal_land(prior_land,b);
    std::cout<<"24 interleaved ports, 3 body pages, 11 days and late rollback passed\n";
}
}
int main(){try{run();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
