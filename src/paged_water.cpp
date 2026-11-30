#include <eco/paged_water.hpp>
#include <atomic>
#include <chrono>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace eco::aquatic {
namespace {
namespace fs=std::filesystem;
void require(bool b,const char* m){if(!b)throw std::invalid_argument(m);}
constexpr BodyId page_width=256;
constexpr std::size_t page_bytes=128*1024;
BodyId bucket(BodyId id){return id/page_width;}
std::string filename(BodyId key){return "water-"+std::to_string(key)+".eco";}
std::uint64_t digest(const std::string& bytes){std::uint64_t h=UINT64_C(14695981039346656037);for(unsigned char c:bytes){h^=c;h*=UINT64_C(1099511628211);}return h;}
void add(Totals& a,Totals b){a.water+=b.water;a.carbon+=b.carbon;a.nitrogen+=b.nitrogen;a.oxygen+=b.oxygen;}
std::string encode(const std::map<BodyId,Body>& bodies){
    std::ostringstream out;out.imbue(std::locale::classic());out<<bodies.size()<<'\n';
    for(const auto& e:bodies){const auto& b=e.second;out<<e.first<<' '<<b.capacity<<' '<<b.water<<' '<<b.oxygen<<' '<<b.mineral_n;
        for(auto s:{b.producer,b.grazer,b.predator,b.detritus})out<<' '<<s.carbon<<' '<<s.nitrogen;
        out<<' '<<b.production<<' '<<b.grazing<<' '<<b.hunting<<' '<<b.respiration<<' '<<b.aeration<<'\n';}
    return out.str();
}
struct Delta{Totals incoming,outgoing;};
}
struct PagedHydroscape::Revision {
    struct Page{std::size_t size;std::uint64_t hash;};
    fs::path directory;
    std::map<BodyId,Page> pages;
    ~Revision(){std::error_code ec;for(const auto& e:pages)fs::remove(directory/filename(e.first),ec);if(!directory.empty())fs::remove(directory,ec);}
};
std::shared_ptr<PagedHydroscape::Revision> PagedHydroscape::new_revision(const fs::path& scratch){
    static std::atomic<std::uint64_t> sequence{0};auto revision=std::make_shared<Revision>();
    for(unsigned i=0;i<128;++i){auto name="eco-water-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(sequence.fetch_add(1));auto path=scratch/name;if(fs::create_directory(path)){revision->directory=std::move(path);break;}}
    require(!revision->directory.empty(),"cannot reserve water revision");return revision;
}
void PagedHydroscape::write_page(Revision& revision,BodyId key,const std::map<BodyId,Body>& bodies,bool replace){
    auto bytes=encode(bodies);require(!bodies.empty()&&bodies.size()<=page_width&&bytes.size()<=page_bytes,"invalid water page size");
    auto path=revision.directory/filename(key);
    auto entry=Revision::Page{bytes.size(),digest(bytes)};
    if(replace)revision.pages.at(key)=entry;
    else require(revision.pages.emplace(key,entry).second,"duplicate water page");
    std::ofstream out(path,std::ios::binary|std::ios::trunc);require(bool(out),"water page open");out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));out.close();require(bool(out),"water page write");
}
Hydroscape PagedHydroscape::read_page(BodyId key)const{
    const auto& info=revision_->pages.at(key);auto path=revision_->directory/filename(key);
    require(fs::is_regular_file(path)&&!fs::is_symlink(path)&&fs::file_size(path)==info.size,"water page size mismatch");
    std::ifstream in(path,std::ios::binary);require(bool(in),"water page open");std::string bytes(info.size,'\0');in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));require(bool(in)&&in.peek()==std::char_traits<char>::eof()&&!in.bad()&&digest(bytes)==info.hash,"water page checksum");
    std::istringstream rows(bytes);rows.imbue(std::locale::classic());std::size_t count=0;require(bool(rows>>count)&&count&&count<=page_width,"water page count");
    Hydroscape result;
    for(std::size_t i=0;i<count;++i){BodyId id=0;Body b;require(bool(rows>>id>>b.capacity>>b.water>>b.oxygen>>b.mineral_n)&&bucket(id)==key,"water page record");
        for(auto* s:{&b.producer,&b.grazer,&b.predator,&b.detritus})require(bool(rows>>s->carbon>>s->nitrogen),"water page stock");
        require(bool(rows>>b.production>>b.grazing>>b.hunting>>b.respiration>>b.aeration),"water page rate");result.insert(id,b);}
    require(encode(result.bodies_)==bytes,"noncanonical water page");return result;
}
PagedHydroscape PagedHydroscape::create(const Hydroscape& source,const fs::path& scratch){
    require(fs::is_directory(scratch),"invalid water scratch directory");PagedHydroscape result;result.scratch_=fs::absolute(scratch);result.links_=source.links();result.flux_=source.flux();auto revision=new_revision(result.scratch_);
    std::map<BodyId,Body> page;BodyId key=0;
    for(const auto& e:source.bodies()){auto next=bucket(e.first);if(!page.empty()&&key!=next){write_page(*revision,key,page);page.clear();}key=next;page.emplace(e);}
    if(!page.empty())write_page(*revision,key,page);
    result.revision_=std::move(revision);return result;
}
std::size_t PagedHydroscape::page_count()const noexcept{return revision_->pages.size();}
Body PagedHydroscape::read(BodyId id)const{return read_page(bucket(id)).bodies().at(id);}
bool PagedHydroscape::contains(BodyId id)const{return revision_->pages.count(bucket(id))&&read_page(bucket(id)).bodies().count(id);}
Totals PagedHydroscape::totals()const{Totals out;for(const auto& e:revision_->pages)add(out,read_page(e.first).totals());return out;}
Hydroscape PagedHydroscape::materialize()const{Hydroscape out;for(const auto& e:revision_->pages){auto page=read_page(e.first);out.bodies_.merge(page.bodies_);}out.links_=links_;out.flux_=flux_;return out;}
void PagedHydroscape::step(){
    // Transfers are computed against prior-day stocks, never partially updated bodies.
    std::map<BodyId,Delta> delta;Totals before,after;Flux flux;auto link=links_.begin();
    for(const auto& e:revision_->pages){auto page=read_page(e.first);add(before,page.totals());
        while(link!=links_.end()&&bucket(link->source)==e.first){auto flow=Hydroscape::flow(page.bodies_.at(link->source),link->fraction);add(delta[link->source].outgoing,flow);add(delta[link->target].incoming,flow);++link;}}
    require(link==links_.end(),"missing water source page");auto next=new_revision(scratch_);
    for(const auto& e:revision_->pages){auto page=read_page(e.first);
        for(auto& row:page.bodies_){auto it=delta.find(row.first);auto& b=row.second;
            if(it!=delta.end()){const auto& in=it->second.incoming;const auto& out=it->second.outgoing;require(b.water>=out.water&&b.mineral_n>=out.nitrogen&&b.oxygen>=out.oxygen,"water transfer underflow");b.water=b.water-out.water+in.water;b.mineral_n=b.mineral_n-out.nitrogen+in.nitrogen;b.oxygen=b.oxygen-out.oxygen+in.oxygen;delta.erase(it);}
            Hydroscape::advance_body(b,flux);}
        add(after,page.totals());write_page(*next,e.first,page.bodies_);}
    require(delta.empty()&&before.water==after.water+flux.water_out&&before.carbon+flux.carbon_in==after.carbon+flux.carbon_out&&before.nitrogen==after.nitrogen+flux.nitrogen_out&&before.oxygen+flux.oxygen_in==after.oxygen+flux.oxygen_out,"paged aquatic budget mismatch");
    revision_=std::move(next);flux_=flux;
}
void PagedHydroscape::step(landscape::Landscape& land,const Ports& ports){
    if(ports.empty()){step();return;}
    auto staged_land=Hydroscape::port_window(land,ports);
    auto staged=*this;
    auto revision=new_revision(scratch_);
    // Copy immutable pages one at a time. Only the private staging revision is writable.
    for(const auto& e:revision_->pages)write_page(*revision,e.first,read_page(e.first).bodies_);
    staged.revision_=revision;
    Hydroscape current;
    BodyId key=0;bool loaded=false;
    for(const auto& p:ports){
        const auto id=p.first.second,next=bucket(id);
        if(!loaded||next!=key){
            if(loaded)write_page(*revision,key,current.bodies_,true);
            current=staged.read_page(next);key=next;loaded=true;
        }
        Hydroscape::balance_port(staged_land,p.first.first,current.bodies_.at(id),p.second);
    }
    if(loaded)write_page(*revision,key,current.bodies_,true);
    staged.step();
    Hydroscape::publish_ports(land,staged_land);*this=std::move(staged);
}
}
