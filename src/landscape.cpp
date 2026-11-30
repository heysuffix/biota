#include "eco/landscape.hpp"

#include <algorithm>
#include <array>
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
#include <future>
#endif
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace eco::landscape {
namespace {

void require(bool ok, const char* message) {
    if (!ok) throw std::invalid_argument(message);
}

bool rate(unsigned n) { return n <= scale; }
Amount fraction(Amount value, unsigned part) { return value * part / scale; }
Amount cost(Amount value, unsigned part) { return (value * part + scale - 1) / scale; }
Amount ratio(Amount value, Amount numerator, Amount denominator) {
    // Callers operate on bounded stocks; the product fits in uint64_t.
    return denominator ? value * numerator / denominator : 0;
}

std::uint64_t mix(std::uint64_t x) noexcept {
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

enum Purpose : unsigned { storm=1, ignition, seed_trial=4, seed_direction, infection_trial };

void validate(const Config& c) {
    require(c.year_days >= 4 && c.year_days <= 10000, "invalid year length");
    require(c.mean_temperature >= -800 && c.mean_temperature <= 800 &&
            c.seasonal_amplitude >= 0 && c.seasonal_amplitude <= 800, "invalid temperature");
    require(c.rain <= 1'000'000 && c.evaporation <= 1'000'000 && rate(c.ignition) && rate(c.spread), "invalid forcing");
}
void validate(const Species& s) {
    require(s.id && s.layer < 4 && s.capacity && s.capacity <= stock_limit && s.growth <= 1'000'000,
            "invalid species capacity");
    for (auto r : {s.opacity,s.shade_tolerance,s.water_cost,s.nitrogen_cost,s.seasonal,s.senescence,
                   s.seed_rate,s.dispersal,s.seed_decay,s.flammability,s.susceptibility,s.recovery})
        require(rate(r), "invalid species rate");
    require(s.min_temperature >= -4000 && s.max_temperature <= 4000 && s.min_temperature < s.max_temperature,
            "invalid species temperature");
    require(s.lifespan && s.maturity < s.lifespan && s.establishment && s.establishment <= s.capacity,
            "invalid lifecycle");
    require(s.pioneer_affinity>=-1000&&s.pioneer_affinity<=1000&&s.acclimation_limit<=400&&s.acclimation_rate<=1000,"invalid adaptation traits");
}

Totals total(const Cell& c) noexcept {
    Totals t{c.surface+c.groundwater+c.snow,c.litter_c,c.mineral_n+c.litter_n};
    for (const auto& p:c.cohorts) { t.carbon+=p.carbon; t.nitrogen+=p.nitrogen; }
    for (const auto& p:c.seeds) { t.carbon+=p.carbon; t.nitrogen+=p.nitrogen; }
    return t;
}
void add(Totals& a, Totals b) noexcept { a.water+=b.water; a.carbon+=b.carbon; a.nitrogen+=b.nitrogen; }
void add(Flux& a, const Flux& b) noexcept {
    a.precipitation+=b.precipitation; a.evaporation+=b.evaporation; a.transpiration+=b.transpiration;
    a.overflow+=b.overflow; a.fire_water+=b.fire_water; a.assimilation+=b.assimilation;
    a.respiration+=b.respiration; a.combustion+=b.combustion; a.nitrogen_emission+=b.nitrogen_emission;
}

int season(const Config& c, std::uint64_t day) {
    const auto phase=static_cast<int>((day % c.year_days)*4000/c.year_days);
    return phase<1000?phase:phase<3000?2000-phase:phase-4000;
}
int temperature(const Config& c, const Cell& cell, std::uint64_t day, Weather forcing = {}) {
    return c.mean_temperature+c.seasonal_amplitude*season(c,day)/1000+cell.temperature_offset-cell.elevation/15+forcing.temperature_offset;
}

constexpr std::size_t absent=std::numeric_limits<std::size_t>::max();
using Neighbors=std::array<std::size_t,4>;

Neighbors neighbors(const std::map<Coord,std::size_t>& index, Coord p) {
    Neighbors result{absent,absent,absent,absent};
    constexpr std::array<int,4> dx{0,-1,1,0},dy{-1,0,0,1};
    for (unsigned i=0;i<4;++i) {
        const auto x=static_cast<std::int64_t>(p.x)+dx[i], y=static_cast<std::int64_t>(p.y)+dy[i];
        if (x<std::numeric_limits<std::int32_t>::min() || x>std::numeric_limits<std::int32_t>::max() ||
            y<std::numeric_limits<std::int32_t>::min() || y>std::numeric_limits<std::int32_t>::max()) continue;
        auto it=index.find({static_cast<std::int32_t>(x),static_cast<std::int32_t>(y)});
        if (it!=index.end()) result[i]=it->second;
    }
    return result;
}

template<class T> auto find_species(std::vector<T>& v, SpeciesId id) {
    return std::lower_bound(v.begin(),v.end(),id,[](const T& p,SpeciesId s){return p.species<s;});
}
template<class T> auto find_species(const std::vector<T>& v, SpeciesId id) {
    return std::lower_bound(v.begin(),v.end(),id,[](const T& p,SpeciesId s){return p.species<s;});
}
void deposit_seed(Cell& c, SeedBank seed) {
    if (!seed.carbon) { c.litter_n+=seed.nitrogen; return; }
    auto it=find_species(c.seeds,seed.species);
    if (it==c.seeds.end() || it->species!=seed.species) c.seeds.insert(it,seed);
    else { it->carbon+=seed.carbon; it->nitrogen+=seed.nitrogen; }
}
void deposit_cohort(Cell& c, Cohort p, const Species& s) {
    auto it=find_species(c.cohorts,p.species);
    if (it==c.cohorts.end() || it->species!=p.species) {
        require(c.cohorts.size()<cohort_limit && p.carbon && p.carbon<=s.capacity,"cohort capacity");
        c.cohorts.insert(it,p);
    } else {
        require(p.carbon<=s.capacity-it->carbon,"species biomass capacity");
        it->carbon+=p.carbon; it->nitrogen+=p.nitrogen;
    }
}
void to_litter(Cell& c, Cohort& p, Amount carbon) {
    const Amount nitrogen=ratio(p.nitrogen,carbon,p.carbon);
    p.carbon-=carbon; p.nitrogen-=nitrogen;
    c.litter_c+=carbon; c.litter_n+=nitrogen;
}
void clear_empty(Cell& c) {
    for (auto& p:c.cohorts) if (!p.carbon) { c.litter_n+=p.nitrogen; p.nitrogen=0; }
    for (auto& p:c.seeds) if (!p.carbon) { c.litter_n+=p.nitrogen; p.nitrogen=0; }
    c.cohorts.erase(std::remove_if(c.cohorts.begin(),c.cohorts.end(),[](const auto& p){return !p.carbon;}),c.cohorts.end());
    c.seeds.erase(std::remove_if(c.seeds.begin(),c.seeds.end(),[](const auto& p){return !p.carbon;}),c.seeds.end());
}

// Largest remainder allocation, with species order as the deterministic tie break.
std::vector<Amount> allocate(const std::vector<Amount>& demand, Amount available) {
    Amount sum=0; for (auto d:demand) sum+=d;
    if (sum<=available) return demand;
    std::vector<Amount> result(demand.size());
    std::vector<std::pair<Amount,std::size_t>> remainders;
    Amount used=0;
    for (std::size_t i=0;i<demand.size();++i) {
        const auto product=demand[i]*available;
        result[i]=product/sum; used+=result[i];
        remainders.emplace_back(product%sum,i);
    }
    std::sort(remainders.begin(),remainders.end(),[](auto a,auto b){return a.first>b.first || (a.first==b.first && a.second<b.second);});
    for (std::size_t i=0;used<available;++i,++used) ++result[remainders[i].second];
    return result;
}

template<class F> void parallel(std::size_t n,unsigned workers,F&& fn) {
    if (!n) return;
    // The browser worker build is single-threaded, but uses the same ordered kernels.
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    (void)workers;
    for (std::size_t i=0;i<n;++i) fn(i);
#else
    workers=static_cast<unsigned>(std::min<std::size_t>(workers,n));
    if (workers==1) { for (std::size_t i=0;i<n;++i) fn(i); return; }
    std::vector<std::future<void>> jobs;
    for (unsigned w=0;w<workers;++w) {
        const auto begin=n*w/workers,end=n*(w+1)/workers;
        jobs.push_back(std::async(std::launch::async,[&,begin,end]{for (auto i=begin;i<end;++i) fn(i);}));
    }
    for (auto& job:jobs) job.get();
#endif
}

struct Transfer { std::size_t surface_to=absent,ground_to=absent; Amount surface=0,ground=0,nitrogen=0; };
struct SeedMove { std::size_t to; SeedBank seed; };

void cap_water(Cell& c, Flux& f) {
    if (c.groundwater>c.groundwater_capacity) {
        c.surface+=c.groundwater-c.groundwater_capacity; c.groundwater=c.groundwater_capacity;
    }
    if (c.surface>c.surface_capacity) { f.overflow+=c.surface-c.surface_capacity; c.surface=c.surface_capacity; }
    if (c.snow>stock_limit) { f.overflow+=c.snow-stock_limit; c.snow=stock_limit; }
}

Amount precipitation(const Config& config,const Cell& c,Coord pos,std::uint64_t day,Weather forcing = {}) {
    constexpr int spacing=16;
    const auto tile=[](std::int32_t v) {
        auto q=v/spacing,r=v%spacing;
        if (r<0) { --q; r+=spacing; }
        return std::pair<int,int>{q,r};
    };
    const auto [x,dx]=tile(pos.x); const auto [y,dy]=tile(pos.y);
    const auto sample=[&](int a,int b) {
        return 500+static_cast<unsigned>(random_key(config.seed,day,{a,b},0,storm)%1001);
    };
    const auto top=sample(x,y)*(spacing-dx)+sample(x+1,y)*dx;
    const auto bottom=sample(x,y+1)*(spacing-dx)+sample(x+1,y+1)*dx;
    const auto variation=(top*(spacing-dy)+bottom*dy)/(spacing*spacing);
    const auto seasonal=static_cast<unsigned>(1000+season(config,day)/5);
    return fraction(fraction(fraction(fraction(config.rain,c.rain_factor),variation),seasonal),forcing.rain_factor);
}

void water_local(Cell& c, Flux& f, const Config& config, Coord pos, std::uint64_t day, Weather forcing) {
    const auto temp=temperature(config,c,day,forcing);
    const auto rain=precipitation(config,c,pos,day,forcing);
    f.precipitation=rain;
    if (temp<0) c.snow+=rain;
    else { const auto melt=std::min(c.snow,static_cast<Amount>(temp)*5); c.snow-=melt; c.surface+=rain+melt; }
    if (temp>0) { f.evaporation=std::min(c.surface,fraction(config.evaporation,static_cast<unsigned>(std::min(temp*5,2000)))); c.surface-=f.evaporation; }
    const auto infiltration=std::min(fraction(c.surface,c.permeability),c.groundwater_capacity-c.groundwater);
    c.surface-=infiltration; c.groundwater+=infiltration;
    const auto release=std::min(fraction(c.groundwater,10),c.surface_capacity>c.surface?c.surface_capacity-c.surface:0);
    c.groundwater-=release; c.surface+=release;
    // Keep the pool bounded for exact pairwise products; excess is external drainage.
    if (c.surface>stock_limit) { f.overflow+=c.surface-stock_limit; c.surface=stock_limit; }
    if (c.snow>stock_limit) { f.overflow+=c.snow-stock_limit; c.snow=stock_limit; }
}

void ecology(Cell& c,const Cell& old,const std::array<const Cell*,4>& adjacent,
             const std::map<SpeciesId,Species>& species,const Config& config,Coord pos,std::uint64_t day,
             Flux& flux,std::vector<SeedMove>& moves,Weather forcing) {
    const int temp=temperature(config,c,day,forcing);
    const auto wet=static_cast<unsigned>(ratio(c.surface,scale,c.surface_capacity));
    const unsigned decay=1+wet/20;
    const auto lost_c=fraction(c.litter_c,decay), mineral=fraction(c.litter_n,decay);
    c.litter_c-=lost_c; flux.respiration+=lost_c; c.litter_n-=mineral; c.mineral_n+=mineral;
    bool burning=old.fire>0;
    if (!burning && (!c.cohorts.empty() || !c.seeds.empty())) {
        unsigned nearby=0; for (auto n:adjacent) if (n && n->fire) ++nearby;
        const auto dryness=scale-wet;
        const auto chance=std::min(scale,config.ignition+nearby*config.spread/4)*dryness/scale;
        burning=random_key(config.seed,day,pos,0,ignition)%scale<chance;
        if (burning) c.fire=3;
    }
    if (burning) {
        c.last_burn=day;
        if((!old.fire||old.fire==3)&&c.fire_count<std::numeric_limits<unsigned>::max())++c.fire_count;
        for (auto& p:c.cohorts) {
            const auto& s=species.at(p.species);
            const auto carbon=fraction(p.carbon,s.flammability), nitrogen=ratio(p.nitrogen,carbon,p.carbon);
            p.carbon-=carbon; p.nitrogen-=nitrogen; flux.combustion+=carbon;
            const auto ash=fraction(nitrogen,700); c.mineral_n+=ash; flux.nitrogen_emission+=nitrogen-ash;
        }
        for (auto& p:c.seeds) {
            const auto carbon=fraction(p.carbon,500),nitrogen=ratio(p.nitrogen,carbon,p.carbon);
            p.carbon-=carbon; p.nitrogen-=nitrogen; flux.combustion+=carbon; flux.nitrogen_emission+=nitrogen;
        }
        const auto burned=fraction(c.litter_c,500); c.litter_c-=burned; flux.combustion+=burned;
        const auto ash=fraction(c.litter_n,500); c.litter_n-=ash; c.mineral_n+=ash;
        flux.fire_water=fraction(c.surface,200); c.surface-=flux.fire_water; --c.fire;
        clear_empty(c); return;
    }
    std::array<unsigned,4> cover{},light{};
    for (const auto& p:old.cohorts) {
        const auto& s=species.at(p.species);
        cover[s.layer]=std::min(scale,cover[s.layer]+static_cast<unsigned>(ratio(p.carbon,s.opacity,s.capacity)));
    }
    unsigned illumination=scale;
    for (unsigned i=4;i-- >0;) { light[i]=illumination; illumination=illumination*(scale-cover[i])/scale; }
    std::vector<Amount> potential,water_demand,nitrogen_demand;
    for (auto& p:c.cohorts) {
        const auto& s=species.at(p.species);
        if (p.age<s.lifespan) ++p.age;
        if (p.infection) p.infection-=std::min(p.infection,s.recovery);
        else if (s.susceptibility) {
            unsigned pressure=0;
            for (auto n:adjacent) if (n) {
                const auto& v=n->cohorts; const auto it=find_species(v,p.species);
                if (it!=v.end() && it->species==p.species) pressure=std::max(pressure,it->infection);
            }
            if (random_key(config.seed,day,pos,p.species,infection_trial)%scale<pressure*s.susceptibility/scale) p.infection=scale;
        }
        if(s.acclimation_limit&&s.acclimation_rate) {
            const int target=std::clamp(temp-std::clamp(temp,s.min_temperature,s.max_temperature),-static_cast<int>(s.acclimation_limit),static_cast<int>(s.acclimation_limit));
            const int delta=target-p.thermal_offset;
            if(delta){const int change=std::max(1,std::abs(delta)*static_cast<int>(s.acclimation_rate)/1000);p.thermal_offset+=(delta>0?1:-1)*std::min(change,std::abs(delta));}
        }
        const bool suitable=temp>=s.min_temperature+p.thermal_offset && temp<=s.max_temperature+p.thermal_offset;
        const unsigned loss=p.age>=s.lifespan?scale:std::min(scale,s.senescence+(suitable?0:50)+p.infection/10);
        to_litter(c,p,fraction(p.carbon,loss));
        const auto shade=s.shade_tolerance+(scale-s.shade_tolerance)*light[s.layer]/scale;
        const auto seasonal=scale-s.seasonal*static_cast<unsigned>(1000-season(config,day))/2000;
        const auto recovery=c.last_burn&&day-c.last_burn<config.year_days?scale-static_cast<unsigned>((day-c.last_burn)*scale/config.year_days):0;
        const auto succession=static_cast<unsigned>(1000+s.pioneer_affinity*static_cast<int>(recovery)/1000);
        const auto gain=suitable && p.carbon && p.age<s.lifespan?std::min(s.capacity-p.carbon,
            fraction(fraction(fraction(fraction(s.growth,shade),seasonal),scale-p.infection),succession)):0;
        potential.push_back(gain); water_demand.push_back(cost(gain,s.water_cost)); nitrogen_demand.push_back(cost(gain,s.nitrogen_cost));
    }
    const auto water=allocate(water_demand,c.surface), nitrogen=allocate(nitrogen_demand,c.mineral_n);
    for (std::size_t i=0;i<c.cohorts.size();++i) {
        auto& p=c.cohorts[i]; const auto& s=species.at(p.species);
        auto gain=potential[i];
        if (s.water_cost) gain=std::min(gain,water[i]*scale/s.water_cost);
        if (s.nitrogen_cost) gain=std::min(gain,nitrogen[i]*scale/s.nitrogen_cost);
        const auto uptake=cost(gain,s.nitrogen_cost),transpiration=cost(gain,s.water_cost);
        c.surface-=transpiration; c.mineral_n-=uptake; p.nitrogen+=uptake; p.carbon+=gain;
        flux.assimilation+=gain; flux.transpiration+=transpiration;
        if (p.age>=s.maturity && p.carbon>s.establishment && s.seed_rate &&
            random_key(config.seed,day,pos,p.species,seed_trial)%scale<s.dispersal) {
            const auto carbon=std::min(fraction(p.carbon,s.seed_rate),p.carbon-1);
            const auto n=ratio(p.nitrogen,carbon,p.carbon);
            p.carbon-=carbon; p.nitrogen-=n;
            auto direction=static_cast<std::size_t>(random_key(config.seed,day,pos,p.species,seed_direction)%5);
            if(forcing.wind_x||forcing.wind_y) {
                const std::array<unsigned,5> weights{static_cast<unsigned>(1000-forcing.wind_y),static_cast<unsigned>(1000-forcing.wind_x),static_cast<unsigned>(1000+forcing.wind_x),static_cast<unsigned>(1000+forcing.wind_y),1000};
                auto draw=random_key(config.seed,day,pos,p.species,seed_direction)%5000;
                direction=0;while(direction<4&&draw>=weights[direction]){draw-=weights[direction];++direction;}
            }
            if (carbon) moves.push_back({direction,{p.species,carbon,n}});
        }
    }
    clear_empty(c);
    for (auto& p:c.seeds) {
        const auto& s=species.at(p.species);
        const auto carbon=s.seed_decay?std::min(p.carbon,std::max<Amount>(1,fraction(p.carbon,s.seed_decay))):0;
        const auto nitrogen=ratio(p.nitrogen,carbon,p.carbon);
        p.carbon-=carbon; p.nitrogen-=nitrogen; c.litter_c+=carbon; c.litter_n+=nitrogen;
        const auto it=find_species(c.cohorts,p.species);
        const bool present=it!=c.cohorts.end() && it->species==p.species;
        if (!present && c.cohorts.size()<cohort_limit && p.carbon>=s.establishment &&
            temp>=s.min_temperature && temp<=s.max_temperature && c.surface>=cost(s.establishment,s.water_cost) &&
            light[s.layer]+s.shade_tolerance>=100) {
            const auto n=ratio(p.nitrogen,s.establishment,p.carbon);
            if (n<cost(s.establishment,s.nitrogen_cost)) continue;
            p.carbon-=s.establishment; p.nitrogen-=n;
            deposit_cohort(c,{p.species,s.establishment,n,0,0},s);
        }
    }
    clear_empty(c);
}

} // namespace

std::uint64_t random_key(std::uint64_t seed,std::uint64_t tick,Coord p,SpeciesId species,unsigned purpose) noexcept {
    const auto coordinates=(static_cast<std::uint64_t>(static_cast<std::uint32_t>(p.x))<<32)|static_cast<std::uint32_t>(p.y);
    const auto stream=(static_cast<std::uint64_t>(species)<<32)|purpose;
    return mix(mix(mix(mix(seed)^tick)^coordinates)^stream);
}

Landscape::Landscape(Config config):Landscape(config,0) {}
Landscape::Landscape(Config config,std::uint64_t initial_day):Landscape(config,initial_day,cell_limit) {}
Landscape::Landscape(Config config,std::uint64_t initial_day,std::size_t capacity):config_(config),day_(initial_day),capacity_(capacity) {
    validate(config_);require(capacity&&capacity<=extended_cell_limit,"landscape capacity limit");
}
const Cell& Landscape::cell(Coord position) const { return cells_.at(position); }
Totals Landscape::totals() const noexcept { Totals t; for (const auto& entry:cells_) add(t,total(entry.second)); return t; }
int Landscape::temperature(Coord position) const { return landscape::temperature(config_,cell(position),day_,weather(position,day_)); }
Amount Landscape::precipitation(Coord position,std::uint64_t day) const { return landscape::precipitation(config_,cell(position),position,day,weather(position,day)); }
void Landscape::schedule_weather(WeatherRegion r) {
    require(r.id&&weather_.size()<1024&&r.first_day<=r.last_day&&r.min.x<=r.max.x&&r.min.y<=r.max.y&&r.forcing.rain_factor<=4000&&r.forcing.temperature_offset>=-800&&r.forcing.temperature_offset<=800&&r.forcing.wind_x>=-1000&&r.forcing.wind_x<=1000&&r.forcing.wind_y>=-1000&&r.forcing.wind_y<=1000,"invalid weather region");
    const auto span=r.last_day-r.first_day;
    auto fits=[&](int velocity,int low,int high){
        if(velocity<-16000||velocity>16000)return false;
        if(!velocity)return true;
        const auto room=velocity>0?std::int64_t(INT32_MAX)-high:std::int64_t(low)-INT32_MIN;
        const auto speed=static_cast<unsigned>(velocity>0?velocity:-velocity);
        return span<=(static_cast<std::uint64_t>(room)*1000+999)/speed;
    };
    require(fits(r.drift_x,r.min.x,r.max.x)&&fits(r.drift_y,r.min.y,r.max.y),"weather drift exceeds coordinate range");
    require(weather_.emplace(r.id,r).second,"duplicate weather region");
}
Weather Landscape::weather(Coord p,std::uint64_t day) const noexcept {
    Weather result;
    for(const auto& e:weather_) {
        const auto& r=e.second;if(day<r.first_day||day>r.last_day)continue;
        const auto elapsed=day-r.first_day;
        auto offset=[&](int velocity){return velocity?static_cast<std::int64_t>(elapsed)*velocity/1000:std::int64_t{0};};
        const auto x=std::int64_t(p.x)-offset(r.drift_x),y=std::int64_t(p.y)-offset(r.drift_y);
        if(x<r.min.x||x>r.max.x||y<r.min.y||y>r.max.y)continue;
        result.rain_factor=std::min(4000u,result.rain_factor*r.forcing.rain_factor/1000);
        result.temperature_offset=std::clamp(result.temperature_offset+r.forcing.temperature_offset,-800,800);
        result.wind_x=std::clamp(result.wind_x+r.forcing.wind_x,-1000,1000);result.wind_y=std::clamp(result.wind_y+r.forcing.wind_y,-1000,1000);
    }
    return result;
}
void Landscape::register_species(Species s) {
    validate(s); require(species_.size()<species_limit,"species limit");
    require(species_.emplace(s.id,s).second,"duplicate species");
}
void Landscape::validate_cell(const Cell& c) const {
    require(c.elevation>=-1000 && c.elevation<=10000 && c.temperature_offset>=-800 && c.temperature_offset<=800 &&
            c.rain_factor<=2000 && rate(c.permeability),"invalid terrain");
    require(c.surface_capacity && c.surface_capacity<=stock_limit && c.groundwater_capacity<=stock_limit &&
            c.surface<=c.surface_capacity && c.groundwater<=c.groundwater_capacity && c.snow<=stock_limit && c.fire<=3,
            "invalid water or fire stock");
    require((c.last_burn==0)==(c.fire_count==0),"invalid disturbance history");
    require(c.mineral_n<=stock_limit && c.litter_c<=stock_limit && c.litter_n<=stock_limit &&
            c.cohorts.size()<=cohort_limit && c.seeds.size()<=species_limit,"cell capacity");
    SpeciesId last=0;
    for (const auto& p:c.cohorts) {
        const auto it=species_.find(p.species);
        require(p.species>last && it!=species_.end(),"invalid cohort species order"); last=p.species;
        require(p.carbon && p.carbon<=it->second.capacity && p.nitrogen<=stock_limit && p.age<=it->second.lifespan && rate(p.infection)&&p.thermal_offset>=-static_cast<int>(it->second.acclimation_limit)&&p.thermal_offset<=static_cast<int>(it->second.acclimation_limit),"invalid cohort");
    }
    last=0;
    for (const auto& p:c.seeds) {
        require(p.species>last && species_.count(p.species),"invalid seed species order"); last=p.species;
        require(p.carbon && p.carbon<=stock_limit && p.nitrogen<=stock_limit,"invalid seed bank");
    }
    const auto t=total(c); require(t.carbon<=stock_limit && t.nitrogen<=stock_limit,"cell element limit");
}
void Landscape::insert(Coord position,Cell c) {
    validate_cell(c); require(c.last_burn<=day_,"future disturbance history"); require(cells_.size()<capacity_,"cell limit");
    require(cells_.emplace(position,std::move(c)).second,"duplicate cell");
}
void Landscape::apply(const std::vector<Command>& commands) {
    require(commands.size()<=capacity_,"command limit");
    // Copy touched cells only, and publish after all validations succeed.
    std::map<Coord,Cell> staged;
    for (const auto& command:commands) {
        auto found=staged.find(command.position);
        if (found==staged.end()) found=staged.emplace(command.position,cell(command.position)).first;
        auto& c=found->second;
        require(command.carbon<=stock_limit && command.nitrogen<=stock_limit,"command amount limit");
        using K=Command::Kind;
        switch(command.kind) {
        case K::water: require(command.carbon<=c.surface_capacity-c.surface,"water capacity"); c.surface+=command.carbon; break;
        case K::nutrients: c.mineral_n+=command.carbon; break;
        case K::plant: require(command.carbon>0,"empty plant"); deposit_cohort(c,{command.species,command.carbon,command.nitrogen},species_.at(command.species)); break;
        case K::seed: require(command.carbon>0,"empty seed"); species_.at(command.species); deposit_seed(c,{command.species,command.carbon,command.nitrogen}); break;
        case K::harvest: { auto it=find_species(c.cohorts,command.species); require(it!=c.cohorts.end() && it->species==command.species && command.carbon<=it->carbon,"invalid harvest");
            const auto n=ratio(it->nitrogen,command.carbon,it->carbon); it->carbon-=command.carbon; it->nitrogen-=n; clear_empty(c); break; }
        case K::ignite: c.fire=3; break;
        case K::extinguish: c.fire=0; break;
        case K::inoculate: { auto it=find_species(c.cohorts,command.species); require(it!=c.cohorts.end() && it->species==command.species && command.carbon<=scale,"invalid infection"); it->infection=static_cast<unsigned>(command.carbon); break; }
        default: throw std::invalid_argument("invalid command kind");
        }
        validate_cell(c);
    }
    for (auto& entry:staged) std::swap(cells_.at(entry.first),entry.second);
}

void Landscape::replace_cells(std::vector<std::pair<Coord,Cell>> cells) {
    require(cells.size()<=capacity_,"replacement limit");
    std::sort(cells.begin(),cells.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    for(std::size_t i=0;i<cells.size();++i) {
        require(cells_.count(cells[i].first) && (!i || !(cells[i-1].first==cells[i].first)),"invalid replacement coordinate");
        validate_cell(cells[i].second);require(cells[i].second.last_burn<=day_,"future disturbance history");
    }
    for(auto& entry:cells) std::swap(cells_.at(entry.first),entry.second);
}

void Landscape::step(unsigned workers) {
    require(workers && workers<=64,"worker limit");
    require(day_!=std::numeric_limits<std::uint64_t>::max(),"tick limit");
    const auto tick=day_+1;
    const auto before=totals();
    std::vector<Coord> positions;
    std::vector<Cell> previous;
    std::map<Coord,std::size_t> index;
    for (const auto& entry:cells_) { index.emplace(entry.first,positions.size()); positions.push_back(entry.first); previous.push_back(entry.second); }
    const auto n=positions.size();
    std::vector<Neighbors> adjacent; adjacent.reserve(n);
    for (auto p:positions) adjacent.push_back(neighbors(index,p));
    auto next=previous;
    std::vector<Flux> flux(n);
    std::vector<Weather> forcing;forcing.reserve(n);for(auto p:positions)forcing.push_back(weather(p,tick));
    parallel(n,workers,[&](std::size_t i){water_local(next[i],flux[i],config_,positions[i],tick,forcing[i]);});
    std::vector<Transfer> transfers(n);
    parallel(n,workers,[&](std::size_t i){
        const auto& c=next[i]; auto& t=transfers[i];
        auto lowest=i, dry=i;
        for (auto j:adjacent[i]) if (j!=absent) {
            if (next[j].elevation<next[lowest].elevation) lowest=j;
            if (next[j].groundwater<next[dry].groundwater) dry=j;
        }
        if (lowest!=i) { t.surface_to=lowest; t.surface=std::max(fraction(c.surface,125),c.surface>c.surface_capacity?c.surface-c.surface_capacity:0); t.nitrogen=ratio(c.mineral_n,t.surface,c.surface); }
        if (dry!=i) { t.ground_to=dry; t.ground=(c.groundwater-next[dry].groundwater)/8; }
    });
    for (std::size_t i=0;i<n;++i) {
        const auto& t=transfers[i]; auto& c=next[i];
        if (t.surface_to!=absent) { c.surface-=t.surface; c.mineral_n-=t.nitrogen; next[t.surface_to].surface+=t.surface; next[t.surface_to].mineral_n+=t.nitrogen; }
        if (t.ground_to!=absent) { c.groundwater-=t.ground; next[t.ground_to].groundwater+=t.ground; }
    }
    std::vector<std::vector<SeedMove>> moves(n);
    parallel(n,workers,[&](std::size_t i){
        cap_water(next[i],flux[i]);
        // Check transferred mineral stock before any bounded multiplication.
        require(next[i].mineral_n<=stock_limit,"transferred nitrogen limit");
        std::array<const Cell*,4> halo{};
        for(unsigned j=0;j<4;++j)if(adjacent[i][j]!=absent)halo[j]=&previous[adjacent[i][j]];
        ecology(next[i],previous[i],halo,species_,config_,positions[i],tick,flux[i],moves[i],forcing[i]);
    });
    for(std::size_t i=0;i<n;++i) for(const auto& move:moves[i]) {
        const auto dest=move.to<4?adjacent[i][move.to]:absent;
        deposit_seed(next[dest==absent?i:dest],move.seed);
    }
    Totals after; Flux ledger;
    for (std::size_t i=0;i<n;++i) { validate_cell(next[i]); add(after,total(next[i])); add(ledger,flux[i]); }
    if (before.water+ledger.precipitation!=after.water+ledger.evaporation+ledger.transpiration+ledger.overflow+ledger.fire_water ||
        before.carbon+ledger.assimilation!=after.carbon+ledger.respiration+ledger.combustion ||
        before.nitrogen!=after.nitrogen+ledger.nitrogen_emission) throw std::logic_error("landscape resource imbalance");
    for (std::size_t i=0;i<n;++i) std::swap(cells_.at(positions[i]),next[i]);
    day_=tick; flux_=ledger;
}

Flux Landscape::advance_partitions(std::vector<std::map<Coord,Cell>>& partitions,unsigned workers,std::size_t core) const {
    require(workers && workers<=64 && day_!=std::numeric_limits<std::uint64_t>::max(),"partition step bounds");
    const bool window=core<partitions.size();
    struct Entry {
        bool selected=false, active=false;
        Coord position;
        const Cell* old;
        Cell next;
        Flux flux;
        Weather forcing;
        std::array<Entry*,4> neighbors{};
        Entry* runoff=nullptr;
        Entry* aquifer=nullptr;
        Amount water=0,nitrogen=0,ground=0;
        std::vector<SeedMove> seeds;
        Entry(Coord p,const Cell& c,Weather w):position(p),old(&c),next(c),forcing(w){}
    };
    const auto tick=day_+1;
    std::vector<std::vector<Entry>> batches(partitions.size());
    std::map<Coord,Entry*> index;
    Totals before;
    for(std::size_t i=0;i<partitions.size();++i) {
        auto& batch=batches[i];batch.reserve(partitions[i].size());
        for(const auto& e:partitions[i]) {
            validate_cell(e.second);require(e.second.last_burn<=day_,"future disturbance history");
            batch.emplace_back(e.first,e.second,weather(e.first,tick));
            require(index.emplace(e.first,&batch.back()).second,"duplicate partition cell");
            batch.back().selected=!window||i==core;
            if(batch.back().selected)add(before,total(e.second));
        }
    }
    constexpr std::array<int,4> dx{0,-1,1,0},dy{-1,0,0,1};
    for(const auto& item:index)for(unsigned j=0;j<4;++j) {
        auto x=std::int64_t(item.first.x)+dx[j],y=std::int64_t(item.first.y)+dy[j];
        if(x<INT32_MIN||x>INT32_MAX||y<INT32_MIN||y>INT32_MAX)continue;
        auto neighbor=index.find({static_cast<int>(x),static_cast<int>(y)});
        if(neighbor!=index.end())item.second->neighbors[j]=neighbor->second;
    }
    for(const auto& item:index){auto& e=*item.second;e.active=e.selected;
        for(auto* n:e.neighbors)if(n&&n->selected)e.active=true;}
    auto run=[&](auto fn){parallel(batches.size(),workers,[&](std::size_t i){for(auto& e:batches[i])fn(e);});};
    run([&](Entry& e){water_local(e.next,e.flux,config_,e.position,tick,e.forcing);});
    // Every partition reads the same immutable post-forcing boundary state.
    run([](Entry& e){
        auto* low=&e;auto* dry=&e;
        for(auto* n:e.neighbors)if(n){if(n->next.elevation<low->next.elevation)low=n;if(n->next.groundwater<dry->next.groundwater)dry=n;}
        const auto& c=e.next;
        if(low!=&e){e.runoff=low;e.water=std::max(fraction(c.surface,125),c.surface>c.surface_capacity?c.surface-c.surface_capacity:0);e.nitrogen=ratio(c.mineral_n,e.water,c.surface);}
        if(dry!=&e){e.aquifer=dry;e.ground=(c.groundwater-dry->next.groundwater)/8;}
    });
    // Reconcile boundary and interior transfers in canonical source order.
    for(const auto& item:index){auto& e=*item.second;
        if(e.runoff){e.next.surface-=e.water;e.next.mineral_n-=e.nitrogen;e.runoff->next.surface+=e.water;e.runoff->next.mineral_n+=e.nitrogen;}
        if(e.aquifer){e.next.groundwater-=e.ground;e.aquifer->next.groundwater+=e.ground;}
    }
    run([&](Entry& e){
        if(!e.active)return;
        cap_water(e.next,e.flux);require(e.next.mineral_n<=stock_limit,"transferred nitrogen limit");
        std::array<const Cell*,4> halo{};for(unsigned i=0;i<4;++i)if(e.neighbors[i])halo[i]=e.neighbors[i]->old;
        ecology(e.next,*e.old,halo,species_,config_,e.position,tick,e.flux,e.seeds,e.forcing);
    });
    for(const auto& item:index){auto& e=*item.second;for(const auto& move:e.seeds){auto* dst=move.to<4?e.neighbors[move.to]:nullptr;auto* target=dst?dst:&e;if(target->selected)deposit_seed(target->next,move.seed);}}
    Totals after;Flux ledger;
    for(const auto& item:index){const auto& e=*item.second;if(e.selected){validate_cell(e.next);add(after,total(e.next));add(ledger,e.flux);}}
    if(!window&&(before.water+ledger.precipitation!=after.water+ledger.evaporation+ledger.transpiration+ledger.overflow+ledger.fire_water ||
       before.carbon+ledger.assimilation!=after.carbon+ledger.respiration+ledger.combustion ||
       before.nitrogen!=after.nitrogen+ledger.nitrogen_emission))throw std::logic_error("partition resource imbalance");
    for(std::size_t i=0;i<partitions.size();++i)for(auto& e:batches[i])if(e.selected)std::swap(partitions[i].at(e.position),e.next);
    return ledger;
}

std::string Landscape::save() const {
    std::ostringstream out; out.imbue(std::locale::classic());
    const auto& c=config_;
    bool extended=false;
    for(const auto& e:species_){const auto& s=e.second;extended=extended||s.pioneer_affinity||s.acclimation_limit||s.acclimation_rate;}
    for(const auto& e:cells_){extended=extended||e.second.last_burn||e.second.fire_count;for(const auto& p:e.second.cohorts)extended=extended||p.thermal_offset;}
    bool drifting=false;for(const auto& e:weather_)drifting=drifting||e.second.drift_x||e.second.drift_y;
    const unsigned version=drifting?4:extended?3:weather_.empty()?1:2;
    out<<"ECO-LAND "<<version<<'\n'<<day_<<' '<<c.seed<<' '<<c.year_days<<' '<<c.mean_temperature<<' '<<c.seasonal_amplitude<<' '
       <<c.rain<<' '<<c.evaporation<<' '<<c.ignition<<' '<<c.spread<<'\n';
    if(version>=2){out<<weather_.size()<<'\n';for(const auto& e:weather_){const auto& r=e.second;out<<r.id<<' '<<r.min.x<<' '<<r.min.y<<' '<<r.max.x<<' '<<r.max.y<<' '<<r.first_day<<' '<<r.last_day<<' '<<r.forcing.rain_factor<<' '<<r.forcing.temperature_offset<<' '<<r.forcing.wind_x<<' '<<r.forcing.wind_y;if(version>=4)out<<' '<<r.drift_x<<' '<<r.drift_y;out<<'\n';}}
    out<<species_.size()<<'\n';
    for (const auto& entry:species_) { const auto& s=entry.second;
        out<<s.id<<' '<<s.layer<<' '<<s.capacity<<' '<<s.growth<<' '<<s.opacity<<' '<<s.shade_tolerance<<' '
           <<s.water_cost<<' '<<s.nitrogen_cost<<' '<<s.min_temperature<<' '<<s.max_temperature<<' '<<s.seasonal<<' '
           <<s.senescence<<' '<<s.maturity<<' '<<s.lifespan<<' '<<s.seed_rate<<' '<<s.dispersal<<' '<<s.seed_decay<<' '
           <<s.establishment<<' '<<s.flammability<<' '<<s.susceptibility<<' '<<s.recovery;
        if(version>=3)out<<' '<<s.pioneer_affinity<<' '<<s.acclimation_limit<<' '<<s.acclimation_rate;
        out<<'\n'; }
    out<<cells_.size()<<'\n';
    for (const auto& entry:cells_) { const auto& p=entry.first; const auto& v=entry.second;
        out<<p.x<<' '<<p.y<<' '<<v.elevation<<' '<<v.temperature_offset<<' '<<v.rain_factor<<' '<<v.permeability<<' '
           <<v.surface_capacity<<' '<<v.groundwater_capacity<<' '<<v.surface<<' '<<v.groundwater<<' '<<v.snow<<' '
           <<v.mineral_n<<' '<<v.litter_c<<' '<<v.litter_n<<' '<<v.fire<<' '<<v.cohorts.size()<<' '<<v.seeds.size();
        if(version>=3)out<<' '<<v.last_burn<<' '<<v.fire_count;
        out<<'\n';
        for (const auto& a:v.cohorts){out<<a.species<<' '<<a.carbon<<' '<<a.nitrogen<<' '<<a.age<<' '<<a.infection;if(version>=3)out<<' '<<a.thermal_offset;out<<'\n';}
        for (const auto& a:v.seeds) out<<a.species<<' '<<a.carbon<<' '<<a.nitrogen<<'\n'; }
    out<<"END\n"; return out.str();
}
Landscape Landscape::load(const std::string& checkpoint) {return load(checkpoint,cell_limit);}
Landscape Landscape::load(const std::string& checkpoint,std::size_t capacity) {
    require(checkpoint.size()<=256u*1024u*1024u,"checkpoint byte limit");
    std::istringstream in(checkpoint); in.imbue(std::locale::classic());
    auto read=[&](auto&... args){require(static_cast<bool>((in>>...>>args)),"invalid checkpoint field");};
    std::string magic; unsigned version; std::uint64_t day; Config c;
    read(magic,version); require(magic=="ECO-LAND" && (version>=1&&version<=4),"checkpoint version");
    read(day,c.seed,c.year_days,c.mean_temperature,c.seasonal_amplitude,c.rain,c.evaporation,c.ignition,c.spread);
    Landscape result(c,day,capacity);
    std::size_t count;
    if(version>=2){read(count);require((version>=3||count>0)&&count<=1024,"weather region limit");for(std::size_t i=0;i<count;++i){WeatherRegion r;read(r.id,r.min.x,r.min.y,r.max.x,r.max.y,r.first_day,r.last_day,r.forcing.rain_factor,r.forcing.temperature_offset,r.forcing.wind_x,r.forcing.wind_y);if(version>=4)read(r.drift_x,r.drift_y);result.schedule_weather(r);}}
    read(count); require(count<=species_limit,"checkpoint species limit");
    for (std::size_t i=0;i<count;++i) { Species s;
        read(s.id,s.layer,s.capacity,s.growth,s.opacity,s.shade_tolerance,s.water_cost,s.nitrogen_cost,s.min_temperature,s.max_temperature,
             s.seasonal,s.senescence,s.maturity,s.lifespan,s.seed_rate,s.dispersal,s.seed_decay,s.establishment,s.flammability,s.susceptibility,s.recovery);
        if(version>=3)read(s.pioneer_affinity,s.acclimation_limit,s.acclimation_rate);
        result.register_species(s); }
    read(count); require(count<=capacity,"checkpoint cell limit");
    for (std::size_t i=0;i<count;++i) { Coord p; Cell v; std::size_t nc,ns;
        read(p.x,p.y,v.elevation,v.temperature_offset,v.rain_factor,v.permeability,v.surface_capacity,v.groundwater_capacity,
             v.surface,v.groundwater,v.snow,v.mineral_n,v.litter_c,v.litter_n,v.fire,nc,ns);
        if(version>=3)read(v.last_burn,v.fire_count);
        require(nc<=cohort_limit && ns<=species_limit,"checkpoint cell entry limit");
        v.cohorts.resize(nc); v.seeds.resize(ns);
        for (auto& a:v.cohorts){read(a.species,a.carbon,a.nitrogen,a.age,a.infection);if(version>=3)read(a.thermal_offset); }
        for (auto& a:v.seeds) read(a.species,a.carbon,a.nitrogen);
        result.insert(p,std::move(v)); }
    read(magic); require(magic=="END" && result.save()==checkpoint,"noncanonical checkpoint");
    return result;
}
std::uint64_t Landscape::digest() const {
    std::uint64_t hash=UINT64_C(14695981039346656037);
    for (unsigned char c:save()) { hash^=c; hash*=UINT64_C(1099511628211); }
    return hash;
}

} // namespace eco::landscape
