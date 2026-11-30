#include <eco/ecosystem.hpp>
#include <eco/paged_water.hpp>
#include <eco/navigation.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <limits>
#include <queue>
#include <stdexcept>
#include <tuple>
#include <set>
#include <sstream>
#include <locale>

namespace eco::ecosystem {
namespace {
void require(bool ok,const char* message) {if(!ok)throw std::invalid_argument(message);}
Coord coord(fauna::Position p) {auto t=fauna::tile_at(p);return {t.x,t.y};}
fauna::Position center(Coord p) {return {std::int64_t(p.x)*fauna::units_per_cell+512,std::int64_t(p.y)*fauna::units_per_cell+512};}
std::vector<Coord> adjacent(Coord p) {
    std::vector<Coord> v;
    for(auto d: {Coord{0,-1},Coord{-1,0},Coord{1,0},Coord{0,1}}) {
        auto x=std::int64_t(p.x)+d.x,y=std::int64_t(p.y)+d.y;
        if(x>=INT32_MIN&&x<=INT32_MAX&&y>=INT32_MIN&&y<=INT32_MAX)v.push_back({int(x),int(y)});
    }
    return v;
}
Amount proportional(Amount n,Amount take,Amount total) {return total?n*take/total:0;}
std::uint64_t key(Handle h) {return (std::uint64_t(h.generation)<<32)|h.slot;}
bool kin(Handle a,const fauna::Animal& x,Handle b,const fauna::Animal& y) {
    if(a==y.mother||a==y.father||b==x.mother||b==x.father)return true;
    for(auto p:{x.mother,x.father})for(auto q:{y.mother,y.father})if(p.slot!=fauna::no_slot&&p==q)return true;
    return false;
}
bool extended(const Species& s) {
    return s.gestation_days||s.juvenile_food!=1000||s.juvenile_metabolism!=1000||s.memory_days;
}
Amount phenotype(Amount base,const fauna::Animal& a,unsigned trait,unsigned stage=1000) {
    return base*fauna::expression(a.genome,trait)/1000*stage/1000;
}
Amount memory_value(const MemorySite& m,std::uint64_t day,unsigned duration) {
    if(!duration||day<m.day||day-m.day>=duration)return 0;
    return m.quality*(duration-(day-m.day))/duration;
}
void observe(State& state,Coord p,std::uint64_t day,Amount quality,unsigned duration) {
    if(!duration)return;
    auto& sites=state.memories;
    sites.erase(std::remove_if(sites.begin(),sites.end(),[&](const auto& m){return day-m.day>=duration;}),sites.end());
    auto it=std::find_if(sites.begin(),sites.end(),[&](const auto& m){return m.position==p;});
    if(it!=sites.end())*it={p,day,quality};
    else if(sites.size()<4)sites.push_back({p,day,quality});
    else {
        auto weakest=std::min_element(sites.begin(),sites.end(),[&](const auto& a,const auto& b){return std::make_tuple(memory_value(a,day,duration),a.day,a.position)<std::make_tuple(memory_value(b,day,duration),b.day,b.position);});
        if(quality>=memory_value(*weakest,day,duration))*weakest={p,day,quality};
    }
    std::sort(sites.begin(),sites.end(),[](const auto& a,const auto& b){return a.position<b.position;});
}
std::uint64_t distance(Coord a,Coord b) {
    auto x=std::int64_t(a.x)-b.x,y=std::int64_t(a.y)-b.y;
    return static_cast<std::uint64_t>((x<0?-x:x)+(y<0?-y:y));
}
void add_pregnancies(landscape::Totals& total,const StateStore& states) {
    auto t=states.pregnancy_totals();total.carbon+=t.carbon;total.nitrogen+=t.nitrogen;
}
void release_pregnancy(landscape::Cell& cell,const State& state) {
    if(state.pregnancy){cell.litter_c+=state.pregnancy->carbon;cell.litter_n+=state.pregnancy->nitrogen;}
}
// Temporary fixed-record files keep the large per-individual indexes out of RAM.
// Key-to-range metadata remains resident. The file format is local to a tick.
template<std::size_t N> class TickRecords {
public:
    using Record=std::array<std::uint64_t,N>;
    TickRecords(const std::filesystem::path* scratch,std::size_t count):count_(count){
        if(!scratch){memory_.resize(count);return;}
        static std::atomic<std::uint64_t> serial{0};
        try{
            for(unsigned i=0;i<128;++i){auto p=*scratch/("eco-tick-index-"+std::to_string(N)+"-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(serial.fetch_add(1)));if(std::filesystem::create_directory(p)){directory_=std::move(p);break;}}
            require(!directory_.empty(),"cannot reserve tick index");file_.open(directory_/"records.bin",std::ios::in|std::ios::out|std::ios::binary|std::ios::trunc);require(bool(file_),"cannot open tick index");
        }catch(...){cleanup();throw;}
    }
    ~TickRecords(){cleanup();}
    TickRecords(const TickRecords&)=delete;
    TickRecords& operator=(const TickRecords&)=delete;
    void put(std::size_t index,Record record){require(index<count_,"tick index write bounds");if(directory_.empty()){memory_[index]=record;return;}record[N-1]=hash(record,index);file_.seekp(static_cast<std::streamoff>(index*sizeof(Record)));file_.write(reinterpret_cast<const char*>(record.data()),sizeof(Record));require(bool(file_),"tick index write failure");}
    Record get(std::size_t index){require(index<count_,"tick index read bounds");if(directory_.empty())return memory_[index];Record record{};file_.seekg(static_cast<std::streamoff>(index*sizeof(Record)));file_.read(reinterpret_cast<char*>(record.data()),sizeof(Record));require(bool(file_)&&record[N-1]==hash(record,index),"tick index read or checksum failure");return record;}
    void seal(){if(!directory_.empty()){file_.flush();require(bool(file_),"tick index flush failure");}}
private:
    std::size_t count_;std::vector<Record> memory_;std::filesystem::path directory_;std::fstream file_;
    static std::uint64_t hash(const Record& record,std::size_t index){auto h=UINT64_C(14695981039346656037)^index;for(std::size_t i=0;i+1<N;++i){h^=record[i];h*=UINT64_C(1099511628211);}return h;}
    void cleanup()noexcept{if(file_.is_open())file_.close();std::error_code ec;if(!directory_.empty()){std::filesystem::remove(directory_/"records.bin",ec);std::filesystem::remove(directory_,ec);}}
};
class MotionPlan {
public:
    MotionPlan(const std::filesystem::path* scratch,std::size_t slots):records_(scratch,slots){}
    void put(Handle h,Coord from,Coord to){records_.put(h.slot,{h.generation,pack(from.x),pack(from.y),pack(to.x),pack(to.y),0});}
    void seal(){records_.seal();}
    std::pair<Coord,Coord> get(Handle h){auto r=records_.get(h.slot);require(r[0]==h.generation,"stale movement proposal");return {{unpack(r[1]),unpack(r[2])},{unpack(r[3]),unpack(r[4])}};}
private:
    TickRecords<6> records_;
    static std::uint64_t pack(std::int32_t v){return static_cast<std::uint64_t>(std::int64_t(v)-INT32_MIN);}
    static std::int32_t unpack(std::uint64_t v){require(v<=UINT32_MAX,"invalid motion coordinate");return static_cast<std::int32_t>(std::int64_t(v)+INT32_MIN);}
};
using SpatialKey=std::pair<Coord,std::uint32_t>;
class InteractionIndex {
public:
    using Key=SpatialKey;
    struct Range{std::size_t begin=0,end=0,fill=0,live=0;};
    template<class Classify> InteractionIndex(const std::filesystem::path* scratch,const std::vector<Handle>& handles,Classify classify){
        std::size_t count=0;
        for(auto h:handles)if(auto key=classify(h)){++ranges_[*key].live;++count;}
        records_=std::make_unique<TickRecords<4>>(scratch,count);std::size_t offset=0;
        for(auto& e:ranges_){auto& r=e.second;r.begin=r.fill=offset;r.end=offset+r.live;offset=r.end;}
        for(auto h:handles)if(auto key=classify(h)){auto& r=ranges_.at(*key);require(r.fill<r.end,"interaction index changed during build");const auto i=r.fill++;records_->put(i,{h.slot,h.generation,i,0});}
        for(const auto& e:ranges_)require(e.second.fill==e.second.end,"incomplete interaction index");
        records_->seal();
    }
    const std::map<Key,Range>& ranges()const noexcept{return ranges_;}
    std::size_t size(const Key& key)const{auto i=ranges_.find(key);return i==ranges_.end()?0:i->second.live;}
    std::optional<std::size_t> first(const Key& key,Handle h={0,0}){
        auto it=ranges_.find(key);if(it==ranges_.end()||!it->second.live)return std::nullopt;const auto& r=it->second;
        auto lo=r.begin,hi=r.end;while(lo<hi){auto mid=lo+(hi-lo)/2;if(handle(mid)<h)lo=mid+1;else hi=mid;}
        auto i=find(lo,r.end);if(i==r.end)i=find(r.begin,r.end);require(i<r.end,"interaction live count mismatch");return i;
    }
    std::size_t successor(const Key& key,std::size_t i){const auto& r=ranges_.at(key);auto next=find(i+1,r.end);return next==r.end?find(r.begin,r.end):next;}
    Handle handle(std::size_t i){auto row=records_->get(i);require(row[0]<fauna::population_limit&&row[1]&&row[1]<=UINT32_MAX,"invalid interaction handle");return {static_cast<std::uint32_t>(row[0]),static_cast<std::uint32_t>(row[1])};}
    void erase(const Key& key,std::size_t i){auto& r=ranges_.at(key);require(i>=r.begin&&i<r.end&&r.live&&find(i,r.end)==i,"invalid interaction removal");auto row=records_->get(i);row[2]=find(i+1,r.end);records_->put(i,row);--r.live;}
private:
    std::map<Key,Range> ranges_;std::unique_ptr<TickRecords<4>> records_;
    std::size_t find(std::size_t i,std::size_t end){require(i<=end,"interaction range bounds");auto root=i;
        while(root<end){auto p=records_->get(root)[2];require(p>=root&&p<=end,"invalid interaction successor");if(p==root)break;root=static_cast<std::size_t>(p);}
        while(i<root){auto row=records_->get(i);auto next=static_cast<std::size_t>(row[2]);if(next!=root){row[2]=root;records_->put(i,row);}i=next;}return root;
    }
};
Amount edible(const landscape::Cell& c,const landscape::Landscape& land,const Species& s) {
    Amount sum=0;for(const auto& p:c.cohorts)if(s.browse_mask&(1u<<land.species().at(p.species).layer))sum+=p.carbon;return sum;
}
}
Ecosystem::Ecosystem(landscape::Landscape land,std::size_t capacity):land_(std::move(land)),animals_(capacity){}
landscape::Totals Ecosystem::totals() const noexcept {auto t=land_.totals();auto a=animals_.totals();auto w=waters_.totals();t.carbon+=a.carbon+w.carbon;t.nitrogen+=a.nitrogen+w.nitrogen;t.water+=w.water;add_pregnancies(t,states_);return t;}
void Ecosystem::register_species(Species s) {
    require(s.id&&species_.size()<256&&s.food<=1000000&&s.metabolism<=1000000&&s.thirst<=1000000&&s.body_capacity&&s.body_capacity<=fauna::resource_limit&&s.offspring&&s.offspring<=s.body_capacity&&s.maturity<s.lifespan&&s.breeding<=1000&&s.mutation<=1000&&s.browse_mask<=15&&s.assimilation<=1000&&s.social<=1000&&s.prey!=s.id&&s.gestation_days<=10000&&s.juvenile_food<=2000&&s.juvenile_metabolism<=2000&&s.memory_days<=10000,"invalid animal species");
    require(species_.emplace(s.id,s).second,"duplicate animal species");
}
void Ecosystem::register_strain(Strain s) {require(s.id&&strains_.size()<16&&s.transmission<=1000&&s.recovery&&s.recovery<=10000&&s.immunity_days<=10000&&s.virulence<=1000000&&s.shedding<=1000&&s.decay<=1000&&s.environmental<=1000,"invalid strain");require(strains_.emplace(s.id,s).second,"duplicate strain");}
Handle Ecosystem::spawn(const fauna::Animal& a) {
    const auto& s=species_.at(a.species);require(a.carbon<=s.body_capacity&&a.age<s.lifespan&&land_.cells().count(coord(a.position)),"invalid spawn");
    auto h=animals_.spawn(a);try{states_.emplace(h,State{});}catch(...){animals_.erase(h);throw;}return h;
}
void Ecosystem::infect(Handle h,std::uint32_t id){const auto& strain=strains_.at(id);auto st=states_.at(h);auto& i=st.infections[id];if(!i.immune)i.remaining=strain.recovery;states_.put(h,std::move(st));}
void Ecosystem::set_barrier(Coord p,unsigned cost){require(land_.cells().count(p)&&cost<=1000,"invalid barrier");if(cost)barriers_[p]=cost;else barriers_.erase(p);}
void Ecosystem::set_route(std::uint32_t species,Coord summer,Coord winter){species_.at(species);require(land_.cells().count(summer)&&land_.cells().count(winter),"invalid route");routes_[species]={summer,winter};}
Amount Ecosystem::pathogen(Coord p,std::uint32_t strain) const noexcept {
    auto i=reservoirs_.find(p);if(i==reservoirs_.end())return 0;
    auto j=i->second.find(strain);return j==i->second.end()?0:j->second;
}
std::string Ecosystem::state_image() const {
    std::ostringstream out;out.imbue(std::locale::classic());out<<land_.save()<<animals_.state_image();
    for(const auto& e:species_){auto s=e.second;out<<"S "<<s.id<<' '<<s.food<<' '<<s.metabolism<<' '<<s.thirst<<' '<<s.body_capacity<<' '<<s.offspring<<' '<<s.maturity<<' '<<s.lifespan<<' '<<s.breeding<<' '<<s.mutation<<' '<<s.browse_mask<<' '<<s.assimilation<<' '<<s.social<<' '<<s.prey<<'\n';}
    for(const auto& e:species_){const auto& s=e.second;if(extended(s))out<<"T "<<s.id<<' '<<s.gestation_days<<' '<<s.juvenile_food<<' '<<s.juvenile_metabolism<<' '<<s.memory_days<<'\n';}
    for(const auto& e:strains_){auto s=e.second;out<<"I "<<s.id<<' '<<s.transmission<<' '<<s.recovery<<' '<<s.immunity_days<<' '<<s.virulence<<' '<<s.shedding<<' '<<s.decay<<' '<<s.environmental<<'\n';}
    for(auto h:states_.handles()){const auto e=std::make_pair(h,states_.at(h));out<<"A "<<e.first.slot<<' '<<e.first.generation<<' '<<e.second.group.slot<<' '<<e.second.group.generation<<' '<<bool(e.second.memory);if(e.second.memory)out<<' '<<e.second.memory->x<<' '<<e.second.memory->y;for(auto i:e.second.infections)out<<' '<<i.first<<' '<<i.second.remaining<<' '<<i.second.immune;out<<'\n';}
    for(auto h:states_.handles()){const auto e=std::make_pair(h,states_.at(h));
        for(const auto& m:e.second.memories)out<<"M "<<e.first.slot<<' '<<e.first.generation<<' '<<m.position.x<<' '<<m.position.y<<' '<<m.day<<' '<<m.quality<<'\n';
        if(e.second.pregnancy){const auto& p=*e.second.pregnancy;out<<"G "<<e.first.slot<<' '<<e.first.generation<<' '<<p.due<<' '<<p.father.slot<<' '<<p.father.generation<<' '<<p.carbon<<' '<<p.nitrogen<<' '<<p.female;for(auto pair:p.genome.alleles)out<<' '<<pair[0]<<' '<<pair[1];out<<'\n';}
    }
    for(const auto& e:reservoirs_)for(auto i:e.second)out<<"P "<<e.first.x<<' '<<e.first.y<<' '<<i.first<<' '<<i.second<<'\n';
    for(const auto& e:barriers_)out<<"B "<<e.first.x<<' '<<e.first.y<<' '<<e.second<<'\n';
    for(const auto& e:routes_)out<<"R "<<e.first<<' '<<e.second.first.x<<' '<<e.second.first.y<<' '<<e.second.second.x<<' '<<e.second.second.y<<'\n';
    for(const auto& e:waters_.bodies()){const auto& b=e.second;out<<"W "<<e.first<<' '<<b.capacity<<' '<<b.water<<' '<<b.oxygen<<' '<<b.mineral_n;for(auto stock:{b.producer,b.grazer,b.predator,b.detritus})out<<' '<<stock.carbon<<' '<<stock.nitrogen;out<<' '<<b.production<<' '<<b.grazing<<' '<<b.hunting<<' '<<b.respiration<<' '<<b.aeration<<'\n';}
    for(auto l:waters_.links())out<<"L "<<l.source<<' '<<l.target<<' '<<l.fraction<<'\n';
    for(const auto& e:ports_)out<<"E "<<e.first.first.x<<' '<<e.first.first.y<<' '<<e.first.second<<' '<<e.second<<'\n';
    return out.str();
}
void Ecosystem::add_water_body(aquatic::BodyId id,aquatic::Body body){waters_.insert(id,body);}
void Ecosystem::connect_water(aquatic::Link link){waters_.connect(link);}
void Ecosystem::set_water_port(Coord cell,aquatic::BodyId body,unsigned fraction){
    require(land_.cells().count(cell)&&waters_.bodies().count(body)&&fraction<=1000,"invalid water port");
    auto key=std::make_pair(cell,body);if(fraction)ports_[key]=fraction;else ports_.erase(key);
}
Ecosystem Ecosystem::clone_with_land(landscape::Landscape land)const {
    Ecosystem result(std::move(land),1);result.animals_=animals_.clone();result.states_=states_;result.species_=species_;
    result.strains_=strains_;result.barriers_=barriers_;result.routes_=routes_;result.reservoirs_=reservoirs_;result.waters_=waters_;result.ports_=ports_;result.flux_=flux_;return result;
}
void Ecosystem::step(unsigned workers) {
    auto land=land_;land.step(workers);const auto ledger=land.flux();*this=advance_after_land(std::move(land),ledger,totals(),{});
}
Ecosystem Ecosystem::advance_after_land(landscape::Landscape land,landscape::Flux land_flux,landscape::Totals before,landscape::Totals outside,const RouteFields* fields,aquatic::PagedHydroscape* paged_water,const MotionLod* lod,MotionStats* motion,const std::filesystem::path* index_scratch)const {
    auto animals=animals_.clone();auto states=states_;auto waters=waters_;auto reservoirs=reservoirs_;Flux f;f.land=land_flux;
    if(paged_water){require(waters.bodies().empty(),"duplicate resident water state");paged_water->step(land,ports_);f.aquatic=paged_water->flux();}
    else {waters.step(land,ports_);f.aquatic=waters.flux();}
    auto cells=land.cells();const auto day=land.day();
    auto pass=[&](fauna::Tile t){Coord p{t.x,t.y};auto i=barriers_.find(p);return cells.count(p)&&!cells.at(p).fire&&(i==barriers_.end()||i->second<1000);};
    auto random=[&](Handle h,unsigned purpose){return landscape::random_key(land.config().seed^key(h),day,{0,0},0,purpose)%1000;};
    RouteFields routes;
    if(fields)routes=*fields;
    else if(!routes_.empty()) {
        navigation::Network network(cells,barriers_);
        for(const auto& r:routes_){auto target=day%land.config().year_days<land.config().year_days/2?r.second.first:r.second.second;routes.emplace(r.first,network.field(target));}
    }
    const auto handles=animals.handles();
    struct Presence { Amount carbon=0; std::size_t count=0; };
    std::map<Coord,std::map<std::uint32_t,Presence>> initial;
    for(auto h:handles) { auto a=animals.get(h); auto& presence=initial[coord(a.position)][a.species]; presence.carbon+=a.carbon; ++presence.count; }
    MotionPlan plan(index_scratch,handles.empty()?0:std::size_t(handles.back().slot)+1);
    using MotionKey=std::tuple<Coord,std::uint32_t,Amount,bool,std::optional<Coord>,std::optional<Coord>,Amount>;
    std::map<MotionKey,Coord> shared_motion;
    for(auto h:handles){auto a=animals.get(h);const auto& s=species_.at(a.species);auto p=coord(a.position);auto best=p;
        const auto state=states.at(h);const auto& memory=state.memories;
        const MemorySite* remembered=nullptr;Amount remembered_value=0;
        for(const auto& m:memory){auto value=memory_value(m,day,s.memory_days);if(value>remembered_value){remembered=&m;remembered_value=value;}}
        std::optional<MotionKey> shared_key;
        if(lod&&initial.at(p).at(a.species).count>=lod->minimum_group){
            bool far=true;for(auto interest:lod->interests)if(distance(p,interest)<=std::uint64_t(lod->exact_radius)+1){far=false;break;}
            if(far){
                shared_key=lod->approximate?MotionKey{p,a.species,0,false,{},{},0}:
                    MotionKey{p,a.species,phenotype(s.social,a,5),a.energy>s.metabolism,state.memory,remembered?std::optional<Coord>{remembered->position}:std::nullopt,std::min<Amount>(200,remembered_value/10)};
                auto previous=shared_motion.find(*shared_key);
                if(previous!=shared_motion.end()){plan.put(h,p,previous->second);if(motion)++motion->reused;continue;}
            }
        }
        if(motion)++motion->evaluated;
        const auto score=[&](Coord n)->std::int64_t {
            const auto& c=cells.at(n);Amount food=edible(c,land,s);std::size_t herd=0;
            auto it=initial.find(n);
            if(it!=initial.end()) {
                auto prey=it->second.find(s.prey);if(prey!=it->second.end())food+=prey->second.carbon;
                auto group=it->second.find(s.id);if(group!=it->second.end())herd=group->second.count-(n==p?1:0);
            }
            auto score=static_cast<std::int64_t>(std::min<Amount>(food,10000)+std::min<Amount>(c.surface,10000)/2+std::min<std::size_t>(herd,1000)*phenotype(s.social,a,5)/100);
            if(n==p)score+=10;
            if(c.fire)score-=INT64_C(800000000000000);
            if(state.memory&&n==*state.memory)score+=20;
            if(remembered&&distance(n,remembered->position)<distance(p,remembered->position))score+=static_cast<std::int64_t>(std::min<Amount>(200,remembered_value/10));
            const auto route=routes.find(s.id);if(route!=routes.end()){auto d=route->second.find(n);if(d!=route->second.end()&&a.energy>s.metabolism)score-=static_cast<std::int64_t>(d->second)*20000;else if(a.energy>s.metabolism)score-=INT64_C(400000000000000);}
            auto barrier=barriers_.find(n);if(barrier!=barriers_.end())score-=barrier->second;
            return score;
        };
        auto value=score(p);for(auto n:adjacent(p))if(pass({n.x,n.y})){auto v=score(n);if(v>value){value=v;best=n;}}
        if(shared_key)shared_motion.emplace(*shared_key,best);
        plan.put(h,p,best);
    }
    plan.seal();
    // Coordinate migration using immutable proposals and prior-day membership.
    for(auto h:handles){
        const auto a=animals.get(h);const auto& s=species_.at(a.species);
        const auto proposal=plan.get(h);const auto p=proposal.first;auto best=proposal.second;const auto leader=states.at(h).group;
        const auto route=routes.find(a.species);
        if(s.social&&route!=routes.end()&&a.energy>s.metabolism&&!cells.at(p).fire&&!(leader==h)&&animals.contains(leader)&&states.at(leader).group==leader){
            const auto chief=animals.get(leader);
            if(chief.species==a.species&&chief.energy>s.metabolism){
                const auto [origin,goal]=plan.get(leader);const auto& field=route->second;
                auto current=field.find(p);
                auto viable=[&](Coord q){auto d=field.find(q);return pass({q.x,q.y})&&d!=field.end()&&(current==field.end()||d->second<=current->second);};
                const auto x=std::int64_t(p.x)+std::int64_t(goal.x)-origin.x,y=std::int64_t(p.y)+std::int64_t(goal.y)-origin.y;
                bool translated=false;
                if(!(origin==goal)&&x>=INT32_MIN&&x<=INT32_MAX&&y>=INT32_MIN&&y<=INT32_MAX){
                    Coord q{static_cast<int>(x),static_cast<int>(y)};auto d=field.find(q);
                    if(viable(q)&&(current==field.end()||d->second<current->second)){best=q;translated=true;}
                }
                if(!translated){auto separation=distance(best,goal);for(auto q:adjacent(p))if(viable(q)&&distance(q,goal)<separation){best=q;separation=distance(q,goal);}}
            }
        }
        if(!(best==p))animals.move(h,center(best),[&](fauna::Tile t){return Coord{t.x,t.y}==p||pass(t);});
    }
    InteractionIndex prey_index(index_scratch,handles,[&](Handle h)->std::optional<SpatialKey>{auto a=animals.get(h);return SpatialKey{coord(a.position),a.species};});
    std::map<Coord,std::map<std::uint32_t,unsigned>> pressure;
    for(auto cell=reservoirs.begin();cell!=reservoirs.end();) {
        for(auto i=cell->second.begin();i!=cell->second.end();) {
            const auto decay=strains_.at(i->first).decay;
            i->second-=std::min(i->second,decay?std::max<Amount>(1,i->second*decay/1000):0);
            if(!i->second)i=cell->second.erase(i);else ++i;
        }
        if(cell->second.empty())cell=reservoirs.erase(cell);else ++cell;
    }
    for(auto h:handles)for(const auto& i:states.at(h).infections)if(i.second.remaining){auto p=coord(animals.get(h).position);++pressure[p][i.first];auto& stock=reservoirs[p][i.first];stock=std::min(fauna::resource_limit,stock+strains_.at(i.first).shedding);}
    for(auto h:handles){if(!animals.contains(h))continue;auto a=animals.get(h);const auto& s=species_.at(a.species);auto p=coord(a.position);auto& c=cells.at(p);auto st=states.at(h);
        const auto appetite=phenotype(s.food,a,2,a.age<s.maturity?s.juvenile_food:1000);
        const auto thirst=phenotype(s.thirst,a,3);
        observe(st,p,day,c.fire?0:std::min<Amount>(10000,edible(c,land,s)+c.surface/2),s.memory_days);
        Amount eaten=0,nitrogen=0;
        for(auto& plant:c.cohorts){if(!(s.browse_mask&(1u<<land.species().at(plant.species).layer)))continue;auto take=std::min(appetite-eaten,plant.carbon);auto n=proportional(plant.nitrogen,take,plant.carbon);plant.carbon-=take;plant.nitrogen-=n;eaten+=take;nitrogen+=n;if(eaten==appetite)break;}
        c.cohorts.erase(std::remove_if(c.cohorts.begin(),c.cohorts.end(),[](const auto& x){return !x.carbon;}),c.cohorts.end());
        if(s.prey&&eaten<appetite){auto k=std::make_pair(p,s.prey);auto next=prey_index.first(k);while(next&&!animals.contains(prey_index.handle(*next))){prey_index.erase(k,*next);next=prey_index.first(k);}if(next){auto other=prey_index.handle(*next);prey_index.erase(k,*next);auto prey=animals.get(other);auto take=std::min(appetite-eaten,prey.carbon);auto n=proportional(prey.nitrogen,take,prey.carbon);eaten+=take;nitrogen+=n;c.litter_c+=prey.carbon-take;c.litter_n+=prey.nitrogen-n;release_pregnancy(c,states.at(other));animals.erase(other);states.erase(other);++f.deaths;++f.predation;}}
        if(eaten){st.memory=p;auto gain=std::min(s.body_capacity-a.carbon,eaten*s.assimilation/1000);auto ng=std::min(fauna::resource_limit-a.nitrogen,proportional(nitrogen,gain,eaten));a.carbon+=gain;a.nitrogen+=ng;c.litter_c+=eaten-gain;c.litter_n+=nitrogen-ng;a.energy=std::min(fauna::resource_limit,a.energy+eaten);}
        const auto water=std::min(thirst,c.surface);c.surface-=water;f.drinking+=water;
        Amount burden=0;for(const auto& entry:strains_){auto id=entry.first;const auto& strain=entry.second;auto& i=st.infections[id];if(i.remaining){burden+=strain.virulence;if(!--i.remaining)i.immune=strain.immunity_days;}else if(i.immune)--i.immune;else {auto environmental=reservoirs.find(p);Amount exposure=0;if(environmental!=reservoirs.end()){auto q=environmental->second.find(id);if(q!=environmental->second.end())exposure=q->second*strain.environmental/1000;}auto contact=pressure.find(p);if(contact!=pressure.end()){auto q=contact->second.find(id);if(q!=contact->second.end())exposure+=Amount(q->second)*strain.transmission;}const auto chance=std::min<Amount>(1000,exposure*1000/fauna::expression(a.genome,1));if(landscape::random_key(land.config().seed^key(h),day,p,id,99)%1000<chance){i.remaining=strain.recovery;++f.new_infections;}}}
        auto need=phenotype(s.metabolism,a,0,a.age<s.maturity?s.juvenile_metabolism:1000)+burden+(thirst-water)+(c.fire?s.metabolism+1:0);
        a.energy-=std::min(a.energy,need);auto respire=std::min(a.carbon,need);auto waste=proportional(a.nitrogen,respire,a.carbon);a.carbon-=respire;a.nitrogen-=waste;c.mineral_n+=waste;f.respiration+=respire;
        ++a.age;
        if(!a.carbon||a.age>=s.lifespan){c.litter_c+=a.carbon;c.litter_n+=a.nitrogen;release_pregnancy(c,st);animals.erase(h);states.erase(h);++f.deaths;}else {animals.update(h,a);states.put(h,std::move(st));}
    }
    std::set<Handle> delivered;
    for(auto h:handles){
        if(!animals.contains(h))continue;
        auto st=states.at(h);if(!st.pregnancy||st.pregnancy->due>day||animals.size()>=animals.capacity())continue;
        auto a=animals.get(h);const auto p=*st.pregnancy;
        fauna::Animal baby;baby.species=a.species;baby.position=a.position;baby.carbon=p.carbon;baby.nitrogen=p.nitrogen;baby.female=p.female;baby.mother=h;baby.father=p.father;baby.genome=p.genome;
        auto child=animals.spawn(baby);states.emplace(child,State{});st.pregnancy.reset();states.put(h,std::move(st));delivered.insert(h);++f.births;
    }
    InteractionIndex males(index_scratch,handles,[&](Handle h)->std::optional<SpatialKey>{if(!animals.contains(h))return std::nullopt;auto a=animals.get(h);const auto& s=species_.at(a.species);if(!a.female&&a.age>=s.maturity&&a.carbon>s.offspring)return SpatialKey{coord(a.position),a.species};return std::nullopt;});
    for(auto h:handles){
        if(!animals.contains(h)||animals.size()>=animals.capacity()||delivered.count(h))continue;
        auto a=animals.get(h);const auto& s=species_.at(a.species);auto st=states.at(h);
        if(!a.female||st.pregnancy||a.age<s.maturity||a.carbon<=s.offspring||random(h,3)>=std::min<Amount>(1000,phenotype(s.breeding,a,4)))continue;
        const SpatialKey mate_key{coord(a.position),a.species};auto first=males.first(mate_key,h);if(!first)continue;
        // Bound unsuccessful kinship searches in dense populations.
        auto i=*first;
        const auto attempts=std::min<std::size_t>(64,males.size(mate_key));
        for(std::size_t tries=0;tries<attempts;++tries){
            const auto father=males.handle(i);auto b=animals.get(father);auto current=i;i=males.successor(mate_key,i);
            if(kin(h,a,father,b))continue;
            const auto c1=s.offspring/2,c2=s.offspring-c1;auto n1=proportional(a.nitrogen,c1,a.carbon),n2=proportional(b.nitrogen,c2,b.carbon);
            if(n1+n2>fauna::resource_limit)continue;
            require(day<=std::numeric_limits<std::uint64_t>::max()-s.gestation_days,"gestation clock overflow");
            Pregnancy p;p.due=day+s.gestation_days;p.father=father;p.carbon=c1+c2;p.nitrogen=n1+n2;p.female=random(h,4)<500;p.genome=fauna::inherit(a.genome,b.genome,land.config().seed^day,key(h),s.mutation,50);
            a.carbon-=c1;a.nitrogen-=n1;b.carbon-=c2;b.nitrogen-=n2;animals.update(h,a);animals.update(father,b);
            if(s.gestation_days)st.pregnancy=p;
            else {fauna::Animal baby;baby.species=a.species;baby.position=a.position;baby.carbon=p.carbon;baby.nitrogen=p.nitrogen;baby.female=p.female;baby.mother=h;baby.father=father;baby.genome=p.genome;auto child=animals.spawn(baby);states.emplace(child,State{});++f.births;}
            states.put(h,std::move(st));males.erase(mate_key,current);break;
        }
    }
    using GroupKey=SpatialKey;
    InteractionIndex groups(index_scratch,animals.handles(),[&](Handle h)->std::optional<SpatialKey>{auto a=animals.get(h);if(species_.at(a.species).social)return SpatialKey{coord(a.position),a.species};return std::nullopt;});
    std::set<GroupKey> pending;for(const auto& e:groups.ranges())pending.insert(e.first);
    std::map<Handle,std::set<Handle>> splits,merges;
    while(!pending.empty()) {
        std::vector<GroupKey> component{*pending.begin()};pending.erase(component.front());
        Handle leader{};
        for(std::size_t i=0;i<component.size();++i){auto entry=component[i];const auto& r=groups.ranges().at(entry);leader=std::min(leader,groups.handle(r.begin));for(auto p:adjacent(entry.first))if(pass({p.x,p.y})&&pending.erase({p,entry.second}))component.push_back({p,entry.second});}
        ++f.groups;
        for(auto entry:component){const auto& r=groups.ranges().at(entry);for(auto i=r.begin;i<r.end;++i){auto h=groups.handle(i);auto state=states.at(h);if(state.group.slot!=fauna::no_slot){splits[state.group].insert(leader);merges[leader].insert(state.group);}state.group=leader;states.put(h,std::move(state));}}
    }
    for(const auto& e:splits)if(e.second.size()>1)f.fissions+=e.second.size()-1;
    for(const auto& e:merges)if(e.second.size()>1)f.fusions+=e.second.size()-1;
    std::vector<std::pair<Coord,landscape::Cell>> replacements;replacements.reserve(cells.size());for(auto& entry:cells)replacements.emplace_back(entry.first,std::move(entry.second));land.replace_cells(std::move(replacements));
    auto after=land.totals();after.carbon+=outside.carbon;after.nitrogen+=outside.nitrogen;after.water+=outside.water;auto body=animals.totals();auto water=paged_water?paged_water->totals():waters.totals();after.carbon+=body.carbon+water.carbon;after.nitrogen+=body.nitrogen+water.nitrogen;after.water+=water.water;add_pregnancies(after,states);
    require(before.carbon+f.land.assimilation+f.aquatic.carbon_in==after.carbon+f.land.respiration+f.land.combustion+f.respiration+f.aquatic.carbon_out&&before.nitrogen==after.nitrogen+f.land.nitrogen_emission+f.aquatic.nitrogen_out&&before.water+f.land.precipitation==after.water+f.land.evaporation+f.land.transpiration+f.land.overflow+f.land.fire_water+f.drinking+f.aquatic.water_out,"coupled resource budget mismatch");
    animals.flush_pages();states.flush_pages();
    Ecosystem result(std::move(land),1);result.animals_=std::move(animals);result.states_=std::move(states);result.waters_=std::move(waters);result.reservoirs_=std::move(reservoirs);result.flux_=f;
    result.species_=species_;result.strains_=strains_;result.barriers_=barriers_;result.routes_=routes_;result.ports_=ports_;return result;
}
}
