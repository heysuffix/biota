#include <eco/population.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
using namespace eco::fauna;
namespace fs=std::filesystem;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-fauna-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"scratch");}~Temp(){std::error_code ec;fs::remove_all(path,ec);}};
Animal animal(std::size_t i){Animal a;a.species=1+i%3;a.position={static_cast<std::int64_t>(i)*1024-2048,512};a.carbon=100+i%40;a.nitrogen=20;a.energy=500;a.age=30+i%50;a.female=i%2;a.genome.alleles[0][0]=static_cast<std::uint16_t>(500+i%1001);return a;}
void equal(const Population& a,const Population& b){auto x=a.totals(),y=b.totals();check(x.carbon==y.carbon&&x.nitrogen==y.nitrogen&&x.energy==y.energy&&a.state_image()==b.state_image(),"population replay mismatch");}
void run(){
    Temp t;Population ref(8192);
    for(unsigned i=0;i<4096;++i)ref.spawn(animal(i));
    auto paged=ref.clone();paged.page_to_disk(t.path,2);check(paged.paged()&&paged.cached_pages()<=2,"page budget");equal(ref,paged);
    auto snapshot=paged.clone();auto image=ref.state_image();
    for(unsigned pass=0;pass<3;++pass){
        auto hs=ref.handles();
        for(std::size_t i=0;i<hs.size();++i){auto h=hs[i];auto a=ref.get(h);a.carbon+=3;a.age++;ref.update(h,a);paged.update(h,a);
            if(i%7==0){auto to=a.position;to.x+=1024;check(ref.move(h,to,[](Tile){return true;})&&paged.move(h,to,[](Tile){return true;}),"movement");}
            if(i%11==0){check(ref.erase(h)&&paged.erase(h)&&!paged.contains(h),"retired handle");}}
        for(unsigned i=0;i<300;++i)check(ref.spawn(animal(i+pass*300))==paged.spawn(animal(i+pass*300)),"allocator reuse");
        paged.flush_pages();equal(ref,paged);check(paged.cached_pages()<=2,"bounded page cache");
    }
    check(snapshot.state_image()==image,"immutable clone");
    auto copy=paged.clone();copy.make_resident();check(!copy.paged(),"resident promotion");equal(ref,copy);
    auto stale=ref.handles().front();auto stock=paged.get(stale);stock.species=99;
    try{paged.update(stale,stock);throw std::runtime_error("identity mutation accepted");}catch(const std::invalid_argument&){}equal(ref,paged);
    try{paged.page_to_disk(t.path/"missing",2);throw std::runtime_error("invalid scratch accepted");}catch(const std::invalid_argument&){}equal(ref,paged);
    // A fresh clone has no cached pages, so disk damage cannot be hidden by its cache.
    auto corrupted=paged.clone();auto old=corrupted.totals();
    for(const auto& e:fs::directory_iterator(t.path)){if(e.is_directory()){std::ofstream out(e.path()/"page.eco",std::ios::app);out<<'x';}}
    try{corrupted.erase(corrupted.handles().front());throw std::runtime_error("corrupt page accepted");}catch(const std::invalid_argument&){}
    check(corrupted.size()==ref.size()&&corrupted.totals().carbon==old.carbon,"failed erase rollback");
    std::cout<<"4096 animals, 3 mutation passes, identity and rollback passed\n";
}
void write_failure(){
    Temp t;Population ref(1024);for(unsigned i=0;i<512;++i)ref.spawn(animal(i));ref.page_to_disk(t.path,1);auto old=ref.state_image();auto staged=ref.clone();auto h=staged.handles().front();auto a=staged.get(h);++a.carbon;staged.update(h,a);
    auto moved=t.path; moved+="-offline";fs::rename(t.path,moved);
    bool failed=false;try{staged.flush_pages();}catch(const std::exception&){failed=true;}fs::rename(moved,t.path);
    check(failed&&ref.state_image()==old&&staged.get(h).carbon==a.carbon,"failed flush leaves source and dirty cache intact");
    staged.flush_pages();auto copy=staged.clone();check(copy.get(h).carbon==a.carbon&&ref.state_image()==old,"retry flush and clone");
}
void large(){Temp t;Population p(100000);for(unsigned i=0;i<100000;++i)p.spawn(animal(i));auto image=p.state_image();p.page_to_disk(t.path,4);check(p.state_image()==image&&p.cached_pages()<=4,"100k round trip");auto copy=p.clone();for(auto h:copy.handles()){auto a=copy.get(h);a.carbon++;copy.update(h,a);}copy.flush_pages();check(copy.totals().carbon==p.totals().carbon+100000&&p.state_image()==image,"100k independent update");std::cout<<"100000 animals, at most 4 cached pages, exact snapshot isolation passed\n";}
}
int main(int argc,char**){try{if(argc>1)large();else {run();write_failure();}}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
