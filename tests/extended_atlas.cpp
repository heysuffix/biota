#include <eco/coupled_atlas.hpp>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco;
namespace fs=std::filesystem;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid capacity accepted");}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-extended-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temporary directory");}~Temp(){std::error_code ec;fs::remove_all(path,ec);}};
void run(bool paged){
    constexpr int width=272,height=256;
    constexpr std::size_t count=width*height;
    Temp t;landscape::Config cfg;cfg.seed=57;cfg.ignition=0;
    streaming::Atlas terrain(cfg);
    landscape::Landscape land(cfg,0,count);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){landscape::Cell c;c.surface=4000+(x+y)%200;c.mineral_n=500;land.insert({x,y},c);terrain.insert({x,y},c);}
    auto image=land.save();rejects([&]{(void)landscape::Landscape::load(image);});
    check(landscape::Landscape::load(image,count).save()==image,"explicit extended checkpoint");
    rejects([&]{landscape::Landscape invalid(cfg,0,landscape::extended_cell_limit+1);});
    ecosystem::Ecosystem reference(std::move(land),20000);streaming::CoupledAtlas world(std::move(terrain),t.path,20000);
    ecosystem::Species s;s.id=1;s.food=0;s.metabolism=1;s.thirst=1;s.breeding=0;reference.register_species(s);world.register_species(s);
    std::size_t animals=0;
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        // A complete cross of movement neighbors tiles the interior.
        if((x+2*y)%5==0){fauna::Animal a;a.species=1;a.position={x*1024+512,y*1024+512};a.carbon=200;a.nitrogen=20;a.energy=500;reference.spawn(a);world.spawn(a);++animals;}
        // Every cell is a persistent checkpoint reference, not only occupied tiles.
        reference.set_barrier({x,y},1);world.set_barrier({x,y},1);
    }
    std::size_t active=0;
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        bool present=(x+2*y)%5==0;
        for(auto d:{landscape::Coord{-1,0},landscape::Coord{1,0},landscape::Coord{0,-1},landscape::Coord{0,1}}){
            const auto nx=x+d.x,ny=y+d.y;
            present=present||(nx>=0&&nx<width&&ny>=0&&ny<height&&(nx+2*ny)%5==0);
        }
        active+=present;
    }
    check(animals>13000&&active>landscape::cell_limit,"dense active fixture");
    world.focus({},0);if(paged)world.set_paged_fauna(true,4);world.step(2);reference.step(1);
    check(world.materialize(count).save()==reference.save(),"extended coupled exact replay");
    check(world.population().size()==animals&&(!paged||(world.population().cached_pages()<=4&&world.cached_behavior_pages()<=4)),"population survives");
    world.save_catalog(t.path/"catalog");
    auto copy=streaming::CoupledAtlas::open_catalog(t.path/"catalog",t.path,false,paged?4:0);
    check(copy.fauna_is_paged()==paged&&copy.terrain().resident_chunks()==0&&copy.terrain().disk_backed({0,0}),"cold catalog streamed directly");
    check(copy.materialize(count).save()==reference.save(),"extended reference checkpoint replay");
    copy.step(4);reference.step(1);check(copy.materialize(count).save()==reference.save(),"extended continuation");
    std::cout<<count<<" terrain cells, "<<animals<<" animals, "<<active<<" initial active cells, two exact days and restart passed\n";
}
}
int main(int argc,char**){try{run(argc>1);}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
