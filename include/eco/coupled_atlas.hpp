#pragma once
#include <eco/chunks.hpp>
#include <eco/ecosystem.hpp>
#include <eco/paged_water.hpp>
#include <eco/coarse.hpp>

namespace eco::streaming {
// Exact fauna and watershed transactions on a disk-backed connected terrain.
// Terrain, water and individual fauna payloads can be streamed.
struct LodResult {
    ecosystem::MotionStats motion;
    bool accepted=false;
    bool nonposition_equal=false;
    bool protected_zone_equal=true,candidate_failed=false;
    std::size_t displaced=0;
    std::uint64_t maximum_tile_error=0;
    unsigned displaced_permille=0;
};
class CoupledAtlas {
public:
    CoupledAtlas(Atlas terrain,std::filesystem::path scratch,std::size_t capacity=4096);
    const Atlas& terrain()const noexcept{return terrain_;}
    const fauna::Population& population()const noexcept{return core_.population();}
    const aquatic::Hydroscape& waters()const;
    aquatic::Body water_body(aquatic::BodyId id)const;
    aquatic::Hydroscape materialize_waters()const;
    bool water_is_paged()const noexcept{return paged_water_.has_value();}
    void set_paged_water(bool enabled);
    void set_paged_fauna(bool enabled,std::size_t cache_pages=8);
    std::size_t cached_behavior_pages()const noexcept{return core_.states_.cached_pages();}
    bool fauna_is_paged()const noexcept{return core_.population().paged();}
    ecosystem::State state(fauna::Handle h)const{return core_.state(h);}
    const ecosystem::Flux& flux()const noexcept{return core_.flux();}
    landscape::Totals totals()const;
    void register_species(ecosystem::Species s){require_exact();core_.register_species(s);}
    void register_strain(ecosystem::Strain s){require_exact();core_.register_strain(s);}
    fauna::Handle spawn(const fauna::Animal& a);
    void infect(fauna::Handle h,std::uint32_t strain){require_exact();core_.infect(h,strain);}
    void set_barrier(Coord p,unsigned cost);
    void set_route(std::uint32_t species,Coord summer,Coord winter);
    void add_water_body(aquatic::BodyId id,aquatic::Body b);
    void connect_water(aquatic::Link link);
    void set_water_port(Coord cell,aquatic::BodyId body,unsigned fraction);
    void focus(const std::vector<Coord>& positions,std::size_t budget){terrain_.focus(positions,budget,scratch_);}
    CoupledAtlas clone() const {return clone_for_tick();}
    std::uint64_t digest()const;
    void apply_land(const std::vector<landscape::Command>& commands);
    void step(unsigned workers=1);
    scaling::CohortAudit focus_cohorts(const std::vector<Coord>& interests,unsigned radius,unsigned minimum_group,unsigned days,unsigned tolerance_permille,unsigned workers=1);
    void promote_cohorts();
    std::size_t cohort_groups()const noexcept{return cohorts_.size();}
    std::uint64_t aggregate_count()const noexcept;
    std::uint64_t cohort_expiry()const noexcept{return cohort_expiry_;}
    // Exact shared decisions, preserving individual identities and all interactions.
    ecosystem::MotionStats step_lod(const ecosystem::MotionLod& policy,unsigned workers=1);
    // Compare one approximate day against the exact trajectory, then publish only
    // if all non-position state agrees and both movement tolerances are satisfied.
    LodResult step_checked_lod(const ecosystem::MotionLod& policy,unsigned displaced_permille,unsigned max_tile_error,unsigned workers=1);
    ecosystem::Ecosystem materialize(std::size_t capacity=landscape::cell_limit)const;
    void save_catalog(const std::filesystem::path& directory)const;
    void save_paged_catalog(const std::filesystem::path& directory)const;
    static CoupledAtlas open_catalog(const std::filesystem::path& directory,const std::filesystem::path& scratch);
    static CoupledAtlas open_catalog(const std::filesystem::path& directory,const std::filesystem::path& scratch,bool paged_water);
    static CoupledAtlas open_catalog(const std::filesystem::path& directory,const std::filesystem::path& scratch,bool paged_water,std::size_t fauna_cache_pages);
private:
    Atlas terrain_;
    ecosystem::Ecosystem core_;
    std::filesystem::path scratch_;
    std::optional<aquatic::PagedHydroscape> paged_water_;
    std::vector<scaling::Cohort> cohorts_;
    std::uint64_t cohort_expiry_=0;
    void require_exact()const;
    landscape::Totals cohort_totals()const noexcept;
    void validate_cohorts()const;
    scaling::CohortWorld cohort_state()const;
    void import_cohorts(scaling::CohortWorld state);
    static void compare_cohorts(const CoupledAtlas& exact,const CoupledAtlas& candidate,scaling::CohortAudit& result,unsigned day,unsigned tolerance,const std::vector<Coord>& interests,unsigned radius);
    landscape::Totals nonland_totals()const;
    ecosystem::Ecosystem clone_with_water(landscape::Landscape land)const;
    landscape::Landscape reference_land()const;
    CoupledAtlas clone_for_tick()const;
    void step_impl(unsigned workers,const ecosystem::MotionLod* policy,ecosystem::MotionStats* stats);
    void save_catalog_impl(const std::filesystem::path& directory,bool paged)const;
};
}
