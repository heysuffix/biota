#pragma once

#include <eco/scale.hpp>

namespace eco::scaling {

enum class CohortMetric : unsigned {
    population, distribution, animal_carbon, animal_nitrogen, animal_energy,
    land_water, land_carbon, land_nitrogen, aquatic_water, aquatic_carbon,
    aquatic_nitrogen, aquatic_oxygen, count
};
struct CohortAudit {
    std::array<unsigned,static_cast<unsigned>(CohortMetric::count)> worst_permille{};
    unsigned first_exceeded_day=0;
    bool candidate_failed=false;
    bool accepted()const noexcept{return first_exceeded_day==0;}
};

// Opt-in aggregate simulation for herbivores without individual-only behavior.
// Compaction retires existing animal handles and discards individual histories.
class CohortWorld {
public:
    static CohortAudit audit(const ecosystem::Ecosystem& world,unsigned days,unsigned tolerance_permille,unsigned workers=1);
    static bool eligible(const ecosystem::Ecosystem& world);
    static CohortWorld hybrid(const ecosystem::Ecosystem& world);
    CohortAudit focus_checked(const std::vector<landscape::Coord>& interests,unsigned radius,unsigned minimum_group,unsigned days,unsigned tolerance_permille,unsigned workers=1);
    std::size_t individual_count()const noexcept{return base_.population().size();}
    std::uint64_t aggregate_count()const noexcept;
    std::uint64_t expiry()const noexcept{return expiry_;}
    const fauna::Population& individuals()const noexcept{return base_.population();}
    static CohortWorld compact(const ecosystem::Ecosystem& world);
    static CohortWorld load(const std::string& bytes);
    std::string save() const;
    ecosystem::Ecosystem expand() const;
    const landscape::Landscape& land() const noexcept{return base_.land();}
    const ecosystem::Flux& flux() const noexcept{return flux_;}
    std::size_t group_count() const noexcept{return groups_.size();}
    std::uint64_t count() const noexcept;
    landscape::Totals totals() const noexcept;
    void step(unsigned workers=1);
private:
    friend class eco::streaming::CoupledAtlas;
    static bool compatible(const ecosystem::Ecosystem& world);
    static std::vector<Cohort> advance_groups(ecosystem::Ecosystem& base,std::vector<Cohort> groups,ecosystem::Flux& f);
    explicit CohortWorld(ecosystem::Ecosystem base):base_(std::move(base)){}
    ecosystem::Ecosystem base_;
    std::vector<Cohort> groups_;
    ecosystem::Flux flux_{};
    std::uint64_t expiry_=0;
    void validate() const;
    static void validate_groups(const ecosystem::Ecosystem& base,const std::vector<Cohort>& groups,std::uint64_t expiry);
    void promote_all();
    void focus(const std::vector<landscape::Coord>& interests,unsigned radius,unsigned minimum_group,unsigned days);
    static CohortAudit compare(ecosystem::Ecosystem exact,CohortWorld coarse,unsigned days,unsigned tolerance,unsigned workers);
};

}
