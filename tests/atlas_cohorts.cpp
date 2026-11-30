#include <eco/coupled_atlas.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Temp{fs::path path=fs::temp_directory_path()/ ("eco-atlas-cohorts-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"scratch");}~Temp(){std::error_code ec;fs::remove_all(path,ec);}};
streaming::CoupledAtlas fixture(const fs::path& scratch,bool divergent=false,bool unsupported=false){landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;streaming::Atlas a(cfg);for(int x=0;x<40;++x)a.insert({x,0},{});streaming::CoupledAtlas w(std::move(a),scratch,512);ecosystem::Species s;s.id=1;s.food=0;s.thirst=0;s.breeding=unsupported?100:0;s.metabolism=divergent?1:0;w.register_species(s);for(unsigned i=0;i<128;++i){fauna::Animal a;a.species=1;a.position={(i<16?0:32)*1024+512,512};a.carbon=200;a.nitrogen=20;a.energy=500;a.age=30;a.female=i%2;if(divergent)a.genome.alleles[0]={static_cast<unsigned short>(i%4<2?500:1500),static_cast<unsigned short>(i%4<2?500:1500)};w.spawn(a);}aquatic::Body b;b.water=1000;w.add_water_body(1,b);w.set_water_port({32,0},1,100);w.focus({},0);w.set_paged_fauna(true,1);w.set_paged_water(true);return w;}
void run(){Temp t;auto w=fixture(t.path);auto h=w.population().handles().front();auto far=w.population().handles().back();auto before=w.totals();auto audit=w.focus_cohorts({{0,0}},4,2,3,0);check(audit.accepted()&&w.aggregate_count()==112&&w.cohort_groups()==2&&w.population().size()==16&&w.terrain().resident_chunks()==0,"mixed streamed world");check(w.population().contains(h)&&!w.population().contains(far)&&w.totals().carbon==before.carbon,"transition conservation");try{w.set_barrier({0,0},1);throw std::runtime_error("mutation accepted");}catch(const std::invalid_argument&){}w.step(2);w.save_paged_catalog(t.path/"catalog");w.save_catalog(t.path/"plain");auto copy=streaming::CoupledAtlas::open_catalog(t.path/"catalog",t.path,true,1);auto plain=streaming::CoupledAtlas::open_catalog(t.path/"plain",t.path);check(copy.cohort_expiry()==3&&copy.aggregate_count()==112&&copy.fauna_is_paged()&&copy.water_is_paged()&&plain.materialize().save()==copy.materialize().save(),"mixed catalog");copy.step(4);w.step(1);check(copy.materialize().save()==w.materialize().save(),"mixed continuation");copy.step();check(copy.population().size()==128&&!copy.aggregate_count()&&!copy.cohort_expiry()&&copy.population().contains(h),"expiry promotion");w.promote_cohorts();check(w.population().size()==128&&!w.aggregate_count(),"manual promotion");auto bad=fixture(t.path,true);auto image=bad.materialize().save();check(!bad.focus_cohorts({{0,0}},4,2,3,0).accepted()&&bad.materialize().save()==image,"divergence fallback");auto unsupported=fixture(t.path,false,true);check(!unsupported.focus_cohorts({{0,0}},4,2,3,0).accepted()&&unsupported.population().size()==128,"unsupported fallback");{std::ofstream out(t.path/"catalog"/"cohorts.eco",std::ios::app);out<<'x';}try{(void)streaming::CoupledAtlas::open_catalog(t.path/"catalog",t.path);throw std::runtime_error("corruption accepted");}catch(const std::invalid_argument&){}std::cout<<"streamed mixed cohorts, checked fallback, v3/v4 restart and expiry passed\n";}
void large(){
    Temp t;landscape::Config cfg;cfg.rain=0;cfg.evaporation=0;cfg.ignition=0;
    streaming::Atlas atlas(cfg);constexpr int width=272,height=256;
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){landscape::Cell c;c.permeability=0;c.elevation=1000;if(x==32&&y==32){c.surface=9000;c.elevation=0;}atlas.insert({x,y},c);}
    streaming::CoupledAtlas w(std::move(atlas),t.path,1024);ecosystem::Species s;s.id=1;s.food=0;s.thirst=0;s.metabolism=0;s.breeding=0;w.register_species(s);
    for(unsigned i=0;i<512;++i){fauna::Animal a;a.species=1;a.position={(i<16?0:31)*1024+512,(i<16?0:32)*1024+512};a.carbon=200;a.nitrogen=20;a.energy=500;a.age=30;a.female=i%2;w.spawn(a);}
    w.focus({},0);w.set_paged_fauna(true,1);auto report=w.focus_cohorts({{0,0}},2,2,2,2000);
    check(report.accepted()&&w.aggregate_count()==496&&w.cohort_groups()==2&&w.terrain().cell_count()==69632,"extended mixed admission");
    w.step(2);auto expanded=w.materialize(width*height);unsigned crossed=0;for(auto h:expanded.population().handles()){auto p=fauna::tile_at(expanded.population().get(h).position);if(p.x==32&&p.y==32)++crossed;}check(crossed==496,"cohort crosses chunk seam");
    w.save_paged_catalog(t.path/"large");auto copy=streaming::CoupledAtlas::open_catalog(t.path/"large",t.path,false,1);check(copy.aggregate_count()==496&&copy.terrain().resident_chunks()==0,"extended mixed restart");copy.step(4);w.step(1);check(copy.population().size()==512&&!copy.aggregate_count()&&copy.materialize(width*height).save()==w.materialize(width*height).save(),"extended mixed expiry and deterministic continuation");
    std::cout<<"69632 cells, 496 grouped animals crossing a chunk seam, cold restart and expiry passed\n";
}
}
int main(int argc,char**){try{if(argc>1)large();else run();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
