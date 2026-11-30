#include <eco/state_pages.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace eco::streaming;
namespace fs=std::filesystem;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
std::uint64_t digest(const std::string& s){std::uint64_t h=UINT64_C(14695981039346656037);for(unsigned char c:s){h^=c;h*=UINT64_C(1099511628211);}return h;}
struct Temp{fs::path path=fs::temp_directory_path()/ ("eco-state-pages-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));Temp(){check(fs::create_directory(path),"temp");}~Temp(){std::error_code ec;fs::remove_all(path,ec);}};
template<class F>void rejects(F f){try{f();}catch(const std::invalid_argument&){return;}throw std::runtime_error("invalid archive accepted");}
std::string frame(const std::string& land,const std::string& pop,const std::string& records){auto body=land+pop+records;return "ECO-SYSTEM 2 "+std::to_string(land.size())+" "+std::to_string(pop.size())+" "+std::to_string(body.size())+" "+std::to_string(digest(body))+"\n"+body;}
std::string join(const std::vector<StateFragment>& fs){std::string result;for(const auto& f:fs)result+=f.bytes;return result;}
void sparse(){
    Temp t;
    auto pop=std::string("4 3 2\n2 0\n3 1\n4 0\n2 0 \n1 3 1 -16385 16384 200 20 500 30 0 4294967295 0 4294967295 0 1000 1000 1000 1000 1000 1000 1000 1000 1000 1000 1000 1000\n");
    auto image=frame("terrain\n",pop,"A 1 3 4294967295 0 0\n");auto pages=StatePages::write(t.path/"sparse",image);
    check(pages.restore()==image&&join(pages.read({StatePageKind::fauna,-2,1})).find("A 1 3 ")!=std::string::npos,"sparse allocator and generation records");
    auto invalid=frame("terrain\n",pop,"A 1 2 4294967295 0 0\n");rejects([&]{(void)StatePages::write(t.path/"bad",invalid);});
}
void run(){
    Temp t;constexpr unsigned n=100000;std::string pop=std::to_string(n)+" "+std::to_string(n)+" 0\n",meta="S 1 0\n";
    for(unsigned i=0;i<n;++i)pop+="1 1\n";
    pop+='\n';
    for(unsigned i=0;i<n;++i){auto id=std::to_string(i);auto x=i%2?-1:16384;pop+=id+" 1 1 "+std::to_string(x)+" 0 200 20 500 30 0 4294967295 0 4294967295 0 1000 1000 1000 1000 1000 1000 1000 1000 1000 1000 1000 1000\n";meta+="A "+id+" 1 4294967295 0 0\n";}
    meta+="M 1 1 -1 0 1 100\nG 1 1 3 2 1 40 4 0\nP -1 0 1 100\nW 257 1000\nL 257 1 10\nE -1 0 257 100\n";
    auto image=frame(std::string(80000,'x')+"\n",pop,meta);auto archive=StatePages::write(t.path/"pages",image);check(archive.page_count()>100,"multi-page archive");
    auto opened=StatePages::open(t.path/"pages");check(opened.restore()==image,"byte restoration");
    for(std::size_t i=0;i<opened.page_count();++i){auto page=opened.read_page(i);std::size_t bytes=0;for(const auto& f:page)bytes+=12+f.bytes.size();check(bytes<=65536,"bounded page");}
    auto negative=join(opened.read({StatePageKind::fauna,-1,0}));check(negative.find("M 1 1 -1 0 1 100\n")!=std::string::npos&&negative.find("A 0 1 ")==std::string::npos,"negative chunk and animal state");
    check(join(opened.read({StatePageKind::aquatic,1,0}))=="W 257 1000\nL 257 1 10\nE -1 0 257 100\n","aquatic page selection");
    check(join(opened.read({StatePageKind::pathogen,-1,0}))=="P -1 0 1 100\n","pathogen page selection");
    check(opened.read({StatePageKind::fauna,99,99}).empty(),"missing key");
    rejects([&]{(void)StatePages::write(t.path/"pages",image);});rejects([&]{(void)StatePages::write(t.path/"bad",image+"x");});check(!fs::exists(t.path/"bad"),"invalid write leaves no archive");
    {std::ofstream out(t.path/"pages"/"page-0.eco",std::ios::app);out<<'x';}
    check(join(opened.read({StatePageKind::aquatic,1,0})).find("W 257")!=std::string::npos,"unrelated corruption does not force a full read");rejects([&]{(void)opened.restore();});
    {std::ofstream out(t.path/"pages"/"manifest.eco",std::ios::app);out<<'x';}rejects([&]{(void)StatePages::open(t.path/"pages");});
    std::cout<<n<<" animal records, "<<archive.page_count()<<" pages, selective reads and exact reconstruction passed\n";
}
}
int main(){try{run();sparse();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
