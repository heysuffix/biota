#pragma once
#include <eco/landscape.hpp>
#include <array>
#include <map>
#include <vector>

namespace eco::navigation {
using landscape::Amount;
using landscape::Coord;
using Distances=std::map<Coord,Amount>;
class Network {
public:
    Network(const std::map<Coord,landscape::Cell>& cells,const std::map<Coord,unsigned>& barriers);
    explicit Network(const std::vector<std::pair<Coord,unsigned>>& entry_costs);
    // Costs are paid on entry to a tile. A field excludes blocked/unreachable tiles.
    Distances field(Coord target) const;
private:
    static constexpr std::size_t width=16, size=width*width;
    struct Region {
        std::array<unsigned,size> cost{};
        std::vector<std::size_t> portals;
        mutable std::map<std::size_t,std::vector<std::pair<std::size_t,Amount>>> edges;
    };
    std::map<Coord,Region> regions_;
    using Local=std::array<Amount,size>;
    void build_portals();
    static Local local(const Region& region,const std::vector<std::pair<std::size_t,Amount>>& starts);
};
}
