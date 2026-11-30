#include <eco/chunks.hpp>
#include <limits>
#include <algorithm>
#include <set>
#include <stdexcept>
#include <atomic>
#include <chrono>
#include <fstream>
#include <sstream>
#include <locale>
namespace eco::streaming {
namespace {
void require(bool b,const char* m){if(!b)throw std::invalid_argument(m);}
std::pair<int,int> divide(int x) noexcept {auto q=x/chunk_width,r=x%chunk_width;if(r<0){--q;r+=chunk_width;}return {q,r};}
std::vector<Coord> neighbors(Coord p){std::vector<Coord> result;for(auto d:{Coord{-1,0},Coord{1,0},Coord{0,-1},Coord{0,1}}){auto x=std::int64_t(p.x)+d.x,y=std::int64_t(p.y)+d.y;if(x>=INT32_MIN&&x<=INT32_MAX&&y>=INT32_MIN&&y<=INT32_MAX)result.push_back({int(x),int(y)});}return result;}
}
struct Atlas::DiskChunk {
    std::filesystem::path directory, file;
    std::size_t size=0;
    std::uint64_t digest=0;
    ~DiskChunk() { std::error_code ec; if(!file.empty())std::filesystem::remove(file,ec); if(!directory.empty())std::filesystem::remove(directory,ec); }
};
namespace {
std::uint64_t digest_bytes(const std::string& bytes) noexcept {
    std::uint64_t h=UINT64_C(14695981039346656037);
    for(unsigned char c:bytes){h^=c;h*=UINT64_C(1099511628211);}return h;
}
}
std::string Atlas::Cold::read() const {
    if(!disk)return bytes;
    std::ifstream in(disk->file,std::ios::binary);
    require(bool(in),"cannot open spilled chunk");
    std::string result(disk->size,'\0');
    in.read(result.data(),static_cast<std::streamsize>(result.size()));
    require(bool(in)&&in.peek()==std::char_traits<char>::eof()&&!in.bad()&&digest_bytes(result)==disk->digest,"corrupt spilled chunk");
    return result;
}
Atlas::Cold Atlas::store(std::string bytes,const std::filesystem::path& directory) {
    require(std::filesystem::is_directory(directory),"spill directory does not exist");
    static std::atomic<std::uint64_t> sequence{0};
    auto disk=std::make_shared<DiskChunk>();
    for(unsigned attempt=0;attempt<128;++attempt){
        auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        auto candidate=std::filesystem::absolute(directory)/("eco-chunk-"+std::to_string(stamp)+"-"+std::to_string(sequence.fetch_add(1)));
        if(std::filesystem::create_directory(candidate)){disk->directory=std::move(candidate);break;}
    }
    require(!disk->directory.empty(),"cannot reserve spill directory");
    disk->file=disk->directory/"state.eco";disk->size=bytes.size();disk->digest=digest_bytes(bytes);
    std::ofstream out(disk->file,std::ios::binary|std::ios::trunc);
    require(bool(out),"cannot create spilled chunk");
    out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));out.close();
    require(bool(out),"cannot write spilled chunk");
    return {{},std::move(disk)};
}
Address address(Coord p) noexcept{auto [x,dx]=divide(p.x);auto [y,dy]=divide(p.y);return {{x,y},static_cast<std::size_t>(dy*chunk_width+dx)};}
Coord global(Coord chunk,std::size_t offset){require(offset<chunk_cells,"chunk offset");auto x=std::int64_t(chunk.x)*chunk_width+static_cast<int>(offset%chunk_width),y=std::int64_t(chunk.y)*chunk_width+static_cast<int>(offset/chunk_width);require(x>=INT32_MIN&&x<=INT32_MAX&&y>=INT32_MIN&&y<=INT32_MAX,"chunk coordinate");return {int(x),int(y)};}
void Chunk::set(std::size_t i,Cell c){if(i>=chunk_cells)throw std::out_of_range("chunk offset");elevation_[i]=c.elevation;temperature_[i]=c.temperature_offset;rain_[i]=c.rain_factor;permeability_[i]=c.permeability;fire_[i]=c.fire;fire_count_[i]=c.fire_count;last_burn_[i]=c.last_burn;surface_capacity_[i]=c.surface_capacity;ground_capacity_[i]=c.groundwater_capacity;surface_[i]=c.surface;ground_[i]=c.groundwater;snow_[i]=c.snow;mineral_[i]=c.mineral_n;litter_c_[i]=c.litter_c;litter_n_[i]=c.litter_n;cohorts_[i]=std::move(c.cohorts);seeds_[i]=std::move(c.seeds);present_.set(i);}
Cell Chunk::get(std::size_t i)const{if(!contains(i))throw std::out_of_range("missing chunk cell");Cell c;c.elevation=elevation_[i];c.temperature_offset=temperature_[i];c.rain_factor=rain_[i];c.permeability=permeability_[i];c.fire=fire_[i];c.fire_count=fire_count_[i];c.last_burn=last_burn_[i];c.surface_capacity=surface_capacity_[i];c.groundwater_capacity=ground_capacity_[i];c.surface=surface_[i];c.groundwater=ground_[i];c.snow=snow_[i];c.mineral_n=mineral_[i];c.litter_c=litter_c_[i];c.litter_n=litter_n_[i];c.cohorts=cohorts_[i];c.seeds=seeds_[i];return c;}
Atlas::Atlas(landscape::Config config):config_(config){(void)empty(0);}
landscape::Landscape Atlas::empty(std::uint64_t day,std::size_t capacity)const{landscape::Landscape l(config_,day,capacity);for(const auto& s:species_)l.register_species(s.second);for(const auto& w:weather_)l.schedule_weather(w.second);return l;}
void Atlas::register_species(landscape::Species s){require(stored_chunks()==0,"species registry sealed after first chunk");auto l=empty(day_);l.register_species(s);species_.emplace(s.id,s);}
void Atlas::schedule_weather(landscape::WeatherRegion r){require(stored_chunks()==0,"weather registry sealed after first chunk");auto l=empty(day_);l.schedule_weather(r);weather_.emplace(r.id,r);}
void Atlas::insert(Coord p,Cell c){auto a=address(p);require(!cold_.count(a.chunk),"load chunk before editing");auto found=hot_.find(a.chunk);require(found==hot_.end()||!found->second.contains(a.offset),"duplicate cell");require(found!=hot_.end()||stored_chunks()<65536,"atlas chunk limit");auto l=empty(day_);l.insert(p,c);hot_[a.chunk].set(a.offset,std::move(c));++cell_count_;}
Chunk Atlas::decode(Coord id,const std::string& checkpoint)const{auto l=landscape::Landscape::load(checkpoint);Chunk out;for(const auto& entry:l.cells()){auto a=address(entry.first);require(a.chunk==id,"foreign chunk cell");out.set(a.offset,entry.second);}return out;}
std::string Atlas::encode(Coord id,const Chunk& value,std::uint64_t day)const{auto l=empty(day);for(std::size_t i=0;i<chunk_cells;++i)if(value.contains(i))l.insert(global(id,i),value.get(i));return l.save();}
std::vector<Coord> Atlas::chunk_keys()const{std::vector<Coord> v;for(const auto& e:hot_)v.push_back(e.first);for(const auto& e:cold_)v.push_back(e.first);std::sort(v.begin(),v.end());return v;}
std::optional<Cell> Atlas::read(Coord p)const{auto a=address(p);auto h=hot_.find(a.chunk);if(h!=hot_.end()){if(h->second.contains(a.offset))return h->second.get(a.offset);return {};}auto c=cold_.find(a.chunk);if(c==cold_.end())return {};auto chunk=decode(a.chunk,c->second.read());if(chunk.contains(a.offset))return chunk.get(a.offset);return {};}
std::map<Coord,Cell> Atlas::read_chunk(Coord id)const{
    auto h=hot_.find(id);auto c=cold_.find(id);std::map<Coord,Cell> result;
    if(h==hot_.end()&&c==cold_.end())return result;
    auto chunk=h!=hot_.end()?h->second:decode(id,c->second.read());
    for(std::size_t i=0;i<chunk_cells;++i)if(chunk.contains(i))result.emplace(global(id,i),chunk.get(i));
    return result;
}
std::map<Coord,Cell> Atlas::read_cells(const std::vector<Coord>& positions)const{
    std::map<Coord,std::set<Coord>> requested;for(auto p:positions)requested[address(p).chunk].insert(p);
    std::map<Coord,Cell> result;for(const auto& e:requested){auto chunk=read_chunk(e.first);for(auto p:e.second){auto c=chunk.find(p);if(c!=chunk.end())result.emplace(p,std::move(c->second));}}return result;
}
void Atlas::replace_cells(std::vector<std::pair<Coord,Cell>> cells){
    std::map<Coord,std::map<Coord,Cell>> grouped;for(auto& e:cells)require(grouped[address(e.first).chunk].emplace(e.first,std::move(e.second)).second,"duplicate replacement cell");
    std::map<Coord,Chunk> staged_hot;std::map<Coord,Cold> staged_cold;
    for(auto& e:grouped){auto h=hot_.find(e.first);auto c=cold_.find(e.first);require(h!=hot_.end()||c!=cold_.end(),"missing replacement chunk");
        auto chunk=h!=hot_.end()?h->second:decode(e.first,c->second.read());auto validation=empty(day_);
        for(auto& v:e.second){auto i=address(v.first).offset;require(chunk.contains(i),"missing replacement cell");validation.insert(v.first,v.second);chunk.set(i,std::move(v.second));}
        if(h!=hot_.end())staged_hot.emplace(e.first,std::move(chunk));else {auto bytes=encode(e.first,chunk,day_);staged_cold.emplace(e.first,c->second.disk?store(std::move(bytes),c->second.disk->directory.parent_path()):Cold{std::move(bytes),{}});}}
    for(auto& e:staged_hot)hot_.at(e.first)=std::move(e.second);
    for(auto& e:staged_cold)cold_.at(e.first)=std::move(e.second);
}
void Atlas::unload(Coord id){auto h=hot_.find(id);require(h!=hot_.end(),"chunk not resident");auto bytes=encode(id,h->second,day_);cold_.emplace(id,Cold{std::move(bytes),{}});hot_.erase(h);}
bool Atlas::disk_backed(Coord id)const noexcept {auto i=cold_.find(id);return i!=cold_.end()&&bool(i->second.disk);}
void Atlas::spill(Coord id,const std::filesystem::path& directory) {
    auto h=hot_.find(id);auto c=cold_.find(id);
    require(h!=hot_.end()||c!=cold_.end(),"unknown chunk");
    auto bytes=h!=hot_.end()?encode(id,h->second,day_):c->second.read();
    auto staged=store(std::move(bytes),directory);
    if(c!=cold_.end())c->second=std::move(staged);
    else {cold_.emplace(id,std::move(staged));hot_.erase(h);}
}
void Atlas::focus(const std::vector<Coord>& positions,std::size_t budget,const std::filesystem::path& directory){
    require(positions.size()<=64&&budget<=65536&&(!positions.empty()||!budget),"invalid residency budget");
    require(std::filesystem::is_directory(directory),"spill directory does not exist");
    std::vector<Coord> targets;for(auto p:positions)targets.push_back(address(p).chunk);
    std::vector<std::pair<std::uint64_t,Coord>> ranks;
    for(auto key:chunk_keys()){
        auto distance=std::numeric_limits<std::uint64_t>::max();
        for(auto p:targets){auto x=std::int64_t(key.x)-p.x,y=std::int64_t(key.y)-p.y;distance=std::min(distance,static_cast<std::uint64_t>((x<0?-x:x)+(y<0?-y:y)));}
        ranks.emplace_back(distance,key);
    }
    std::sort(ranks.begin(),ranks.end());
    std::map<Coord,Chunk> next_hot;std::map<Coord,Cold> next_cold;
    for(std::size_t i=0;i<ranks.size();++i){
        auto id=ranks[i].second;auto h=hot_.find(id);auto c=cold_.find(id);
        if(i<budget){
            if(h!=hot_.end())next_hot.emplace(id,h->second);
            else next_hot.emplace(id,decode(id,c->second.read()));
        }else if(c!=cold_.end()&&c->second.disk){
            // Reuse immutable files without loading their contents.
            next_cold.emplace(id,c->second);
        }else{
            auto bytes=h!=hot_.end()?encode(id,h->second,day_):c->second.read();
            next_cold.emplace(id,store(std::move(bytes),directory));
        }
    }
    hot_.swap(next_hot);cold_.swap(next_cold);
}
void Atlas::load(Coord id){auto c=cold_.find(id);require(c!=cold_.end(),"chunk not stored cold");auto chunk=decode(id,c->second.read());hot_.emplace(id,std::move(chunk));cold_.erase(c);}
std::vector<std::pair<Coord,Cell>> Atlas::halo(Coord id)const{std::vector<std::pair<Coord,Cell>> result;for(auto n:neighbors(id)){auto h=hot_.find(n);auto c=cold_.find(n);if(h==hot_.end()&&c==cold_.end())continue;auto decoded=h==hot_.end()?decode(n,c->second.read()):Chunk{};const auto& value=h==hot_.end()?decoded:h->second;for(std::size_t i=0;i<chunk_cells;++i){auto x=i%chunk_width,y=i/chunk_width;bool edge=(n.x<id.x&&x==chunk_width-1)||(n.x>id.x&&x==0)||(n.y<id.y&&y==chunk_width-1)||(n.y>id.y&&y==0);if(edge&&value.contains(i))result.emplace_back(global(n,i),value.get(i));}}return result;}
landscape::Totals Atlas::totals()const{landscape::Totals t;auto add=[&](const landscape::Landscape& l){auto x=l.totals();t.water+=x.water;t.carbon+=x.carbon;t.nitrogen+=x.nitrogen;};for(const auto& e:hot_)add(landscape::Landscape::load(encode(e.first,e.second,day_)));for(const auto& e:cold_)add(landscape::Landscape::load(e.second.read()));return t;}
namespace {
constexpr std::size_t catalog_file_limit=16u*1024u*1024u;
void write_file(const std::filesystem::path& path,const std::string& bytes) {
    require(bytes.size()<=catalog_file_limit,"catalog file limit");
    std::ofstream out(path,std::ios::binary|std::ios::trunc);require(bool(out),"cannot create catalog file");
    out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));out.close();require(bool(out),"cannot write catalog file");
}
std::string read_file(const std::filesystem::path& path) {
    require(std::filesystem::is_regular_file(path)&&!std::filesystem::is_symlink(path),"invalid catalog file");
    const auto size=std::filesystem::file_size(path);require(size<=catalog_file_limit,"catalog file limit");
    std::ifstream in(path,std::ios::binary);require(bool(in),"cannot open catalog file");
    std::string bytes(static_cast<std::size_t>(size),'\0');in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    require(bool(in)&&in.peek()==std::char_traits<char>::eof()&&!in.bad(),"cannot read catalog file");return bytes;
}
std::string catalog_name(std::size_t index){return "chunk-"+std::to_string(index)+".eco";}
}
void Atlas::save_catalog(const std::filesystem::path& directory)const {
    // The caller supplies a new directory. Previous snapshots are never overwritten.
    require(std::filesystem::create_directory(directory),"catalog directory already exists");
    try {
        auto registry=empty(day_).save();write_file(directory/"registry.eco",registry);
        std::ostringstream out;out.imbue(std::locale::classic());
        auto keys=chunk_keys();out<<"ECO-ATLAS 1 "<<day_<<' '<<keys.size()<<' '<<cell_count_<<' '<<digest_bytes(registry)<<'\n';
        for(std::size_t i=0;i<keys.size();++i){auto id=keys[i];auto h=hot_.find(id);bool hot=h!=hot_.end();auto bytes=hot?encode(id,h->second,day_):cold_.at(id).read();
            write_file(directory/catalog_name(i),bytes);out<<id.x<<' '<<id.y<<' '<<hot<<' '<<bytes.size()<<' '<<digest_bytes(bytes)<<'\n';}
        const auto body=out.str();out<<"END "<<digest_bytes(body)<<'\n';
        write_file(directory/"manifest.tmp",out.str());std::filesystem::rename(directory/"manifest.tmp",directory/"manifest.eco");
    }catch(...){std::error_code ec;std::filesystem::remove_all(directory,ec);throw;}
}
Atlas Atlas::open_catalog(const std::filesystem::path& directory) {return open_catalog(directory,{});}
Atlas Atlas::open_catalog(const std::filesystem::path& directory,const std::filesystem::path& scratch) {
    require(scratch.empty()||std::filesystem::is_directory(scratch),"invalid catalog scratch directory");
    auto manifest=read_file(directory/"manifest.eco");std::istringstream in(manifest);in.imbue(std::locale::classic());
    std::string magic;unsigned version=0;std::uint64_t day=0,registry_hash=0;std::size_t count=0,cells=0;
    require(bool(in>>magic>>version>>day>>count>>cells>>registry_hash)&&magic=="ECO-ATLAS"&&version==1&&count<=65536&&cells<=count*chunk_cells,"invalid atlas manifest");
    auto registry=read_file(directory/"registry.eco");require(digest_bytes(registry)==registry_hash,"registry checksum");
    auto land=landscape::Landscape::load(registry);require(land.cells().empty()&&land.day()==day,"invalid catalog registry");
    Atlas result(land.config());result.day_=day;result.species_=land.species();result.weather_=land.weather_regions();
    std::ostringstream canonical;canonical.imbue(std::locale::classic());canonical<<"ECO-ATLAS 1 "<<day<<' '<<count<<' '<<cells<<' '<<registry_hash<<'\n';
    Coord previous{};
    for(std::size_t i=0;i<count;++i){Coord id;unsigned hot=0;std::size_t size=0;std::uint64_t hash=0;
        require(bool(in>>id.x>>id.y>>hot>>size>>hash)&&hot<=1&&size<=catalog_file_limit&&(!i||previous<id),"invalid catalog entry");previous=id;
        auto bytes=read_file(directory/catalog_name(i));require(bytes.size()==size&&digest_bytes(bytes)==hash,"chunk checksum");
        auto chunk=result.decode(id,bytes);require(chunk.size()&&result.encode(id,chunk,day)==bytes,"chunk registry or clock mismatch");
        result.cell_count_+=chunk.size();
        if(hot)result.hot_.emplace(id,std::move(chunk));
        else if(!scratch.empty())result.cold_.emplace(id,store(std::move(bytes),scratch));
        else result.cold_.emplace(id,Cold{std::move(bytes),{}});
        canonical<<id.x<<' '<<id.y<<' '<<hot<<' '<<size<<' '<<hash<<'\n';
    }
    const auto body=canonical.str();canonical<<"END "<<digest_bytes(body)<<'\n';
    require(result.cell_count_==cells&&canonical.str()==manifest,"noncanonical atlas manifest");return result;
}
void Atlas::step(unsigned workers){
    require(workers&&workers<=64&&day_!=std::numeric_limits<std::uint64_t>::max(),"invalid atlas step");
    const auto keys=chunk_keys();
    std::vector<std::map<Coord,Cell>> partitions;partitions.reserve(keys.size());
    for(auto id:keys){
        auto h=hot_.find(id);auto chunk=h==hot_.end()?decode(id,cold_.at(id).read()):h->second;
        partitions.emplace_back();auto& cells=partitions.back();
        for(std::size_t i=0;i<chunk_cells;++i)if(chunk.contains(i))cells.emplace(global(id,i),chunk.get(i));
    }
    const auto ledger=empty(day_).advance_partitions(partitions,workers);
    std::map<Coord,Chunk> next_hot;std::map<Coord,Cold> next_cold;
    for(std::size_t i=0;i<keys.size();++i){
        auto id=keys[i];Chunk chunk;for(auto& e:partitions[i])chunk.set(address(e.first).offset,std::move(e.second));
        if(hot_.count(id))next_hot.emplace(id,std::move(chunk));
        else {auto bytes=encode(id,chunk,day_+1);const auto& old=cold_.at(id);
            auto cold=old.disk?store(std::move(bytes),old.disk->directory.parent_path()):Cold{std::move(bytes),{}};
            next_cold.emplace(id,std::move(cold));}
    }
    hot_.swap(next_hot);cold_.swap(next_cold);++day_;flux_=ledger;
}
Atlas::BoundedTick Atlas::begin_bounded(const std::filesystem::path& directory)const {
    require(day_!=std::numeric_limits<std::uint64_t>::max(),"invalid atlas step");
    require(std::filesystem::is_directory(directory),"spill directory does not exist");
    for(const auto& e:cold_)require(bool(e.second.disk),"spill cold chunks before bounded step");
    return BoundedTick(*this,std::filesystem::absolute(directory));
}
Atlas::BoundedTick::BoundedTick(const Atlas& source,const std::filesystem::path& directory)
    :source_(source),next_(source.config_),directory_(directory),keys_(source.chunk_keys()) {
    next_.species_=source.species_;next_.weather_=source.weather_;
    next_.cell_count_=source.cell_count_;next_.day_=source.day_+1;
    std::stable_partition(keys_.begin(),keys_.end(),[&](Coord id){return source_.resident(id);});
}
std::size_t Atlas::BoundedTick::advance(std::size_t budget,unsigned workers){
    require(!failed_&&!finished_&&workers&&workers<=64,"invalid bounded transaction");
    const auto count=std::min(budget,remaining());
    try {
        const auto model=source_.empty(source_.day_);
        for(std::size_t done=0;done<count;++done){
            const auto id=keys_[cursor_];
            // Daily dependencies extend at most three cells. Read a full ring
            // of neighboring chunks from the immutable prior-day snapshot.
            std::vector<std::map<Coord,Cell>> window(1);
            auto append=[&](Coord key,std::map<Coord,Cell>& cells){
                auto h=source_.hot_.find(key);auto c=source_.cold_.find(key);
                if(h==source_.hot_.end()&&c==source_.cold_.end())return;
                auto chunk=h!=source_.hot_.end()?h->second:source_.decode(key,c->second.read());
                for(std::size_t i=0;i<chunk_cells;++i)if(chunk.contains(i))cells.emplace(global(key,i),chunk.get(i));
            };
            append(id,window.front());
            {auto old=source_.empty(source_.day_);for(const auto& e:window.front())old.insert(e.first,e.second);
             auto t=old.totals();before_.water+=t.water;before_.carbon+=t.carbon;before_.nitrogen+=t.nitrogen;}
            for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x)if(x||y){window.emplace_back();append({id.x+x,id.y+y},window.back());}
            auto f=model.advance_partitions(window,workers,0);
            ledger_.precipitation+=f.precipitation;ledger_.evaporation+=f.evaporation;
            ledger_.transpiration+=f.transpiration;ledger_.overflow+=f.overflow;ledger_.fire_water+=f.fire_water;
            ledger_.assimilation+=f.assimilation;ledger_.respiration+=f.respiration;
            ledger_.combustion+=f.combustion;ledger_.nitrogen_emission+=f.nitrogen_emission;
            auto local=source_.empty(next_.day_);Chunk chunk;
            for(auto& e:window.front()){local.insert(e.first,e.second);chunk.set(address(e.first).offset,std::move(e.second));}
            auto t=local.totals();after_.water+=t.water;after_.carbon+=t.carbon;after_.nitrogen+=t.nitrogen;
            if(source_.hot_.count(id))next_.hot_.emplace(id,std::move(chunk));
            else next_.cold_.emplace(id,store(local.save(),directory_));
            ++cursor_;
        }
    }catch(...){failed_=true;throw;}
    return count;
}
Atlas Atlas::BoundedTick::finish(){
    require(!failed_&&!finished_&&!remaining(),"incomplete bounded transaction");
    require(before_.water+ledger_.precipitation==after_.water+ledger_.evaporation+ledger_.transpiration+ledger_.overflow+ledger_.fire_water&&
        before_.carbon+ledger_.assimilation==after_.carbon+ledger_.respiration+ledger_.combustion&&
        before_.nitrogen==after_.nitrogen+ledger_.nitrogen_emission,"bounded atlas resource imbalance");
    finished_=true;next_.flux_=ledger_;return std::move(next_);
}
void Atlas::step_bounded(const std::filesystem::path& directory,unsigned workers){
    auto tick=begin_bounded(directory);tick.advance(tick.remaining(),workers);*this=tick.finish();
}
}
