#include <eco/ecosystem.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace eco::ecosystem {
namespace {
namespace fs=std::filesystem;
void require(bool ok,const char* message){if(!ok)throw std::invalid_argument(message);}
using Records=std::map<Handle,State>;
constexpr unsigned width=256;
constexpr std::size_t byte_limit=512*1024;
std::uint64_t checksum(const std::string& bytes){std::uint64_t h=UINT64_C(14695981039346656037);for(unsigned char c:bytes){h^=c;h*=UINT64_C(1099511628211);}return h;}
void validate_state(Handle h,const State& s){
    require(h.slot<fauna::population_limit&&h.generation&&s.infections.size()<=16&&s.memories.size()<=4,"invalid behavior state bounds");
    for(const auto& i:s.infections)require(i.first&&!(i.second.remaining&&i.second.immune),"invalid infection state");
    for(const auto& m:s.memories)require(m.quality<=10000,"invalid memory quality");
    if(s.pregnancy){const auto& p=*s.pregnancy;require(p.carbon&&p.carbon<=fauna::resource_limit&&p.nitrogen<=fauna::resource_limit,"invalid gestation stocks");for(auto pair:p.genome.alleles)for(auto a:pair)require(a>=500&&a<=1500,"invalid gestation alleles");}
}
std::string encode(unsigned key,const Records& rows){
    std::ostringstream out;out.imbue(std::locale::classic());out<<"ECO-BEHAVIOR 1 "<<key<<' '<<rows.size()<<'\n';
    for(const auto& e:rows){const auto& s=e.second;out<<e.first.slot<<' '<<e.first.generation<<' '<<s.group.slot<<' '<<s.group.generation<<' '<<bool(s.memory);if(s.memory)out<<' '<<s.memory->x<<' '<<s.memory->y;
        out<<' '<<s.infections.size();for(auto i:s.infections)out<<' '<<i.first<<' '<<i.second.remaining<<' '<<i.second.immune;
        out<<' '<<s.memories.size();for(auto m:s.memories)out<<' '<<m.position.x<<' '<<m.position.y<<' '<<m.day<<' '<<m.quality;
        out<<' '<<bool(s.pregnancy);if(s.pregnancy){const auto& p=*s.pregnancy;out<<' '<<p.due<<' '<<p.father.slot<<' '<<p.father.generation<<' '<<p.carbon<<' '<<p.nitrogen<<' '<<p.female;for(auto pair:p.genome.alleles)out<<' '<<pair[0]<<' '<<pair[1];}out<<'\n';}
    return out.str();
}
Records decode(unsigned key,const std::string& bytes){
    std::istringstream in(bytes);in.imbue(std::locale::classic());std::string magic;unsigned version=0,id=0,count=0;
    require(bool(in>>magic>>version>>id>>count)&&magic=="ECO-BEHAVIOR"&&version==1&&id==key&&count<=width,"invalid behavior page header");Records rows;
    for(unsigned i=0;i<count;++i){Handle h;State s;unsigned memory=0,n=0,preg=0;
        require(bool(in>>h.slot>>h.generation>>s.group.slot>>s.group.generation>>memory)&&h.slot/width==key&&h.generation&&memory<=1,"invalid behavior handle");
        if(memory){Coord p;require(bool(in>>p.x>>p.y),"invalid memory");s.memory=p;}
        require(bool(in>>n)&&n<=16,"invalid infection count");for(unsigned j=0;j<n;++j){unsigned strain=0;Infection x;require(bool(in>>strain>>x.remaining>>x.immune)&&strain&&s.infections.emplace(strain,x).second,"invalid infection");}
        require(bool(in>>n)&&n<=4,"invalid memory count");for(unsigned j=0;j<n;++j){MemorySite m;require(bool(in>>m.position.x>>m.position.y>>m.day>>m.quality),"invalid remembered site");s.memories.push_back(m);}
        require(bool(in>>preg)&&preg<=1,"invalid pregnancy flag");if(preg){Pregnancy p;unsigned female=0;require(bool(in>>p.due>>p.father.slot>>p.father.generation>>p.carbon>>p.nitrogen>>female)&&female<=1&&p.carbon<=fauna::resource_limit&&p.nitrogen<=fauna::resource_limit,"invalid pregnancy");p.female=female;for(auto& pair:p.genome.alleles)require(bool(in>>pair[0]>>pair[1])&&pair[0]>=500&&pair[0]<=1500&&pair[1]>=500&&pair[1]<=1500,"invalid pregnancy genome");s.pregnancy=p;}
        validate_state(h,s);require(rows.emplace(h,std::move(s)).second,"duplicate behavior handle");}
    require(encode(key,rows)==bytes,"noncanonical behavior page");return rows;
}
}
struct StateStore::Pages {
    struct File{fs::path directory,path;std::size_t size=0;std::uint64_t hash=0;~File(){std::error_code ec;if(!path.empty())fs::remove(path,ec);if(!directory.empty())fs::remove(directory,ec);}};
    struct Entry{Records rows;bool dirty=false;std::uint64_t used=0;};
    fs::path scratch;std::size_t budget;mutable std::map<unsigned,std::shared_ptr<const File>> disk;mutable std::map<unsigned,Entry> cache;mutable std::uint64_t clock=0;
    Pages(const fs::path& dir,std::size_t n):scratch(fs::absolute(dir)),budget(n){require(n&&n<=64&&fs::is_directory(scratch),"invalid behavior page budget or directory");}
    Records read(unsigned key)const{auto i=disk.find(key);if(i==disk.end())return {};const auto& f=*i->second;require(fs::is_regular_file(f.path)&&!fs::is_symlink(f.path)&&fs::file_size(f.path)==f.size&&f.size<=byte_limit,"invalid behavior page file");std::ifstream in(f.path,std::ios::binary);std::string bytes(f.size,'\0');in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));require(bool(in)&&in.peek()==std::char_traits<char>::eof()&&!in.bad()&&checksum(bytes)==f.hash,"behavior page checksum");return decode(key,bytes);}
    std::shared_ptr<const File> store(unsigned key,const Records& rows)const{auto bytes=encode(key,rows);require(bytes.size()<=byte_limit,"behavior page size");static std::atomic<std::uint64_t> serial{0};auto f=std::make_shared<File>();for(unsigned i=0;i<128;++i){auto p=scratch/("eco-behavior-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(serial.fetch_add(1)));if(fs::create_directory(p)){f->directory=std::move(p);break;}}require(!f->directory.empty(),"cannot reserve behavior page");f->path=f->directory/"page.eco";f->size=bytes.size();f->hash=checksum(bytes);std::ofstream out(f->path,std::ios::binary|std::ios::trunc);require(bool(out),"cannot open behavior page");out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));out.close();require(bool(out),"cannot write behavior page");return f;}
    void flush(unsigned key,Entry& e)const{if(!e.dirty)return;if(e.rows.empty())disk.erase(key);else disk.insert_or_assign(key,store(key,e.rows));e.dirty=false;}
    void flush_all()const{for(auto& e:cache)flush(e.first,e.second);}
    Entry& touch(unsigned key)const{auto found=cache.find(key);if(found!=cache.end()){found->second.used=++clock;return found->second;}if(cache.size()==budget){auto old=std::min_element(cache.begin(),cache.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});flush(old->first,old->second);cache.erase(old);}return cache.emplace(key,Entry{read(key),false,++clock}).first->second;}
    std::shared_ptr<Pages> clone()const{flush_all();auto p=std::make_shared<Pages>(scratch,budget);p->disk=disk;return p;}
};
StateStore::StateStore(const StateStore& other):pages_(other.pages_?other.pages_->clone():nullptr),resident_(other.resident_),keys_(other.keys_),stocks_(other.stocks_){}
StateStore& StateStore::operator=(const StateStore& other){if(this!=&other){StateStore next(other);*this=std::move(next);}return *this;}
State StateStore::at(Handle h)const{if(!count(h))throw std::out_of_range("missing behavior handle");return pages_?pages_->touch(h.slot/width).rows.at(h):resident_.at(h);}
void StateStore::adjust(const State& s,bool add)noexcept{if(s.pregnancy){if(add){stocks_.carbon+=s.pregnancy->carbon;stocks_.nitrogen+=s.pregnancy->nitrogen;}else{stocks_.carbon-=s.pregnancy->carbon;stocks_.nitrogen-=s.pregnancy->nitrogen;}}}
void StateStore::put(Handle h,State s){
    validate_state(h,s);auto old=at(h);const auto next_stock=s.pregnancy;
    if(pages_){auto& p=pages_->touch(h.slot/width);p.rows.at(h)=std::move(s);p.dirty=true;}else resident_.at(h)=std::move(s);
    adjust(old,false);State next;next.pregnancy=next_stock;adjust(next,true);
}
bool StateStore::emplace(Handle h,State s){validate_state(h,s);if(count(h))return false;auto first=keys_.lower_bound({h.slot,0});require(first==keys_.end()||first->slot!=h.slot,"duplicate behavior slot");auto inserted=keys_.insert(h);try{if(pages_){auto& p=pages_->touch(h.slot/width);p.rows.emplace(h,s);p.dirty=true;}else resident_.emplace(h,s);}catch(...){keys_.erase(inserted.first);throw;}adjust(s,true);return true;}
void StateStore::erase(Handle h){auto s=at(h);if(pages_){auto& p=pages_->touch(h.slot/width);p.rows.erase(h);p.dirty=true;}else resident_.erase(h);keys_.erase(h);adjust(s,false);}
void StateStore::clear(){*this=StateStore{};}
void StateStore::page_to_disk(const fs::path& directory,std::size_t budget){StateStore next;next.pages_=std::make_shared<Pages>(directory,budget);for(auto h:keys_)next.emplace(h,at(h));next.flush_pages();*this=std::move(next);}
void StateStore::make_resident(){if(!pages_)return;StateStore next;for(auto h:keys_)next.emplace(h,at(h));*this=std::move(next);}
void StateStore::flush_pages()const{if(pages_)pages_->flush_all();}
std::size_t StateStore::cached_pages()const noexcept{return pages_?pages_->cache.size():0;}
}
