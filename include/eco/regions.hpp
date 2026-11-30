#pragma once

#include <eco/chunks.hpp>
#include <eco/ecosystem.hpp>
#include <filesystem>
#include <memory>
#include <set>

namespace eco::streaming {

// Independent coupled ecosystems. Region boundaries are sealed; adjacent
// regions are rejected rather than silently dropping cross-boundary transfers.
class CoupledRegions {
public:
    explicit CoupledRegions(std::filesystem::path directory);
    CoupledRegions(const CoupledRegions&)=delete;
    CoupledRegions& operator=(const CoupledRegions&)=delete;
    CoupledRegions(CoupledRegions&&)=default;
    CoupledRegions& operator=(CoupledRegions&&)=default;
    void add(unsigned id,ecosystem::Ecosystem world);
    ecosystem::Ecosystem read(unsigned id) const;
    bool resident(unsigned id) const;
    bool is_coarse(unsigned id) const;
    void allow_coarse(unsigned id,bool enabled);
    std::size_t resident_count() const noexcept;
    std::size_t size() const noexcept{return regions_.size();}
    std::uint64_t day() const noexcept{return day_;}
    landscape::Totals totals() const;
    void focus(const std::vector<Coord>& positions,std::size_t budget);
    void focus_checked(const std::vector<Coord>& positions,std::size_t budget,unsigned days,unsigned tolerance_permille,unsigned workers=1);
    void step(unsigned workers=1);
    void save_catalog(const std::filesystem::path& directory) const;
    static CoupledRegions open_catalog(const std::filesystem::path& directory,
                                       const std::filesystem::path& scratch);
private:
    struct Disk;
    struct Region {
        std::set<Coord> chunks;
        std::unique_ptr<ecosystem::Ecosystem> world;
        std::shared_ptr<const Disk> disk;
        bool coarse_allowed=false,coarse=false;
        std::uint64_t coarse_until=0;
    };
    std::filesystem::path directory_;
    std::uint64_t day_=0;
    std::map<unsigned,Region> regions_;
    static std::shared_ptr<const Disk> store(const std::string& bytes,const std::filesystem::path& directory);
    static std::string image(const Region& region);
    static std::set<Coord> footprint(const landscape::Landscape& land);
    void focus_impl(const std::vector<Coord>& positions,std::size_t budget,unsigned days,unsigned tolerance,unsigned workers);
    void insert_region(unsigned id,Region region,std::uint64_t day);
};

}
