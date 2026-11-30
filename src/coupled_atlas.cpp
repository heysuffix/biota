#include <eco/coupled_atlas.hpp>
#include <eco/frame.hpp>
#include <eco/navigation.hpp>
#include <eco/state_pages.hpp>
#include <algorithm>
#include <fstream>
#include <locale>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace eco::streaming {
namespace {
namespace fs=std::filesystem;
void require(bool b,const char* m){if(!b)throw std::invalid_argument(m);}
Coord coord(fauna::Position p){auto t=fauna::tile_at(p);return {t.x,t.y};}
void neighbors(std::set<Coord>& cells,Coord p){cells.insert(p);for(auto d:{Coord{0,-1},Coord{-1,0},Coord{1,0},Coord{0,1}}){auto x=std::int64_t(p.x)+d.x,y=std::int64_t(p.y)+d.y;if(x>=INT32_MIN&&x<=INT32_MAX&&y>=INT32_MIN&&y<=INT32_MAX)cells.insert({static_cast<int>(x),static_cast<int>(y)});}}
landscape::Totals subtract(landscape::Totals a,landscape::Totals b){require(a.water>=b.water&&a.carbon>=b.carbon&&a.nitrogen>=b.nitrogen,"invalid resource subset");return {a.water-b.water,a.carbon-b.carbon,a.nitrogen-b.nitrogen};}
void add(landscape::Totals& a,landscape::Totals b){a.water+=b.water;a.carbon+=b.carbon;a.nitrogen+=b.nitrogen;}
std::uint64_t checksum(const std::string& s){std::uint64_t h=UINT64_C(14695981039346656037);for(unsigned char c:s){h^=c;h*=UINT64_C(1099511628211);}return h;}
constexpr std::uint64_t file_limit=1024ull*1024*1024;
std::string read_file(const fs::path& p,std::uint64_t limit){require(fs::is_regular_file(p)&&!fs::is_symlink(p),"invalid coupled file");auto n=fs::file_size(p);require(n<=limit,"coupled file size");std::ifstream in(p,std::ios::binary);require(bool(in),"coupled file open");std::string s(static_cast<std::size_t>(n),'\0');in.read(s.data(),static_cast<std::streamsize>(n));require(bool(in)&&in.peek()==std::char_traits<char>::eof()&&!in.bad(),"coupled file read");return s;}
void write_file(const fs::path& p,const std::string& s){require(s.size()<=file_limit,"coupled file size");std::ofstream out(p,std::ios::binary|std::ios::trunc);require(bool(out),"coupled file open");out.write(s.data(),static_cast<std::streamsize>(s.size()));out.close();require(bool(out),"coupled file write");}
std::string encode_cohorts(const std::vector<scaling::Cohort>& groups,std::uint64_t expiry){
    std::ostringstream out;out.imbue(std::locale::classic());out<<"ECO-ATLAS-COHORTS 1 "<<expiry<<' '<<groups.size()<<'\n';
    for(const auto& c:groups){out<<c.species<<' '<<c.tile.x<<' '<<c.tile.y<<' '<<c.female<<' '<<c.age_band<<' '<<c.count<<' '<<c.carbon<<' '<<c.nitrogen<<' '<<c.energy<<' '<<c.age_sum;for(auto p:c.alleles)out<<' '<<p[0]<<' '<<p[1];out<<'\n';}return out.str();
}
std::pair<std::vector<scaling::Cohort>,std::uint64_t> decode_cohorts(const std::string& bytes){
    std::istringstream in(bytes);in.imbue(std::locale::classic());std::string magic;unsigned version=0;std::uint64_t expiry=0;std::size_t count=0;
    require(bool(in>>magic>>version>>expiry>>count)&&magic=="ECO-ATLAS-COHORTS"&&version==1&&count<=fauna::population_limit,"cohort catalog framing");
    std::vector<scaling::Cohort> groups;for(std::size_t i=0;i<count;++i){scaling::Cohort c;unsigned female=0;require(bool(in>>c.species>>c.tile.x>>c.tile.y>>female>>c.age_band>>c.count>>c.carbon>>c.nitrogen>>c.energy>>c.age_sum)&&female<=1,"cohort catalog record");c.female=female!=0;for(auto& p:c.alleles)require(bool(in>>p[0]>>p[1]),"cohort catalog allele");groups.push_back(c);}require(encode_cohorts(groups,expiry)==bytes,"noncanonical cohort catalog");return {std::move(groups),expiry};
}
std::string manifest(unsigned version,std::uint64_t day,const std::string& state,const std::string& terrain){std::ostringstream out;out.imbue(std::locale::classic());out<<"ECO-COUPLED-ATLAS "<<version<<' '<<day<<' '<<state.size()<<' '<<checksum(state)<<' '<<checksum(terrain)<<'\n';return out.str();}
}
CoupledAtlas::CoupledAtlas(Atlas terrain,fs::path scratch,std::size_t capacity):terrain_(std::move(terrain)),core_(terrain_.empty(terrain_.day()),capacity),scratch_(fs::absolute(scratch)){
    require(fs::is_directory(scratch_),"invalid coupled scratch directory");
    for(auto id:terrain_.chunk_keys())if(!terrain_.resident(id)&&!terrain_.disk_backed(id))terrain_.spill(id,scratch_);
}
landscape::Totals CoupledAtlas::nonland_totals()const{
    auto t=subtract(core_.totals(),core_.land().totals());
    if(paged_water_){auto w=paged_water_->totals();add(t,{w.water,w.carbon,w.nitrogen});}
    add(t,cohort_totals());return t;
}
landscape::Totals CoupledAtlas::totals()const{auto t=terrain_.totals();add(t,nonland_totals());return t;}
const aquatic::Hydroscape& CoupledAtlas::waters()const{
    require(!paged_water_,"water pages active; use water_body or materialize_waters");
    return core_.waters();
}
aquatic::Body CoupledAtlas::water_body(aquatic::BodyId id)const{return paged_water_?paged_water_->read(id):core_.waters().bodies().at(id);}
aquatic::Hydroscape CoupledAtlas::materialize_waters()const{return paged_water_?paged_water_->materialize():core_.waters();}
void CoupledAtlas::set_paged_water(bool enabled){
    if(enabled==water_is_paged())return;
    if(enabled){auto next=aquatic::PagedHydroscape::create(core_.waters(),scratch_);paged_water_.emplace(std::move(next));core_.waters_=aquatic::Hydroscape{};}
    else{auto next=paged_water_->materialize();core_.waters_=std::move(next);paged_water_.reset();}
}
void CoupledAtlas::set_paged_fauna(bool enabled,std::size_t cache_pages){
    auto animals=core_.animals_.clone();auto states=core_.states_;
    if(enabled){animals.page_to_disk(scratch_,cache_pages);states.page_to_disk(scratch_,cache_pages);}
    else {animals.make_resident();states.make_resident();}
    core_.animals_=std::move(animals);core_.states_=std::move(states);
}
void CoupledAtlas::add_water_body(aquatic::BodyId id,aquatic::Body b){require_exact();require(!paged_water_,"disable water paging to change topology");core_.add_water_body(id,b);}
void CoupledAtlas::connect_water(aquatic::Link link){require_exact();require(!paged_water_,"disable water paging to change topology");core_.connect_water(link);}
ecosystem::Ecosystem CoupledAtlas::clone_with_water(landscape::Landscape land)const{
    auto result=core_.clone_with_land(std::move(land));
    if(paged_water_)result.waters_=paged_water_->materialize();
    return result;
}
fauna::Handle CoupledAtlas::spawn(const fauna::Animal& a){require_exact();const auto& s=core_.species_.at(a.species);require(a.carbon<=s.body_capacity&&a.age<s.lifespan&&terrain_.read(coord(a.position)).has_value(),"invalid spawn");auto h=core_.animals_.spawn(a);try{core_.states_.emplace(h,ecosystem::State{});}catch(...){core_.animals_.erase(h);throw;}return h;}
void CoupledAtlas::set_barrier(Coord p,unsigned cost){require_exact();require(cost<=1000&&terrain_.read(p).has_value(),"invalid barrier");if(cost)core_.barriers_[p]=cost;else core_.barriers_.erase(p);}
void CoupledAtlas::set_route(std::uint32_t species,Coord summer,Coord winter){require_exact();core_.species_.at(species);require(terrain_.read(summer).has_value()&&terrain_.read(winter).has_value(),"invalid route");core_.routes_[species]={summer,winter};}
void CoupledAtlas::set_water_port(Coord cell,aquatic::BodyId body,unsigned fraction){require_exact();require(fraction<=1000&&(paged_water_?paged_water_->contains(body):core_.waters().bodies().count(body)!=0)&&terrain_.read(cell).has_value(),"invalid water port");auto key=std::make_pair(cell,body);if(fraction)core_.ports_[key]=fraction;else core_.ports_.erase(key);}
void CoupledAtlas::require_exact()const{require(cohorts_.empty(),"promote cohorts before changing ecological inputs");}
std::uint64_t CoupledAtlas::aggregate_count()const noexcept{std::uint64_t n=0;for(const auto& c:cohorts_)n+=c.count;return n;}
landscape::Totals CoupledAtlas::cohort_totals()const noexcept{landscape::Totals t{};for(const auto& c:cohorts_){t.carbon+=c.carbon;t.nitrogen+=c.nitrogen;}return t;}
scaling::CohortWorld CoupledAtlas::cohort_state()const{
    std::set<Coord> refs;for(auto h:population().handles())refs.insert(coord(population().get(h).position));for(const auto& c:cohorts_)refs.insert({c.tile.x,c.tile.y});
    auto cells=terrain_.read_cells({refs.begin(),refs.end()});require(cells.size()==refs.size(),"missing cohort cell");
    auto land=terrain_.empty(terrain_.day(),std::max(landscape::cell_limit,cells.size()));for(auto& e:cells)land.insert(e.first,std::move(e.second));
    scaling::CohortWorld out(core_.clone_with_land(std::move(land)));out.groups_=cohorts_;out.expiry_=cohort_expiry_;out.validate();return out;
}
void CoupledAtlas::validate_cohorts()const{
    if(cohorts_.empty()){require(!cohort_expiry_,"empty cohort lease");return;}
    require(cohort_expiry_>terrain_.day()&&cohort_expiry_-terrain_.day()<=30,"invalid cohort lease");
    require(aggregate_count()<=population().capacity()-population().size(),"cohort capacity");
}
void CoupledAtlas::import_cohorts(scaling::CohortWorld state){
    // Only fauna is replaced: the streamed terrain and water revisions are unchanged.
    state.base_.animals_.flush_pages();state.base_.states_.flush_pages();
    core_.animals_=std::move(state.base_.animals_);core_.states_=std::move(state.base_.states_);
    cohorts_=std::move(state.groups_);cohort_expiry_=state.expiry_;
}
void CoupledAtlas::promote_cohorts(){if(cohorts_.empty())return;auto state=cohort_state();state.promote_all();import_cohorts(std::move(state));}
std::uint64_t CoupledAtlas::digest()const{
    auto hash=wire::fnv1a64("ECO-ATLAS-JOURNAL1");
    auto add_part=[&](const std::string& bytes){
        std::string length;wire::append_le(length,bytes.size(),8);
        hash=wire::fnv1a64(length,hash);hash=wire::fnv1a64(bytes,hash);
    };
    add_part(terrain_.empty(terrain_.day()).save());
    auto keys=terrain_.chunk_keys();
    std::string count;wire::append_le(count,keys.size(),8);add_part(count);
    for(auto id:keys){
        auto local=terrain_.empty(terrain_.day());
        for(auto& e:terrain_.read_chunk(id))local.insert(e.first,std::move(e.second));
        add_part(local.save());
    }
    add_part(clone_with_water(terrain_.empty(terrain_.day())).save());
    add_part(encode_cohorts(cohorts_,cohort_expiry_));
    return hash;
}
void CoupledAtlas::apply_land(const std::vector<landscape::Command>& commands){
    require_exact();
    require(commands.size()<=landscape::cell_limit,"command limit");
    std::vector<Coord> positions;
    positions.reserve(commands.size());
    for(const auto& command:commands)positions.push_back(command.position);
    auto cells=terrain_.read_cells(positions);
    auto window=terrain_.empty(terrain_.day());
    for(auto& entry:cells)window.insert(entry.first,std::move(entry.second));
    window.apply(commands);
    std::vector<std::pair<Coord,Cell>> next;
    next.reserve(window.cells().size());
    for(const auto& entry:window.cells())next.emplace_back(entry.first,entry.second);
    terrain_.replace_cells(std::move(next));
}
void CoupledAtlas::step(unsigned workers){step_impl(workers,nullptr,nullptr);}
void CoupledAtlas::step_impl(unsigned workers,const ecosystem::MotionLod* policy,ecosystem::MotionStats* stats){
    validate_cohorts();
    const auto land_before=terrain_.totals();auto before=land_before;add(before,nonland_totals());
    auto staged=terrain_;staged.step_bounded(scratch_,workers);auto f=staged.flux();
    landscape::Totals land_after{land_before.water+f.precipitation-f.evaporation-f.transpiration-f.overflow-f.fire_water,land_before.carbon+f.assimilation-f.respiration-f.combustion,land_before.nitrogen-f.nitrogen_emission};
    std::set<Coord> needed;for(auto h:core_.animals_.handles())neighbors(needed,coord(core_.animals_.get(h).position));for(const auto& e:core_.ports_)needed.insert(e.first.first);for(const auto& c:cohorts_)neighbors(needed,{c.tile.x,c.tile.y});
    auto cells=staged.read_cells({needed.begin(),needed.end()});
    auto model=staged.empty(staged.day(),std::max(landscape::cell_limit,cells.size()));for(auto& e:cells)model.insert(e.first,std::move(e.second));
    const auto outside=subtract(land_after,model.totals());ecosystem::Ecosystem::RouteFields fields;
    if(!core_.routes_.empty()){
        std::vector<std::pair<Coord,unsigned>> costs;for(auto id:staged.chunk_keys())for(const auto& e:staged.read_chunk(id)){auto b=core_.barriers_.find(e.first);auto cost=b==core_.barriers_.end()?0:b->second;if(!e.second.fire&&cost<1000)costs.emplace_back(e.first,1+cost);}
        navigation::Network network(costs);for(const auto& e:core_.routes_){auto target=staged.day()%model.config().year_days<model.config().year_days/2?e.second.first:e.second.second;auto field=network.field(target);auto& selected=fields[e.first];for(const auto& c:model.cells()){auto d=field.find(c.first);if(d!=field.end())selected.emplace(*d);}}
    }
    auto water=paged_water_;
    auto next=core_.advance_after_land(std::move(model),f,subtract(before,cohort_totals()),outside,&fields,water?&*water:nullptr,policy,stats,fauna_is_paged()?&scratch_:nullptr);
    auto groups=cohorts_;auto expiry=cohort_expiry_;
    if(!groups.empty()){
        groups=scaling::CohortWorld::advance_groups(next,std::move(groups),next.flux_);
        if(groups.empty()||staged.day()>=expiry){for(const auto& c:groups)for(const auto& a:c.materialize())next.spawn(a);groups.clear();expiry=0;}
        scaling::CohortWorld::validate_groups(next,groups,expiry);
        auto after=next.totals();add(after,outside);if(water){auto w=water->totals();add(after,{w.water,w.carbon,w.nitrogen});}for(const auto& c:groups)add(after,{0,c.carbon,c.nitrogen});
        const auto& ledger=next.flux_;require(before.carbon+ledger.land.assimilation+ledger.aquatic.carbon_in==after.carbon+ledger.land.respiration+ledger.land.combustion+ledger.respiration+ledger.aquatic.carbon_out&&before.nitrogen==after.nitrogen+ledger.land.nitrogen_emission+ledger.aquatic.nitrogen_out&&before.water+ledger.land.precipitation==after.water+ledger.land.evaporation+ledger.land.transpiration+ledger.land.overflow+ledger.land.fire_water+ledger.drinking+ledger.aquatic.water_out,"atlas cohort resource balance");
        next.animals_.flush_pages();next.states_.flush_pages();
    }
    std::vector<std::pair<Coord,Cell>> changes(next.land().cells().begin(),next.land().cells().end());staged.replace_cells(std::move(changes));
    next.land_=staged.empty(staged.day());
    terrain_=std::move(staged);core_=std::move(next);paged_water_=std::move(water);cohorts_=std::move(groups);cohort_expiry_=expiry;
}
namespace {
void validate_lod(const ecosystem::MotionLod& p){require(!p.interests.empty()&&p.interests.size()<=64&&p.minimum_group>=2&&p.minimum_group<=fauna::population_limit,"invalid motion LOD policy");}
std::string without_positions(const std::string& image){
    std::istringstream in(image);in.imbue(std::locale::classic());std::ostringstream out;out.imbue(std::locale::classic());std::string row;
    std::size_t capacity=0,slots=0,free=0;require(bool(in>>capacity>>slots>>free),"invalid population image");std::getline(in,row);out<<capacity<<' '<<slots<<' '<<free<<'\n';
    for(std::size_t i=0;i<=slots;++i){require(bool(std::getline(in,row)),"missing population allocator row");out<<row<<'\n';}
    while(std::getline(in,row)){std::istringstream fields(row);fields.imbue(std::locale::classic());std::uint32_t slot=0,generation=0,species=0;std::int64_t x=0,y=0;require(bool(fields>>slot>>generation>>species>>x>>y),"invalid population row");std::string rest;std::getline(fields,rest);out<<slot<<' '<<generation<<' '<<species<<rest<<'\n';}
    return out.str();
}
auto flux_key(const ecosystem::Flux& f){const auto& l=f.land;const auto& w=f.aquatic;return std::make_tuple(l.precipitation,l.evaporation,l.transpiration,l.overflow,l.fire_water,l.assimilation,l.respiration,l.combustion,l.nitrogen_emission,w.carbon_in,w.carbon_out,w.water_out,w.nitrogen_out,w.oxygen_in,w.oxygen_out,f.drinking,f.respiration,f.births,f.deaths,f.predation,f.new_infections,f.groups,f.fissions,f.fusions);}
std::uint64_t tile_distance(Coord a,Coord b){auto x=std::int64_t(a.x)-b.x,y=std::int64_t(a.y)-b.y;return static_cast<std::uint64_t>((x<0?-x:x)+(y<0?-y:y));}
}
CoupledAtlas CoupledAtlas::clone_for_tick()const{
    CoupledAtlas out(terrain_,scratch_,1);out.core_=core_.clone_with_land(terrain_.empty(terrain_.day()));out.paged_water_=paged_water_;out.cohorts_=cohorts_;out.cohort_expiry_=cohort_expiry_;return out;
}
namespace {
using Stocks=std::array<std::uint64_t,4>;
using AnimalKey=std::pair<Coord,std::uint32_t>;
struct ErrorStocks {
    Stocks left{},right{},delta{};
    void add(Stocks a,Stocks b){for(unsigned i=0;i<4;++i){left[i]+=a[i];right[i]+=b[i];delta[i]+=a[i]>b[i]?a[i]-b[i]:b[i]-a[i];}}
    unsigned error(unsigned i)const{
        auto d=std::max(left[i],right[i]);if(!d)return 0;
        auto rem=delta[i]%d;unsigned q=static_cast<unsigned>(delta[i]/d)*1000;std::uint64_t accum=0;
        for(unsigned j=0;j<1000;++j){accum+=rem;if(accum>=d){++q;accum-=d;}}
        return q+(accum!=0);
    }
};
template<class K>void measure(ErrorStocks& e,const std::map<K,Stocks>& a,const std::map<K,Stocks>& b){
    for(const auto& item:a){auto it=b.find(item.first);e.add(item.second,it==b.end()?Stocks{}:it->second);}
    for(const auto& item:b)if(!a.count(item.first))e.add({},item.second);
}
Stocks cell_stocks(const Cell& c){Stocks t{c.surface+c.groundwater+c.snow,c.litter_c,c.mineral_n+c.litter_n,0};for(const auto& p:c.cohorts){t[1]+=p.carbon;t[2]+=p.nitrogen;}for(const auto& p:c.seeds){t[1]+=p.carbon;t[2]+=p.nitrogen;}return t;}
Stocks water_stocks(const aquatic::Body& b){Stocks t{b.water,0,b.mineral_n,b.oxygen};for(auto s:{b.producer,b.grazer,b.predator,b.detritus}){t[1]+=s.carbon;t[2]+=s.nitrogen;}return t;}
}
void CoupledAtlas::compare_cohorts(const CoupledAtlas& exact,const CoupledAtlas& candidate,scaling::CohortAudit& result,unsigned day,unsigned tolerance,const std::vector<Coord>& interests,unsigned radius){
    auto near=[&](Coord p){for(auto q:interests)if(tile_distance(p,q)<=radius)return true;return false;};
    auto record=[&](unsigned metric,unsigned value){auto& worst=result.worst_permille[metric];worst=std::max(worst,value);if(value>tolerance&&!result.first_exceeded_day)result.first_exceeded_day=day;};
    auto fail=[&]{if(!result.first_exceeded_day)result.first_exceeded_day=day;};
    auto animals=[&](const CoupledAtlas& w){std::map<AnimalKey,Stocks> out;auto add_stock=[&](AnimalKey k,Stocks v){auto& s=out[k];for(unsigned i=0;i<4;++i)s[i]+=v[i];};for(auto h:w.population().handles()){auto a=w.population().get(h);add_stock({coord(a.position),a.species},{1,a.carbon,a.nitrogen,a.energy});}for(const auto& c:w.cohorts_){add_stock({{c.tile.x,c.tile.y},c.species},{c.count,c.carbon,c.nitrogen,c.energy});}return out;};
    ErrorStocks counts;counts.add({exact.population().size(),0,0,0},{candidate.population().size()+candidate.aggregate_count(),0,0,0});record(0,counts.error(0));
    ErrorStocks a;measure(a,animals(exact),animals(candidate));for(unsigned i=0;i<4;++i)record(i+1,a.error(i));
    auto animal_key=[](const fauna::Animal& v){return std::make_tuple(v.species,v.position.x,v.position.y,v.carbon,v.nitrogen,v.energy,v.age,v.female,v.mother,v.father,v.genome.alleles);};
    for(auto h:exact.population().handles()){auto v=exact.population().get(h);if(near(coord(v.position))&&(!candidate.population().contains(h)||animal_key(v)!=animal_key(candidate.population().get(h))||!(exact.state(h).memory==candidate.state(h).memory)))fail();}
    for(auto h:candidate.population().handles()){auto v=candidate.population().get(h);if(near(coord(v.position))&&(!exact.population().contains(h)||animal_key(v)!=animal_key(exact.population().get(h))||!(exact.state(h).memory==candidate.state(h).memory)))fail();}
    for(const auto& c:candidate.cohorts_)if(near({c.tile.x,c.tile.y}))fail();
    ErrorStocks terrain;auto keys=exact.terrain_.chunk_keys();require(keys==candidate.terrain_.chunk_keys(),"cohort audit topology");
    for(auto id:keys){auto x=exact.terrain_.read_chunk(id),y=candidate.terrain_.read_chunk(id);require(x.size()==y.size(),"cohort audit cells");auto a=exact.terrain_.empty(exact.terrain_.day()),b=candidate.terrain_.empty(candidate.terrain_.day());for(const auto& item:x){const auto& other=y.at(item.first);terrain.add(cell_stocks(item.second),cell_stocks(other));if(near(item.first)){a.insert(item.first,item.second);b.insert(item.first,other);}}if(a.save()!=b.save())fail();}
    for(unsigned i=0;i<3;++i)record(i+5,terrain.error(i));
    ErrorStocks water;auto bodies=exact.materialize_waters();for(const auto& item:bodies.bodies())water.add(water_stocks(item.second),water_stocks(candidate.water_body(item.first)));
    for(unsigned i=0;i<4;++i)record(i+8,water.error(i));
}
scaling::CohortAudit CoupledAtlas::focus_cohorts(const std::vector<Coord>& interests,unsigned radius,unsigned minimum,unsigned days,unsigned tolerance,unsigned workers){
    require(!interests.empty()&&interests.size()<=64&&minimum>=2&&minimum<=fauna::population_limit&&days&&days<=30&&tolerance<=2000&&workers&&workers<=64&&terrain_.day()<=std::numeric_limits<std::uint64_t>::max()-days,"invalid atlas cohort focus");
    auto exact=clone_for_tick();exact.promote_cohorts();auto candidate=exact.clone_for_tick();
    if(!scaling::CohortWorld::compatible(candidate.core_)){scaling::CohortAudit rejected;rejected.first_exceeded_day=1;rejected.candidate_failed=true;promote_cohorts();return rejected;}
    auto state=candidate.cohort_state();state.focus(interests,radius,minimum,days);candidate.import_cohorts(std::move(state));
    auto before=exact.totals(),after=candidate.totals();require(before.water==after.water&&before.carbon==after.carbon&&before.nitrogen==after.nitrogen&&exact.population().size()==candidate.population().size()+candidate.aggregate_count(),"atlas cohort transition balance");
    scaling::CohortAudit result;
    if(candidate.cohorts_.empty()){*this=std::move(candidate);return result;}
    auto trial=candidate.clone_for_tick();
    for(unsigned day=1;day<=days;++day){exact.step(workers);try{trial.step(workers);}catch(const std::invalid_argument&){result.first_exceeded_day=day;result.candidate_failed=true;break;}compare_cohorts(exact,trial,result,day,tolerance,interests,radius);if(!result.accepted())break;}
    if(result.accepted())*this=std::move(candidate);else promote_cohorts();return result;
}
ecosystem::MotionStats CoupledAtlas::step_lod(const ecosystem::MotionLod& policy,unsigned workers){
    require_exact();validate_lod(policy);require(!policy.approximate,"approximate LOD requires checked execution");ecosystem::MotionStats stats;step_impl(workers,&policy,&stats);return stats;
}
LodResult CoupledAtlas::step_checked_lod(const ecosystem::MotionLod& policy,unsigned tolerance,unsigned max_error,unsigned workers){
    require_exact();validate_lod(policy);require(policy.approximate&&tolerance<=1000&&max_error<=2,"invalid checked LOD bounds");
    auto exact=clone_for_tick();exact.step(workers);auto candidate=clone_for_tick();LodResult result;
    try{candidate.step_impl(workers,&policy,&result.motion);}catch(const std::invalid_argument&){result.candidate_failed=true;*this=std::move(exact);return result;}
    auto reference_population=exact.population().state_image(),candidate_population=candidate.population().state_image();
    result.nonposition_equal=without_positions(reference_population)==without_positions(candidate_population)&&flux_key(exact.flux())==flux_key(candidate.flux());
    // Canonical metadata includes all individual behavior, pregnancies, pathogens,
    // species, ports, routes, barriers, and the complete aquatic state.
    if(result.nonposition_equal){auto metadata=[](const CoupledAtlas& world,const std::string& pop){auto image=world.clone_with_water(world.terrain_.empty(world.terrain_.day())).state_image();return image.substr(world.core_.land().save().size()+pop.size());};result.nonposition_equal=metadata(exact,reference_population)==metadata(candidate,candidate_population);}
    if(result.nonposition_equal){
        auto keys=exact.terrain_.chunk_keys();result.nonposition_equal=keys==candidate.terrain_.chunk_keys();
        for(auto id:keys){if(!result.nonposition_equal)break;auto serialize=[&](const CoupledAtlas& world){auto land=world.terrain_.empty(world.terrain_.day());for(auto& e:world.terrain_.read_chunk(id))land.insert(e.first,std::move(e.second));return land.save();};result.nonposition_equal=serialize(exact)==serialize(candidate);}
    }
    auto handles=exact.population().handles();if(handles==candidate.population().handles()){
        for(auto h:handles){auto a=exact.population().get(h).position,b=candidate.population().get(h).position;if(a.x!=b.x||a.y!=b.y){++result.displaced;result.maximum_tile_error=std::max(result.maximum_tile_error,tile_distance(coord(a),coord(b)));
            for(auto interest:policy.interests)if(tile_distance(coord(a),interest)<=policy.exact_radius||tile_distance(coord(b),interest)<=policy.exact_radius||(population().contains(h)&&tile_distance(coord(population().get(h).position),interest)<=policy.exact_radius))result.protected_zone_equal=false;}}
        result.displaced_permille=handles.empty()?0:static_cast<unsigned>((result.displaced*1000+handles.size()-1)/handles.size());
    }else{result.nonposition_equal=false;result.displaced_permille=1000;}
    result.accepted=result.nonposition_equal&&result.protected_zone_equal&&result.displaced_permille<=tolerance&&result.maximum_tile_error<=max_error;
    *this=result.accepted?std::move(candidate):std::move(exact);return result;
}
ecosystem::Ecosystem CoupledAtlas::materialize(std::size_t capacity)const{
    require(terrain_.cell_count()<=capacity,"materialization cell limit");auto land=terrain_.empty(terrain_.day(),capacity);for(auto id:terrain_.chunk_keys())for(auto& e:terrain_.read_chunk(id))land.insert(e.first,std::move(e.second));auto result=clone_with_water(std::move(land));result.animals_.make_resident();result.states_.make_resident();for(const auto& c:cohorts_)for(const auto& a:c.materialize())result.spawn(a);return result;
}
landscape::Landscape CoupledAtlas::reference_land()const{
    std::set<Coord> refs;for(auto h:core_.animals_.handles()){refs.insert(coord(core_.animals_.get(h).position));const auto& s=core_.states_.at(h);if(s.memory)refs.insert(*s.memory);for(auto m:s.memories)refs.insert(m.position);}
    for(const auto& c:cohorts_)refs.insert({c.tile.x,c.tile.y});
    for(const auto& e:core_.barriers_)refs.insert(e.first);
    for(const auto& e:core_.routes_){refs.insert(e.second.first);refs.insert(e.second.second);}
    for(const auto& e:core_.reservoirs_)refs.insert(e.first);
    for(const auto& e:core_.ports_)refs.insert(e.first.first);
    auto cells=terrain_.read_cells({refs.begin(),refs.end()});require(cells.size()==refs.size(),"missing coupled reference");auto land=terrain_.empty(terrain_.day(),std::max(landscape::cell_limit,cells.size()));for(auto& e:cells)land.insert(e.first,std::move(e.second));return land;
}
void CoupledAtlas::save_catalog(const fs::path& directory)const{save_catalog_impl(directory,false);}
void CoupledAtlas::save_paged_catalog(const fs::path& directory)const{save_catalog_impl(directory,true);}
void CoupledAtlas::save_catalog_impl(const fs::path& directory,bool paged)const{
    require(fs::create_directory(directory),"coupled catalog exists");
    try{
        terrain_.save_catalog(directory/"terrain");
        auto state=clone_with_water(reference_land()).save();
        if(paged)StatePages::write(directory/"state",state);
        else write_file(directory/"ecosystem.eco",state);
        auto terrain=read_file(directory/"terrain"/"manifest.eco",16*1024*1024);
        auto header=manifest(paged?2:1,terrain_.day(),state,terrain);
        if(!cohorts_.empty()){
            auto groups=encode_cohorts(cohorts_,cohort_expiry_);write_file(directory/"cohorts.eco",groups);
            header=manifest(paged?4:3,terrain_.day(),state,terrain)+std::to_string(checksum(groups))+"\n";
        }
        write_file(directory/"manifest.tmp",header);
        fs::rename(directory/"manifest.tmp",directory/"manifest.eco");
    }catch(...){std::error_code e;fs::remove_all(directory,e);throw;}
}
CoupledAtlas CoupledAtlas::open_catalog(const fs::path& directory,const fs::path& scratch){return open_catalog(directory,scratch,false);}
CoupledAtlas CoupledAtlas::open_catalog(const fs::path& directory,const fs::path& scratch,bool paged_water){return open_catalog(directory,scratch,paged_water,0);}
CoupledAtlas CoupledAtlas::open_catalog(const fs::path& directory,const fs::path& scratch,bool paged_water,std::size_t fauna_cache_pages){
    auto header=read_file(directory/"manifest.eco",1024);
    const bool mixed=header.rfind("ECO-COUPLED-ATLAS 3 ",0)==0||header.rfind("ECO-COUPLED-ATLAS 4 ",0)==0;
    const bool paged=header.rfind("ECO-COUPLED-ATLAS 2 ",0)==0||header.rfind("ECO-COUPLED-ATLAS 4 ",0)==0;
    require(mixed||paged||header.rfind("ECO-COUPLED-ATLAS 1 ",0)==0,"unsupported coupled catalog");
    auto state=paged?StatePages::open(directory/"state").restore():read_file(directory/"ecosystem.eco",file_limit);
    auto terrain_manifest=read_file(directory/"terrain"/"manifest.eco",16*1024*1024);
    auto terrain=Atlas::open_catalog(directory/"terrain",scratch);
    auto expected=manifest(mixed?(paged?4:3):(paged?2:1),terrain.day(),state,terrain_manifest);
    std::vector<scaling::Cohort> groups;std::uint64_t expiry=0;
    if(mixed){auto bytes=read_file(directory/"cohorts.eco",file_limit);expected+=std::to_string(checksum(bytes))+"\n";std::tie(groups,expiry)=decode_cohorts(bytes);require(expiry&&!groups.empty(),"empty cohort catalog");}
    require(header==expected,"coupled manifest mismatch");auto core=ecosystem::Ecosystem::load(state,std::max(landscape::cell_limit,terrain.cell_count()));require(core.land().day()==terrain.day(),"coupled clock mismatch");
    CoupledAtlas result(std::move(terrain),scratch,1);result.core_=std::move(core);result.cohorts_=std::move(groups);result.cohort_expiry_=expiry;require(result.reference_land().save()==result.core_.land().save(),"coupled reference mismatch");
    result.core_.land_=result.terrain_.empty(result.terrain_.day());result.validate_cohorts();if(mixed)(void)result.cohort_state();result.set_paged_water(paged_water);if(fauna_cache_pages)result.set_paged_fauna(true,fauna_cache_pages);return result;
}
}
