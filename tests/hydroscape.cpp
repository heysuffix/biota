#include <eco/hydroscape.hpp>
#include <iostream>
#include <stdexcept>
using namespace eco;
namespace {
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
void run(){aquatic::Hydroscape h; aquatic::Body a;a.water=800;a.capacity=1000;a.oxygen=200;a.mineral_n=100;a.producer={200,20};a.grazer={100,10};a.predator={50,5};h.insert(1,a);aquatic::Body b;b.water=100;b.capacity=300;b.oxygen=10;h.insert(2,b);h.connect({1,2,500});for(int i=0;i<20;++i){auto x=h.totals();h.step();auto y=h.totals();auto f=h.flux();check(x.water==y.water+f.water_out&&x.carbon+f.carbon_in==y.carbon+f.carbon_out&&x.nitrogen==y.nitrogen+f.nitrogen_out&&x.oxygen+f.oxygen_in==y.oxygen+f.oxygen_out,"balance");}check(h.bodies().at(2).water==300,"overflow");}
void exchange(){landscape::Landscape l;landscape::Cell c;c.surface=100;c.mineral_n=50;l.insert({0,0},c);aquatic::Hydroscape h;h.insert(1,{});auto t=l.totals();h.exchange(l,{0,0},1,40);check(l.totals().water+h.totals().water==t.water&&l.totals().nitrogen+h.totals().nitrogen==t.nitrogen,"exchange balance");h.exchange(l,{0,0},1,-20);check(l.totals().water+h.totals().water==t.water&&l.totals().nitrogen+h.totals().nitrogen==t.nitrogen,"reverse balance");try{h.exchange(l,{0,0},1,1000);throw std::runtime_error("accepted excess");}catch(const std::invalid_argument&){}check(l.totals().water+h.totals().water==t.water,"rollback");}
void anoxia(){aquatic::Hydroscape h;aquatic::Body b;b.water=1000;b.oxygen=0;b.production=0;b.aeration=0;b.respiration=500;b.grazer={100,10};h.insert(1,b);h.step();check(h.bodies().at(1).grazer.carbon==50&&h.bodies().at(1).detritus.carbon==50,"hypoxia mortality");}
}
int main(){try{run();exchange();anoxia();std::cout<<"aquatic regression passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
