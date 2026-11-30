#pragma once
#include <eco/landscape.hpp>
#include <eco/population.hpp>
#include <eco/hydroscape.hpp>
#include <map>
#include <optional>
#include <set>

namespace eco::aquatic { class PagedHydroscape; }
namespace eco::scaling { class CohortWorld; }
namespace eco::streaming { class CoupledAtlas; }

namespace eco::ecosystem {
using landscape::Amount;
using landscape::Coord;
using fauna::Handle;
struct Species {
    std::uint32_t id=0;
    Amount food=20, metabolism=5, thirst=5, body_capacity=1000, offspring=40;
    unsigned maturity=20, lifespan=1000, breeding=20, mutation=10;
    unsigned browse_mask=15, assimilation=600, social=0;
    std::uint32_t prey=0;
    unsigned gestation_days=0, juvenile_food=1000, juvenile_metabolism=1000, memory_days=0;
};
struct Strain {
    std::uint32_t id=0;
    unsigned transmission=300, recovery=100, immunity_days=20, virulence=2;
    unsigned shedding=100, decay=100, environmental=100;
};
struct Infection { unsigned remaining=0, immune=0; };
struct MemorySite { Coord position; std::uint64_t day=0; Amount quality=0; };
struct Pregnancy {
    std::uint64_t due=0;
    Handle father;
    Amount carbon=0,nitrogen=0;
    bool female=false;
    fauna::Genome genome;
};
struct State {
    std::optional<Coord> memory;
    Handle group;
    std::map<std::uint32_t,Infection> infections;
    std::vector<MemorySite> memories;
    std::optional<Pregnancy> pregnancy;
};
class StateStore {
public:
    StateStore()=default;
    StateStore(const StateStore& other);
    StateStore& operator=(const StateStore& other);
    StateStore(StateStore&&) noexcept=default;
    StateStore& operator=(StateStore&&) noexcept=default;
    State at(Handle h)const;
    void put(Handle h,State state);
    bool emplace(Handle h,State state);
    void erase(Handle h);
    void clear();
    std::size_t count(Handle h)const noexcept{return keys_.count(h);}
    std::size_t size()const noexcept{return keys_.size();}
    const std::set<Handle>& handles()const noexcept{return keys_;}
    landscape::Totals pregnancy_totals()const noexcept{return stocks_;}
    void page_to_disk(const std::filesystem::path& directory,std::size_t budget);
    void make_resident();
    void flush_pages()const;
    std::size_t cached_pages()const noexcept;
private:
    struct Pages;
    std::shared_ptr<Pages> pages_;
    std::map<Handle,State> resident_;
    std::set<Handle> keys_;
    landscape::Totals stocks_{};
    void adjust(const State& state,bool add)noexcept;
};
struct MotionLod {
    std::vector<Coord> interests;
    unsigned exact_radius=16;
    unsigned minimum_group=2;
    bool approximate=false;
};
struct MotionStats {std::size_t evaluated=0,reused=0;};
struct Flux {
    landscape::Flux land;
    aquatic::Flux aquatic;
    Amount drinking=0, respiration=0;
    std::size_t births=0, deaths=0, predation=0, new_infections=0;
    std::size_t groups=0, fissions=0, fusions=0;
};
class Ecosystem {
public:
    explicit Ecosystem(landscape::Landscape land,std::size_t capacity=4096);
    const landscape::Landscape& land() const noexcept {return land_;}
    const fauna::Population& population() const noexcept {return animals_;}
    const aquatic::Hydroscape& waters() const noexcept {return waters_;}
    const Flux& flux() const noexcept {return flux_;}
    State state(Handle h) const {return states_.at(h);}
    landscape::Totals totals() const noexcept;
    Amount pathogen(Coord p,std::uint32_t strain) const noexcept;
    std::string state_image() const;
    std::string save() const;
    static Ecosystem load(const std::string& image);
    static Ecosystem load(const std::string& image,std::size_t terrain_capacity);
    void register_species(Species s);
    void schedule_weather(landscape::WeatherRegion region) {land_.schedule_weather(region); }
    void register_strain(Strain s);
    Handle spawn(const fauna::Animal& a);
    void infect(Handle h,std::uint32_t strain);
    void set_barrier(Coord p,unsigned cost);
    void set_route(std::uint32_t species,Coord summer,Coord winter);
    void add_water_body(aquatic::BodyId id,aquatic::Body body);
    void connect_water(aquatic::Link link);
    void set_water_port(Coord cell,aquatic::BodyId body,unsigned fraction);
    Ecosystem clone() const {return clone_with_land(land_);}
    void apply_land(const std::vector<landscape::Command>& commands) {land_.apply(commands);}
    void step(unsigned workers=1);
private:
    friend class eco::scaling::CohortWorld;
    friend class eco::streaming::CoupledAtlas;
    using RouteFields=std::map<std::uint32_t,std::map<Coord,Amount>>;
    Ecosystem clone_with_land(landscape::Landscape land)const;
    Ecosystem advance_after_land(landscape::Landscape land,landscape::Flux land_flux,
                                 landscape::Totals before,landscape::Totals outside,
                                 const RouteFields* fields=nullptr,aquatic::PagedHydroscape* paged_water=nullptr,
                                 const MotionLod* lod=nullptr,MotionStats* motion=nullptr,
                                 const std::filesystem::path* index_scratch=nullptr)const;
    landscape::Landscape land_;
    fauna::Population animals_;
    StateStore states_;
    std::map<std::uint32_t,Species> species_;
    std::map<std::uint32_t,Strain> strains_;
    std::map<Coord,unsigned> barriers_;
    std::map<std::uint32_t,std::pair<Coord,Coord>> routes_;
    std::map<Coord,std::map<std::uint32_t,Amount>> reservoirs_;
    aquatic::Hydroscape waters_;
    std::map<std::pair<Coord,aquatic::BodyId>,unsigned> ports_;
    Flux flux_{};
};
}
