#pragma once
#include <eco/hydroscape.hpp>
#include <filesystem>
#include <memory>

namespace eco::aquatic {
// Immutable disk revisions with bounded body working sets. Link and transfer
// indexes remain in memory. This is a separate watershed executor; it does not
// retain a materialized water-body map between steps.
class PagedHydroscape {
public:
    static PagedHydroscape create(const Hydroscape& source,const std::filesystem::path& scratch);
    Body read(BodyId id) const;
    bool contains(BodyId id)const;
    Hydroscape materialize() const;
    Totals totals() const;
    const Flux& flux()const noexcept{return flux_;}
    std::size_t page_count()const noexcept;
    void step();
    void step(landscape::Landscape& land,const Ports& ports);
private:
    PagedHydroscape()=default;
    struct Revision;
    std::shared_ptr<const Revision> revision_;
    std::filesystem::path scratch_;
    std::vector<Link> links_;
    Flux flux_{};
    static std::shared_ptr<Revision> new_revision(const std::filesystem::path& scratch);
    static void write_page(Revision& revision,BodyId key,const std::map<BodyId,Body>& bodies,bool replace=false);
    Hydroscape read_page(BodyId key)const;
};
}
