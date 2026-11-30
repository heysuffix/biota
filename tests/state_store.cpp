#include <eco/ecosystem.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
using namespace eco::ecosystem;
namespace fs=std::filesystem;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Temp{fs::path path=fs::temp_directory_path()/("eco-state-store-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"scratch");}~Temp(){std::error_code ec;fs::remove_all(path,ec);}};
void run(){
    Temp t;StateStore s;
    for(unsigned i=0;i<4096;++i){State st;st.group={0,1};st.memory=Coord{-1,2};st.memories.push_back({{-1,2},10,100});st.infections.emplace(1,Infection{3,0});Pregnancy p;p.due=12;p.father={0,1};p.carbon=40;p.nitrogen=8;st.pregnancy=p;check(s.emplace({i,1},st),"insert");}
    check(s.pregnancy_totals().carbon==4096*40,"pregnancy total");s.page_to_disk(t.path,2);auto copy=s;
    for(unsigned i=0;i<4096;++i){auto st=s.at({i,1});check(st.group.slot==0&&st.memory->x==-1&&st.memories.at(0).day==10&&st.infections.at(1).remaining==3&&st.pregnancy->genome.alleles[0][0]==1000,"state round trip");if(i%2==0){st.pregnancy.reset();s.put({i,1},st);}else{s.erase({i,1});check(s.emplace({i,2},{}),"generation reuse");}check(s.cached_pages()<=2,"cache bound");}
    s.flush_pages();check(s.pregnancy_totals().carbon==0&&s.size()==4096&&copy.pregnancy_totals().carbon==4096*40,"copy and stock isolation");
    auto resident=s;resident.make_resident();check(resident.cached_pages()==0&&resident.at({1,2}).infections.empty(),"promotion");
    auto corrupt=copy;for(auto& e:fs::directory_iterator(t.path))if(e.is_directory()){std::ofstream out(e.path()/"page.eco",std::ios::app);out<<'x';}
    bool rejected=false;try{corrupt.erase({0,1});}catch(const std::invalid_argument&){rejected=true;}check(rejected&&corrupt.size()==4096&&corrupt.pregnancy_totals().carbon==4096*40,"corruption rollback");
}
}
int main(){try{run();std::cout<<"4096 behavioral states, bounded cache, pregnancy ledger and isolation passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
