#include <eco/regions.hpp>
#include <eco/coarse.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace eco::streaming {
namespace {
namespace fs=std::filesystem;
constexpr std::uint64_t max_file=1024ull*1024*1024;
constexpr std::size_t region_limit=4096;
void require(bool ok,const char* msg){if(!ok)throw std::invalid_argument(msg);}
std::uint64_t checksum(const std::string& s){std::uint64_t h=UINT64_C(14695981039346656037);for(unsigned char c:s){h^=c;h*=UINT64_C(1099511628211);}return h;}
void write_file(const fs::path& p,const std::string& s){require(s.size()<=max_file,"region file limit");std::ofstream out(p,std::ios::binary|std::ios::trunc);require(bool(out),"region file open");out.write(s.data(),static_cast<std::streamsize>(s.size()));out.close();require(bool(out),"region file write");}
std::string read_file(const fs::path& p,std::uint64_t limit){require(fs::is_regular_file(p)&&!fs::is_symlink(p),"region file type");auto n=fs::file_size(p);require(n<=limit,"region file limit");std::ifstream in(p,std::ios::binary);require(bool(in),"region file open");std::string s(static_cast<std::size_t>(n),'\0');in.read(s.data(),static_cast<std::streamsize>(s.size()));require(bool(in)&&in.peek()==std::char_traits<char>::eof()&&!in.bad(),"region file read");return s;}
std::string filename(unsigned id){return "region-"+std::to_string(id)+".eco";}
void sum_totals(landscape::Totals& a,landscape::Totals b){a.water+=b.water;a.carbon+=b.carbon;a.nitrogen+=b.nitrogen;}
}
struct CoupledRegions::Disk {
    fs::path directory,file;
    std::uint64_t size=0,hash=0;
    ~Disk(){std::error_code e;if(!file.empty())fs::remove(file,e);if(!directory.empty())fs::remove(directory,e);}
};
CoupledRegions::CoupledRegions(fs::path directory):directory_(fs::absolute(directory)){require(fs::is_directory(directory_),"invalid region scratch directory");}
std::shared_ptr<const CoupledRegions::Disk> CoupledRegions::store(const std::string& bytes,const fs::path& directory){
    static std::atomic<std::uint64_t> seq{0};auto disk=std::make_shared<Disk>();
    for(unsigned i=0;i<128;++i){auto p=directory/("eco-region-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(seq.fetch_add(1)));if(fs::create_directory(p)){disk->directory=std::move(p);break;}}
    require(!disk->directory.empty(),"cannot reserve region storage");disk->file=disk->directory/"state.eco";disk->size=bytes.size();disk->hash=checksum(bytes);write_file(disk->file,bytes);return disk;
}
std::string CoupledRegions::image(const Region& r){if(r.world)return r.world->save();require(bool(r.disk),"missing region storage");auto bytes=read_file(r.disk->file,r.disk->size);require(bytes.size()==r.disk->size&&checksum(bytes)==r.disk->hash,"corrupt region storage");return bytes;}
std::set<Coord> CoupledRegions::footprint(const landscape::Landscape& land){std::set<Coord> out;for(const auto& e:land.cells())out.insert(address(e.first).chunk);require(!out.empty(),"empty region");return out;}
void CoupledRegions::insert_region(unsigned id,Region r,std::uint64_t day){
    require(id&&!regions_.count(id)&&regions_.size()<region_limit,"invalid region id");require(regions_.empty()||day==day_,"region clock mismatch");
    std::set<Coord> occupied;for(const auto& e:regions_)occupied.insert(e.second.chunks.begin(),e.second.chunks.end());
    for(auto p:r.chunks)for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x)require(!occupied.count({p.x+x,p.y+y}),"regions share a causal boundary");
    regions_.emplace(id,std::move(r));day_=day;
}
void CoupledRegions::add(unsigned id,ecosystem::Ecosystem world){require(world.land().cells().size()<=landscape::cell_limit,"independent region cell limit");auto day=world.land().day();auto chunks=footprint(world.land());insert_region(id,Region{std::move(chunks),std::make_unique<ecosystem::Ecosystem>(std::move(world)),{},false,false},day);}
ecosystem::Ecosystem CoupledRegions::read(unsigned id)const{const auto& r=regions_.at(id);auto bytes=image(r);return r.coarse?scaling::CohortWorld::load(bytes).expand():ecosystem::Ecosystem::load(bytes);}
bool CoupledRegions::resident(unsigned id)const{return bool(regions_.at(id).world);}
bool CoupledRegions::is_coarse(unsigned id)const{return regions_.at(id).coarse;}
void CoupledRegions::allow_coarse(unsigned id,bool enabled){auto& r=regions_.at(id);if(!enabled&&r.coarse){auto bytes=read(id).save();auto disk=store(bytes,directory_);r.disk=std::move(disk);r.coarse=false;r.coarse_until=0;}r.coarse_allowed=enabled;}
std::size_t CoupledRegions::resident_count()const noexcept{std::size_t n=0;for(const auto& e:regions_)n+=bool(e.second.world);return n;}
landscape::Totals CoupledRegions::totals()const{landscape::Totals t;for(const auto& e:regions_){if(e.second.world)sum_totals(t,e.second.world->totals());else if(e.second.coarse)sum_totals(t,scaling::CohortWorld::load(image(e.second)).totals());else sum_totals(t,read(e.first).totals());}return t;}
void CoupledRegions::focus(const std::vector<Coord>& positions,std::size_t budget){focus_impl(positions,budget,0,0,1);}
void CoupledRegions::focus_checked(const std::vector<Coord>& positions,std::size_t budget,unsigned days,unsigned tolerance,unsigned workers){
    require(days&&days<=30&&tolerance<=2000&&workers&&workers<=64&&day_<=std::numeric_limits<std::uint64_t>::max()-days,"invalid checked focus");
    focus_impl(positions,budget,days,tolerance,workers);
}
void CoupledRegions::focus_impl(const std::vector<Coord>& positions,std::size_t budget,unsigned days,unsigned tolerance,unsigned workers){
    require(positions.size()<=64&&budget<=region_limit&&(!positions.empty()||!budget),"invalid region budget");
    std::vector<Coord> interests;for(auto p:positions)interests.push_back(address(p).chunk);
    std::vector<std::pair<std::uint64_t,unsigned>> ranking;
    for(const auto& e:regions_){auto d=std::numeric_limits<std::uint64_t>::max();for(auto p:e.second.chunks)for(auto q:interests){auto x=std::int64_t(p.x)-q.x,y=std::int64_t(p.y)-q.y;d=std::min(d,static_cast<std::uint64_t>((x<0?-x:x)+(y<0?-y:y)));}ranking.emplace_back(d,e.first);}
    std::sort(ranking.begin(),ranking.end());
    std::map<unsigned,std::unique_ptr<ecosystem::Ecosystem>> loaded;
    std::map<unsigned,std::pair<std::shared_ptr<const Disk>,bool>> spilled;
    std::map<unsigned,std::uint64_t> expiry;
    for(std::size_t i=0;i<ranking.size();++i){auto id=ranking[i].second;const auto& r=regions_.at(id);
        if(i<budget){if(!r.world)loaded.emplace(id,std::make_unique<ecosystem::Ecosystem>(read(id)));continue;}
        if(r.coarse)continue;
        if(r.coarse_allowed){auto world=read(id);if(scaling::CohortWorld::eligible(world)&&(!days||scaling::CohortWorld::audit(world,days,tolerance,workers).accepted())){expiry[id]=days?day_+days:0;auto coarse=scaling::CohortWorld::compact(world);spilled.emplace(id,std::make_pair(store(coarse.save(),directory_),true));continue;}}
        if(r.world)spilled.emplace(id,std::make_pair(store(image(r),directory_),false));
    }
    for(auto& e:loaded){auto& r=regions_.at(e.first);r.world=std::move(e.second);r.disk.reset();r.coarse=false;r.coarse_until=0;}
    for(auto& e:spilled){auto& r=regions_.at(e.first);r.disk=std::move(e.second.first);r.coarse=e.second.second;r.coarse_until=r.coarse?expiry.at(e.first):0;r.world.reset();}
}
void CoupledRegions::step(unsigned workers){
    require(workers&&workers<=64&&day_!=std::numeric_limits<std::uint64_t>::max(),"invalid region step");
    std::map<unsigned,Region> next;
    for(const auto& e:regions_){const auto& old=e.second;Region r;r.chunks=old.chunks;r.coarse_allowed=old.coarse_allowed;r.coarse=old.coarse;r.coarse_until=old.coarse_until;
        if(old.coarse){auto world=scaling::CohortWorld::load(image(old));require(world.land().day()==day_,"region clock mismatch");world.step(workers);if(r.coarse_until&&world.land().day()>=r.coarse_until){r.disk=store(world.expand().save(),directory_);r.coarse=false;r.coarse_until=0;}else r.disk=store(world.save(),directory_);}
        else {auto world=read(e.first);require(world.land().day()==day_,"region clock mismatch");world.step(workers);if(old.world)r.world=std::make_unique<ecosystem::Ecosystem>(std::move(world));else r.disk=store(world.save(),directory_);}
        next.emplace(e.first,std::move(r));}
    regions_.swap(next);++day_;
}
void CoupledRegions::save_catalog(const fs::path& directory)const{
    require(fs::create_directory(directory),"region catalog exists");
    try{std::ostringstream out;out.imbue(std::locale::classic());out<<"ECO-REGIONS 3 "<<day_<<' '<<regions_.size()<<'\n';
        for(const auto& e:regions_){auto bytes=image(e.second);write_file(directory/filename(e.first),bytes);out<<e.first<<' '<<bool(e.second.world)<<' '<<e.second.coarse_allowed<<' '<<e.second.coarse<<' '<<e.second.coarse_until<<' '<<bytes.size()<<' '<<checksum(bytes)<<'\n';}
        auto body=out.str();out<<"END "<<checksum(body)<<'\n';write_file(directory/"manifest.tmp",out.str());fs::rename(directory/"manifest.tmp",directory/"manifest.eco");
    }catch(...){std::error_code e;fs::remove_all(directory,e);throw;}
}
CoupledRegions CoupledRegions::open_catalog(const fs::path& directory,const fs::path& scratch){
    auto manifest=read_file(directory/"manifest.eco",1024*1024);std::istringstream in(manifest);in.imbue(std::locale::classic());std::string magic;unsigned version=0;std::uint64_t day=0;std::size_t count=0;
    require(bool(in>>magic>>version>>day>>count)&&magic=="ECO-REGIONS"&&(version>=1&&version<=3)&&count<=region_limit,"invalid region catalog");
    CoupledRegions result(scratch);std::ostringstream canonical;canonical.imbue(std::locale::classic());canonical<<"ECO-REGIONS "<<version<<' '<<day<<' '<<count<<'\n';unsigned prev=0;
    for(std::size_t i=0;i<count;++i){unsigned id=0,hot=0,allowed=0,coarse=0;std::uint64_t size=0,hash=0,until=0;
        require(bool(in>>id>>hot)&&id>prev&&hot<=1,"invalid region catalog entry");prev=id;
        if(version>=2)require(bool(in>>allowed>>coarse)&&allowed<=1&&coarse<=1&&(!coarse||(!hot&&allowed)),"invalid coarse region flags");
        if(version>=3)require(bool(in>>until)&&(!until||(coarse&&until>day&&until-day<=30)),"invalid audit expiry");
        require(bool(in>>size>>hash)&&size<=max_file,"invalid region catalog size");
        auto bytes=read_file(directory/filename(id),size);require(bytes.size()==size&&checksum(bytes)==hash,"region catalog checksum");Region r;r.coarse_allowed=allowed!=0;r.coarse=coarse!=0;r.coarse_until=until;
        if(coarse){auto world=scaling::CohortWorld::load(bytes);require(world.land().day()==day,"region catalog clock");r.chunks=footprint(world.land());r.disk=store(bytes,result.directory_);}
        else {auto world=ecosystem::Ecosystem::load(bytes);require(world.land().day()==day,"region catalog clock");r.chunks=footprint(world.land());if(hot)r.world=std::make_unique<ecosystem::Ecosystem>(std::move(world));else r.disk=store(bytes,result.directory_);}
        result.insert_region(id,std::move(r),day);canonical<<id<<' '<<hot<<' ';if(version>=2)canonical<<allowed<<' '<<coarse<<' ';if(version>=3)canonical<<until<<' ';canonical<<size<<' '<<hash<<'\n';}
    auto body=canonical.str();canonical<<"END "<<checksum(body)<<'\n';require(canonical.str()==manifest,"noncanonical region catalog");result.day_=day;return result;
}
}
