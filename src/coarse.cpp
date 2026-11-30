#include <eco/coarse.hpp>
#include <algorithm>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace eco::scaling {
namespace {
using N=std::uint64_t;
using landscape::Coord;
constexpr N limit=fauna::resource_limit;
constexpr std::size_t max_bytes=1024ull*1024*1024;
void require(bool b,const char* m){if(!b)throw std::invalid_argument(m);}
N ratio(N a,N b,N d){
    if(!a||!b||!d)return 0;
    if(a<=std::numeric_limits<N>::max()/b)return a*b/d;
    // In all calls b<=d and d<=population_limit*resource_limit.
    N q=0,r=0;for(int i=63;i>=0;--i){q*=2;r*=2;if((a>>i)&1)r+=b;q+=r/d;r%=d;}return q;
}
N age(const Cohort& c){return c.age_sum/c.count;}
auto key(const Cohort& c){return std::make_tuple(c.tile.y,c.tile.x,c.species,c.female,age(c));}
Coord position(const Cohort& c){return {c.tile.x,c.tile.y};}
N trait(const Cohort& c,unsigned i){return (c.alleles[i][0]+c.alleles[i][1])/(2*c.count);}
N demand(const Cohort& c,N base,unsigned index,unsigned stage=1000){return (base*trait(c,index)/1000*stage/1000)*c.count;}
N food(const landscape::Cell& c,const landscape::Landscape& l,const ecosystem::Species& s){N n=0;for(const auto& p:c.cohorts)if(s.browse_mask&(1u<<l.species().at(p.species).layer))n+=p.carbon;return n;}
std::vector<Coord> neighbors(Coord p){std::vector<Coord> result;for(auto d:{Coord{0,-1},Coord{-1,0},Coord{1,0},Coord{0,1}}){auto x=std::int64_t(p.x)+d.x,y=std::int64_t(p.y)+d.y;if(x>=INT32_MIN&&x<=INT32_MAX&&y>=INT32_MIN&&y<=INT32_MAX)result.push_back({static_cast<int>(x),static_cast<int>(y)});}return result;}
void combine(std::vector<Cohort>& groups){std::sort(groups.begin(),groups.end(),[](const auto& a,const auto& b){return key(a)<key(b);});std::vector<Cohort> merged;for(auto& c:groups){if(!merged.empty()&&key(merged.back())==key(c))merged.back().merge(c);else merged.push_back(std::move(c));}groups.swap(merged);}
N checksum(const std::string& s){N h=UINT64_C(14695981039346656037);for(unsigned char c:s){h^=c;h*=UINT64_C(1099511628211);}return h;}
}
CohortAudit CohortWorld::audit(const ecosystem::Ecosystem& world,unsigned days,unsigned tolerance,unsigned workers){
    require(days&&days<=30&&tolerance<=2000&&workers&&workers<=64,"invalid cohort audit bounds");
    return compare(ecosystem::Ecosystem::load(world.save()),compact(world),days,tolerance,workers);
}
CohortAudit CohortWorld::compare(ecosystem::Ecosystem exact,CohortWorld coarse,unsigned days,unsigned tolerance,unsigned workers){
    CohortAudit result;
    using Stocks=std::array<N,4>;
    using AnimalKey=std::pair<Coord,std::uint32_t>;
    auto add=[](Stocks& a,Stocks b){for(unsigned i=0;i<4;++i)a[i]+=b[i];};
    auto difference=[](N a,N b){return a>b?a-b:b-a;};
    auto normalized=[](N difference,N a,N b){const auto d=std::max(a,b);return d?static_cast<unsigned>((difference*1000+d-1)/d):0u;};
    auto measure=[&](unsigned offset,const auto& a,const auto& b,unsigned n,unsigned day){
        Stocks left{},right{},delta{};
        for(const auto& e:a){add(left,e.second);auto i=b.find(e.first);for(unsigned j=0;j<n;++j)delta[j]+=difference(e.second[j],i==b.end()?0:i->second[j]);}
        for(const auto& e:b){add(right,e.second);if(!a.count(e.first))add(delta,e.second);}
        for(unsigned j=0;j<n;++j){auto value=normalized(delta[j],left[j],right[j]);auto& worst=result.worst_permille[offset+j];worst=std::max(worst,value);if(value>tolerance&&!result.first_exceeded_day)result.first_exceeded_day=day;}
    };
    auto land_stocks=[](const landscape::Landscape& land){std::map<Coord,Stocks> out;for(const auto& e:land.cells()){const auto& c=e.second;Stocks t{c.surface+c.groundwater+c.snow,c.litter_c,c.mineral_n+c.litter_n,0};for(const auto& p:c.cohorts){t[1]+=p.carbon;t[2]+=p.nitrogen;}for(const auto& p:c.seeds){t[1]+=p.carbon;t[2]+=p.nitrogen;}out.emplace(e.first,t);}return out;};
    auto water_stocks=[](const aquatic::Hydroscape& waters){std::map<aquatic::BodyId,Stocks> out;for(const auto& e:waters.bodies()){const auto& b=e.second;Stocks t{b.water,0,b.mineral_n,b.oxygen};for(auto s:{b.producer,b.grazer,b.predator,b.detritus}){t[1]+=s.carbon;t[2]+=s.nitrogen;}out.emplace(e.first,t);}return out;};
    for(unsigned day=1;day<=days;++day){
        exact.step(workers);
        try{coarse.step(workers);}catch(const std::invalid_argument&){result.first_exceeded_day=day;result.candidate_failed=true;return result;}
        auto value=normalized(difference(exact.population().size(),coarse.count()),exact.population().size(),coarse.count());
        result.worst_permille[0]=std::max(result.worst_permille[0],value);if(value>tolerance&&!result.first_exceeded_day)result.first_exceeded_day=day;
        std::map<AnimalKey,Stocks> a,b;
        for(auto h:exact.population().handles()){auto animal=exact.population().get(h);auto p=fauna::tile_at(animal.position);add(a[{{p.x,p.y},animal.species}],{1,animal.carbon,animal.nitrogen,animal.energy});}
        for(auto h:coarse.base_.population().handles()){auto animal=coarse.base_.population().get(h);auto p=fauna::tile_at(animal.position);add(b[{{p.x,p.y},animal.species}],{1,animal.carbon,animal.nitrogen,animal.energy});}
        for(const auto& c:coarse.groups_)add(b[{position(c),c.species}],{c.count,c.carbon,c.nitrogen,c.energy});
        measure(1,a,b,4,day);measure(5,land_stocks(exact.land()),land_stocks(coarse.land()),3,day);
        measure(8,water_stocks(exact.waters()),water_stocks(coarse.base_.waters()),4,day);
    }
    return result;
}
bool CohortWorld::eligible(const ecosystem::Ecosystem& w){
    return w.land().cells().size()<=landscape::cell_limit&&compatible(w);
}
bool CohortWorld::compatible(const ecosystem::Ecosystem& w){
    if(!w.strains_.empty()||!w.routes_.empty()||!w.reservoirs_.empty())return false;
    for(const auto& e:w.species_){const auto& s=e.second;if(s.prey||s.social||s.breeding||s.gestation_days||s.memory_days)return false;}
    for(auto h:w.animals_.handles()){const auto& st=w.states_.at(h);if(h.generation==UINT32_MAX||st.pregnancy||!st.infections.empty()||!st.memories.empty()||st.group.slot!=fauna::no_slot)return false;}
    return true;
}
CohortWorld CohortWorld::compact(const ecosystem::Ecosystem& w){
    require(eligible(w),"unsupported cohort behavior");CohortWorld out(ecosystem::Ecosystem::load(w.save()));
    for(auto h:out.base_.animals_.handles()){auto a=out.base_.animals_.get(h);out.groups_.push_back(Cohort::aggregate({a}));out.base_.animals_.erase(h);}
    out.base_.states_.clear();combine(out.groups_);out.validate();return out;
}
N CohortWorld::aggregate_count()const noexcept{N n=0;for(const auto& c:groups_)n+=c.count;return n;}
N CohortWorld::count()const noexcept{return individual_count()+aggregate_count();}
CohortWorld CohortWorld::hybrid(const ecosystem::Ecosystem& w){
    require(eligible(w),"unsupported hybrid behavior");return CohortWorld(ecosystem::Ecosystem::load(w.save()));
}
void CohortWorld::promote_all(){
    for(const auto& c:groups_)for(const auto& a:c.materialize())base_.spawn(a);
    groups_.clear();expiry_=0;
}
void CohortWorld::focus(const std::vector<Coord>& interests,unsigned radius,unsigned minimum,unsigned days){
    auto near=[&](Coord p){for(auto q:interests){const auto dx=std::int64_t(p.x)-q.x,dy=std::int64_t(p.y)-q.y;if(static_cast<N>((dx<0?-dx:dx)+(dy<0?-dy:dy))<=N(radius)+days)return true;}return false;};
    std::vector<Cohort> retained;
    for(auto& c:groups_)if(near(position(c))){for(const auto& a:c.materialize())base_.spawn(a);}else retained.push_back(std::move(c));
    groups_=std::move(retained);
    using Key=decltype(key(Cohort{}));
    std::map<Key,std::vector<fauna::Handle>> bins;
    for(auto h:base_.population().handles()){auto a=base_.population().get(h);auto p=fauna::tile_at(a.position);if(!near({p.x,p.y}))bins[{p.y,p.x,a.species,a.female,a.age}].push_back(h);}
    for(const auto& e:bins)if(e.second.size()>=minimum){
        for(auto h:e.second){groups_.push_back(Cohort::aggregate({base_.population().get(h)}));base_.animals_.erase(h);base_.states_.erase(h);}
    }
    combine(groups_);expiry_=groups_.empty()?0:land().day()+days;validate();
}
CohortAudit CohortWorld::focus_checked(const std::vector<Coord>& interests,unsigned radius,unsigned minimum,unsigned days,unsigned tolerance,unsigned workers){
    require(!interests.empty()&&interests.size()<=64&&minimum>=2&&minimum<=fauna::population_limit&&days&&days<=30&&tolerance<=2000&&workers&&workers<=64&&land().day()<=std::numeric_limits<N>::max()-days,"invalid hybrid focus");
    auto candidate=load(save());auto before=totals();candidate.focus(interests,radius,minimum,days);auto after=candidate.totals();
    require(before.water==after.water&&before.carbon==after.carbon&&before.nitrogen==after.nitrogen&&count()==candidate.count(),"hybrid conversion imbalance");
    auto result=compare(expand(),load(candidate.save()),days,tolerance,workers);
    if(result.accepted())*this=std::move(candidate);else{auto fallback=load(save());fallback.promote_all();*this=std::move(fallback);}
    return result;
}
landscape::Totals CohortWorld::totals()const noexcept{auto t=base_.totals();for(const auto& c:groups_){t.carbon+=c.carbon;t.nitrogen+=c.nitrogen;}return t;}
void CohortWorld::validate()const{require(compatible(base_),"invalid coarse base");validate_groups(base_,groups_,expiry_);}
void CohortWorld::validate_groups(const ecosystem::Ecosystem& base,const std::vector<Cohort>& groups,std::uint64_t expiry){
    require(groups.size()<=fauna::population_limit&&(!expiry||(!groups.empty()&&expiry>base.land().day()&&expiry-base.land().day()<=30)),"invalid coarse base");
    N total=base.population().size();
    for(std::size_t i=0;i<groups.size();++i){const auto& c=groups[i];require(c.count&&c.count<=base.population().capacity()-total,"cohort capacity");total+=c.count;
        const auto s=base.species_.find(c.species);require(s!=base.species_.end()&&base.land().cells().count(position(c))&&c.age_sum%c.count==0&&age(c)<s->second.lifespan&&c.age_band==age(c)/30&&c.carbon>=c.count&&c.carbon<=c.count*s->second.body_capacity&&c.nitrogen<=c.count*limit&&c.energy<=c.count*limit,"invalid cohort stock");
        for(auto pair:c.alleles)for(auto a:pair)require(a>=500*c.count&&a<=1500*c.count,"invalid cohort genome");
        require(!i||key(groups[i-1])<key(c),"noncanonical cohort order");
    }
}
ecosystem::Ecosystem CohortWorld::expand()const{validate();auto w=ecosystem::Ecosystem::load(base_.save());for(const auto& c:groups_)for(const auto& a:c.materialize())w.spawn(a);return w;}
std::vector<Cohort> CohortWorld::advance_groups(ecosystem::Ecosystem& base,std::vector<Cohort> groups,ecosystem::Flux& f){
    auto cells=base.land_.cells();
    for(auto& c:groups){const auto& s=base.species_.at(c.species);auto p=position(c),best=p;auto score=[&](Coord q){const auto& v=cells.at(q);auto b=base.barriers_.find(q);return static_cast<std::int64_t>(std::min<N>(food(v,base.land_,s),10000)+std::min<N>(v.surface,10000)/2)+(q==p?10:0)-(v.fire?INT64_C(4000000000000):0)-(b==base.barriers_.end()?0:b->second);};auto value=score(p);
        for(auto q:neighbors(p)){auto it=cells.find(q);auto b=base.barriers_.find(q);if(it==cells.end()||it->second.fire||(b!=base.barriers_.end()&&b->second==1000))continue;auto v=score(q);if(v>value){best=q;value=v;}}
        c.tile={best.x,best.y};}
    combine(groups);
    std::vector<Cohort> next;
    for(auto c:groups){const auto& s=base.species_.at(c.species);auto& cell=cells.at(position(c));const auto years=age(c);auto appetite=demand(c,s.food,2,years<s.maturity?s.juvenile_food:1000),thirst=demand(c,s.thirst,3);
        N eaten=0,nitrogen=0;for(auto& p:cell.cohorts){if(!(s.browse_mask&(1u<<base.land_.species().at(p.species).layer)))continue;auto take=std::min(appetite-eaten,p.carbon),n=ratio(p.nitrogen,take,p.carbon);p.carbon-=take;p.nitrogen-=n;eaten+=take;nitrogen+=n;if(eaten==appetite)break;}
        cell.cohorts.erase(std::remove_if(cell.cohorts.begin(),cell.cohorts.end(),[](const auto& p){return !p.carbon;}),cell.cohorts.end());
        auto gain=std::min(c.count*s.body_capacity-c.carbon,eaten*s.assimilation/1000),ng=std::min(c.count*limit-c.nitrogen,ratio(nitrogen,gain,eaten));c.carbon+=gain;c.nitrogen+=ng;c.energy=std::min(c.count*limit,c.energy+eaten);cell.litter_c+=eaten-gain;cell.litter_n+=nitrogen-ng;
        auto water=std::min(thirst,cell.surface);cell.surface-=water;f.drinking+=water;
        auto need=demand(c,s.metabolism,0,years<s.maturity?s.juvenile_metabolism:1000)+(thirst-water)+(cell.fire?(s.metabolism+1)*c.count:0);c.energy-=std::min(c.energy,need);
        auto resp=std::min(c.carbon,need),waste=ratio(c.nitrogen,resp,c.carbon);c.carbon-=resp;c.nitrogen-=waste;cell.mineral_n+=waste;f.respiration+=resp;
        auto survivors=years+1>=s.lifespan?N{0}:std::min(c.count,c.carbon);f.deaths+=c.count-survivors;
        if(!survivors){cell.litter_c+=c.carbon;cell.litter_n+=c.nitrogen;continue;}
        if(survivors<c.count){auto n=ratio(c.nitrogen,survivors,c.count);cell.litter_n+=c.nitrogen-n;c.nitrogen=n;c.energy=ratio(c.energy,survivors,c.count);for(auto& pair:c.alleles)for(auto& a:pair)a=ratio(a,survivors,c.count);c.count=survivors;}
        c.age_sum=(years+1)*c.count;c.age_band=static_cast<unsigned>((years+1)/30);next.push_back(std::move(c));
    }
    std::vector<std::pair<Coord,landscape::Cell>> replacements;for(auto& e:cells)replacements.emplace_back(e.first,std::move(e.second));base.land_.replace_cells(std::move(replacements));
    combine(next);return next;
}
void CohortWorld::step(unsigned workers){
    validate();const auto before=totals();auto base=ecosystem::Ecosystem::load(base_.save());auto groups=groups_;base.step(workers);auto f=base.flux();
    auto next=advance_groups(base,std::move(groups),f);
    CohortWorld candidate(std::move(base));candidate.groups_=std::move(next);combine(candidate.groups_);candidate.expiry_=candidate.groups_.empty()?0:expiry_;if(candidate.expiry_&&candidate.land().day()>=candidate.expiry_)candidate.promote_all();candidate.validate();auto after=candidate.totals();
    require(before.carbon+f.land.assimilation+f.aquatic.carbon_in==after.carbon+f.land.respiration+f.land.combustion+f.respiration+f.aquatic.carbon_out&&before.nitrogen==after.nitrogen+f.land.nitrogen_emission+f.aquatic.nitrogen_out&&before.water+f.land.precipitation==after.water+f.land.evaporation+f.land.transpiration+f.land.overflow+f.land.fire_water+f.drinking+f.aquatic.water_out,"cohort resource budget mismatch");candidate.flux_=f;*this=std::move(candidate);
}
std::string CohortWorld::save()const{validate();auto base=base_.save();std::ostringstream out;out.imbue(std::locale::classic());for(const auto& c:groups_){out<<c.species<<' '<<c.tile.x<<' '<<c.tile.y<<' '<<c.female<<' '<<c.age_band<<' '<<c.count<<' '<<c.carbon<<' '<<c.nitrogen<<' '<<c.energy<<' '<<c.age_sum;for(auto p:c.alleles)out<<' '<<p[0]<<' '<<p[1];out<<'\n';}auto body=base+out.str();require(body.size()<=max_bytes-128,"coarse checkpoint size");std::ostringstream header;header.imbue(std::locale::classic());const unsigned version=individual_count()||expiry_?2:1;header<<"ECO-COHORT "<<version<<' '<<base.size()<<' '<<groups_.size()<<' '<<checksum(body);if(version==2)header<<' '<<expiry_;header<<'\n';return header.str()+body;}
CohortWorld CohortWorld::load(const std::string& bytes){require(bytes.size()<=max_bytes,"coarse checkpoint size");auto end=bytes.find('\n');require(end!=std::string::npos&&end<=127,"coarse header");std::istringstream header(bytes.substr(0,end));header.imbue(std::locale::classic());std::string magic;unsigned version=0;std::size_t base_size=0,count=0;N hash=0;require(bool(header>>magic>>version>>base_size>>count>>hash)&&magic=="ECO-COHORT"&&(version==1||version==2)&&base_size<=bytes.size()-end-1&&count<=fauna::population_limit,"coarse framing");N expiry=0;if(version==2)require(bool(header>>expiry),"coarse expiry");auto body=bytes.substr(end+1);require(checksum(body)==hash,"coarse checksum");CohortWorld out(ecosystem::Ecosystem::load(body.substr(0,base_size)));out.expiry_=expiry;std::istringstream in(body.substr(base_size));in.imbue(std::locale::classic());for(std::size_t i=0;i<count;++i){Cohort c;unsigned female=0;require(bool(in>>c.species>>c.tile.x>>c.tile.y>>female>>c.age_band>>c.count>>c.carbon>>c.nitrogen>>c.energy>>c.age_sum)&&female<=1,"coarse record");c.female=female!=0;for(auto& pair:c.alleles)require(bool(in>>pair[0]>>pair[1]),"coarse alleles");out.groups_.push_back(c);}out.validate();require(out.save()==bytes,"noncanonical coarse checkpoint");return out;}
}
