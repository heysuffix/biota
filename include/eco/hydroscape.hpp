#pragma once
#include <eco/landscape.hpp>
#include <map>
#include <vector>

namespace eco::aquatic {
using landscape::Amount;
using BodyId=std::uint32_t;
struct Stock { Amount carbon=0,nitrogen=0; };
struct Body {
    Amount capacity=10000, water=0, oxygen=0, mineral_n=0;
    Stock producer, grazer, predator, detritus;
    unsigned production=100, grazing=100, hunting=100, respiration=20, aeration=100;
};
struct Link { BodyId source=0,target=0; unsigned fraction=0; };
using Ports = std::map<std::pair<landscape::Coord,BodyId>,unsigned>;
struct Totals { Amount water=0,carbon=0,nitrogen=0,oxygen=0; };
struct Flux { Amount carbon_in=0,carbon_out=0,water_out=0,nitrogen_out=0,oxygen_in=0,oxygen_out=0; };
class PagedHydroscape;
class Hydroscape {
public:
    void insert(BodyId id,Body body);
    void connect(Link link);
    const std::map<BodyId,Body>& bodies() const noexcept{return bodies_;}
    const std::vector<Link>& links() const noexcept{return links_;}
    const Flux& flux()const noexcept{return flux_;}
    Totals totals() const noexcept;
    void step();
    void step(landscape::Landscape& land,const Ports& ports);
    // A signed surface-water transfer, with proportional mineral nitrogen; positive enters the water body.
    void exchange(landscape::Landscape& land,landscape::Coord cell,BodyId body,std::int64_t water);
private:
    friend class PagedHydroscape;
    static landscape::Landscape port_window(const landscape::Landscape& land,const Ports& ports);
    static void publish_ports(landscape::Landscape& land,const landscape::Landscape& window);
    static void exchange_body(landscape::Landscape& land,landscape::Coord position,Body& body,std::int64_t amount);
    static void balance_port(landscape::Landscape& land,landscape::Coord position,Body& body,unsigned fraction);
    static Totals flow(const Body& source,unsigned fraction);
    static void advance_body(Body& body,Flux& flux);
    std::map<BodyId,Body> bodies_;
    std::vector<Link> links_;
    Flux flux_{};
};
}
