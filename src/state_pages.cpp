#include <eco/state_pages.hpp>
#include <algorithm>
#include <charconv>
#include <fstream>
#include <locale>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <tuple>

namespace eco::streaming {
namespace {
namespace fs=std::filesystem;
using U=std::uint64_t;
constexpr U image_limit=1024ull*1024*1024, index_limit=64ull*1024*1024;
constexpr std::size_t page_limit=65536, page_count_limit=1000000;
void require(bool ok,const char* message){if(!ok)throw std::invalid_argument(message);}
U digest(std::string_view s){U h=UINT64_C(14695981039346656037);for(unsigned char c:s){h^=c;h*=UINT64_C(1099511628211);}return h;}
struct Tokens {
    std::string_view s;
    std::string_view next(){auto start=s.find_first_not_of(' ');require(start!=s.npos,"missing page field");s.remove_prefix(start);auto n=s.find(' ');auto t=s.substr(0,n);s.remove_prefix(t.size());return t;}
    template<class T>T number(){auto t=next();T v{};auto r=std::from_chars(t.data(),t.data()+t.size(),v);require(r.ec==std::errc{}&&r.ptr==t.data()+t.size(),"invalid page field");return v;}
};
std::string_view line(std::string_view s,std::size_t& p){require(p<s.size(),"missing checkpoint line");auto n=s.find('\n',p);require(n!=s.npos,"unterminated checkpoint line");auto r=s.substr(p,n-p);p=n+1;return r;}
std::int64_t floor_div(std::int64_t n,std::int64_t d){auto q=n/d;return q-(n%d<0);}
StatePageKey spatial(StatePageKind kind,std::int64_t x,std::int64_t y,std::int64_t scale){return {kind,floor_div(x,scale),floor_div(y,scale)};}
StatePageKey water(U id){require(id&&id<=UINT32_MAX,"invalid aquatic page ID");return {StatePageKind::aquatic,static_cast<std::int64_t>(id/256),0};}
std::string filename(std::size_t i){return "page-"+std::to_string(i)+".eco";}
void write_file(const fs::path& p,const std::string& s){std::ofstream out(p,std::ios::binary|std::ios::trunc);require(bool(out),"page file open");out.write(s.data(),static_cast<std::streamsize>(s.size()));out.close();require(bool(out),"page file write");}
std::string read_file(const fs::path& p,U limit){require(fs::is_regular_file(p)&&!fs::is_symlink(p),"page file type");auto n=fs::file_size(p);require(n<=limit,"page file limit");std::ifstream in(p,std::ios::binary);require(bool(in),"page file open");std::string s(static_cast<std::size_t>(n),'\0');in.read(s.data(),static_cast<std::streamsize>(n));require(bool(in)&&in.peek()==std::char_traits<char>::eof()&&!in.bad(),"page file read");return s;}
void put(std::string& s,U value,unsigned n){for(unsigned i=0;i<n;++i)s.push_back(static_cast<char>((value>>(8*i))&255));}
U get(std::string_view s,std::size_t& p,unsigned n){require(n<=s.size()-p,"truncated page frame");U v=0;for(unsigned i=0;i<n;++i)v|=U(static_cast<unsigned char>(s[p++]))<<(8*i);return v;}
struct Range{std::size_t offset,size;};
using Groups=std::map<StatePageKey,std::vector<Range>>;
Groups partition(const std::string& image){
    require(!image.empty()&&image.size()<=image_limit,"checkpoint image limit");std::string_view s(image);std::size_t p=0;
    Tokens h{line(s,p)};require(h.next()=="ECO-SYSTEM","checkpoint magic");auto version=h.number<unsigned>();auto land=h.number<U>(),pop=h.number<U>(),body=h.number<U>(),hash=h.number<U>();
    require((version==1||version==2)&&h.s.empty()&&body==s.size()-p&&land<=body&&pop<=body-land&&digest(s.substr(p))==hash,"checkpoint framing");
    const auto end_pop=p+land+pop;p+=land;
    Tokens ph{line(s,p)};auto capacity=ph.number<U>(),slots=ph.number<U>(),free=ph.number<U>();require(capacity&&capacity<=1000000&&slots<=capacity&&free<=slots&&ph.s.empty(),"population page bounds");
    U live=0;for(U i=0;i<slots;++i){Tokens row{line(s,p)};auto generation=row.number<U>(),active=row.number<U>();require(generation&&generation<=UINT32_MAX&&active<=1&&row.s.empty(),"slot page record");live+=active;}
    (void)line(s,p);require(p<=end_pop&&live<=slots,"population framing");
    Groups groups;auto add=[&](StatePageKey key,std::size_t start,std::size_t end){while(start<end){auto n=std::min(end-start,page_limit-12);groups[key].push_back({start,n});start+=n;}};
    add({},0,p);std::map<std::pair<U,U>,StatePageKey> animals;
    for(U i=0;i<live;++i){auto start=p;Tokens row{line(s,p)};auto slot=row.number<U>(),gen=row.number<U>();(void)row.number<U>();auto x=row.number<std::int64_t>(),y=row.number<std::int64_t>();auto key=spatial(StatePageKind::fauna,x,y,16384);require(slot<slots&&gen&&gen<=UINT32_MAX&&animals.emplace(std::make_pair(slot,gen),key).second,"invalid animal page handle");add(key,start,p);}
    require(p==end_pop,"population page length");
    while(p<s.size()){
        auto start=p;Tokens row{line(s,p)};auto tag=row.next();StatePageKey key{};
        if(tag=="A"||tag=="M"||tag=="G"){auto slot=row.number<U>(),gen=row.number<U>();auto it=animals.find({slot,gen});require(it!=animals.end(),"missing animal page handle");key=it->second;}
        else if(tag=="W"||tag=="L")key=water(row.number<U>());
        else if(tag=="E"){(void)row.number<std::int64_t>();(void)row.number<std::int64_t>();key=water(row.number<U>());}
        else if(tag=="P"){auto x=row.number<std::int64_t>(),y=row.number<std::int64_t>();key=spatial(StatePageKind::pathogen,x,y,16);}
        else require(tag=="S"||tag=="T"||tag=="I"||tag=="B"||tag=="R","unknown page record");
        add(key,start,p);
    }
    return groups;
}
}
bool operator<(StatePageKey a,StatePageKey b)noexcept{return std::tie(a.kind,a.x,a.y)<std::tie(b.kind,b.x,b.y);}
bool operator==(StatePageKey a,StatePageKey b)noexcept{return a.kind==b.kind&&a.x==b.x&&a.y==b.y;}
std::string StatePages::manifest()const{
    std::ostringstream out;out.imbue(std::locale::classic());out<<"ECO-STATE-PAGES 1 "<<size_<<' '<<hash_<<' '<<pages_.size()<<'\n';
    for(const auto& p:pages_)out<<static_cast<unsigned>(p.key.kind)<<' '<<p.key.x<<' '<<p.key.y<<' '<<p.size<<' '<<p.hash<<'\n';
    auto body=out.str();out<<"END "<<digest(body)<<'\n';return out.str();
}
StatePages StatePages::write(const fs::path& directory,const std::string& image){
    auto groups=partition(image);StatePages out;out.directory_=fs::absolute(directory);out.size_=image.size();out.hash_=digest(image);
    require(fs::create_directory(out.directory_),"page directory exists");
    try{
        for(const auto& e:groups){std::string page;auto flush=[&]{if(page.empty())return;require(out.pages_.size()<page_count_limit,"too many state pages");write_file(out.directory_/filename(out.pages_.size()),page);out.pages_.push_back({e.first,page.size(),digest(page)});page.clear();};
            for(auto r:e.second){if(page.size()+12+r.size>page_limit)flush();put(page,r.offset,8);put(page,r.size,4);page.append(image,r.offset,r.size);}flush();}
        auto index=out.manifest();require(index.size()<=index_limit,"page index limit");write_file(out.directory_/"manifest.tmp",index);fs::rename(out.directory_/"manifest.tmp",out.directory_/"manifest.eco");
    }catch(...){std::error_code ec;fs::remove_all(out.directory_,ec);throw;}
    return out;
}
StatePages StatePages::open(const fs::path& directory){
    StatePages out;out.directory_=fs::absolute(directory);auto index=read_file(out.directory_/"manifest.eco",index_limit);std::istringstream in(index);in.imbue(std::locale::classic());std::string magic;unsigned version=0;std::size_t count=0;
    require(bool(in>>magic>>version>>out.size_>>out.hash_>>count)&&magic=="ECO-STATE-PAGES"&&version==1&&out.size_&&out.size_<=image_limit&&count&&count<=page_count_limit,"invalid page index");
    out.pages_.reserve(count);U total=0;
    for(std::size_t i=0;i<count;++i){unsigned kind=0;Page p;require(bool(in>>kind>>p.key.x>>p.key.y>>p.size>>p.hash)&&kind<=3&&p.size>12&&p.size<=page_limit,"invalid page entry");p.key.kind=static_cast<StatePageKind>(kind);require(!i||!(p.key<out.pages_.back().key),"unordered pages");total+=p.size;out.pages_.push_back(p);}
    require(total>=out.size_&&out.manifest()==index,"noncanonical page index");return out;
}
std::vector<StatePageKey> StatePages::keys()const{std::vector<StatePageKey> result;for(const auto& p:pages_)if(result.empty()||!(p.key==result.back()))result.push_back(p.key);return result;}
std::vector<StateFragment> StatePages::read_page(std::size_t index)const{
    const auto& entry=pages_.at(index);auto data=read_file(directory_/filename(index),entry.size);require(data.size()==entry.size&&digest(data)==entry.hash,"state page checksum");std::vector<StateFragment> result;std::size_t p=0;U end=0;
    while(p<data.size()){auto offset=get(data,p,8),size=get(data,p,4);require(size&&offset>=end&&offset<=size_&&size<=size_-offset&&size<=data.size()-p,"invalid page range");result.push_back({offset,data.substr(p,static_cast<std::size_t>(size))});p+=static_cast<std::size_t>(size);end=offset+size;}
    return result;
}
std::vector<StateFragment> StatePages::read(StatePageKey key)const{
    std::vector<StateFragment> result;auto it=std::lower_bound(pages_.begin(),pages_.end(),key,[](const Page& p,StatePageKey k){return p.key<k;});U end=0;
    for(;it!=pages_.end()&&it->key==key;++it)for(auto& f:read_page(static_cast<std::size_t>(it-pages_.begin()))){require(f.offset>=end,"overlapping page ranges");end=f.offset+f.bytes.size();result.push_back(std::move(f));}
    return result;
}
std::string StatePages::restore()const{
    std::string result(static_cast<std::size_t>(size_),'\0');std::vector<std::pair<U,U>> ranges;
    for(std::size_t i=0;i<pages_.size();++i)for(const auto& f:read_page(i)){result.replace(static_cast<std::size_t>(f.offset),f.bytes.size(),f.bytes);ranges.emplace_back(f.offset,f.offset+f.bytes.size());}
    std::sort(ranges.begin(),ranges.end());U end=0;for(auto r:ranges){require(r.first==end,"state page coverage");end=r.second;}
    require(end==size_&&digest(result)==hash_,"state image checksum");return result;
}
}
