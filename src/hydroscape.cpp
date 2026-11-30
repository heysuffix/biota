#include <eco/hydroscape.hpp>
#include <algorithm>
#include <stdexcept>
#include <tuple>
#include <limits>
namespace eco::aquatic {
namespace {
constexpr Amount limit=landscape::stock_limit;
void require(bool b,const char* m){if(!b)throw std::invalid_argument(m);}
Amount part(Amount a,Amount b,Amount d){
    if(!a||!b||!d)return 0;
    if(a<=std::numeric_limits<Amount>::max()/b)return a*b/d;
    // Flood reconciliation may temporarily aggregate many bounded reservoirs.
    // Here b <= d and d <= 65536 * stock_limit, so the remainder fits.
    Amount quotient=0,remainder=0;
    for(int i=63;i>=0;--i){quotient*=2;remainder*=2;if((a>>i)&1)remainder+=b;quotient+=remainder/d;remainder%=d;}
    return quotient;
}
Totals total(const Body& b){Totals t{b.water,0,b.mineral_n,b.oxygen};for(auto s:{b.producer,b.grazer,b.predator,b.detritus}){t.carbon+=s.carbon;t.nitrogen+=s.nitrogen;}return t;}
Totals total(const std::map<BodyId,Body>& bodies){Totals t;for(const auto& e:bodies){auto b=total(e.second);t.water+=b.water;t.carbon+=b.carbon;t.nitrogen+=b.nitrogen;t.oxygen+=b.oxygen;}return t;}
void validate(const Body& b){require(b.capacity&&b.capacity<=limit&&b.water<=b.capacity&&b.oxygen<=b.water&&b.mineral_n<=limit,"invalid aquatic capacity");for(auto s:{b.producer,b.grazer,b.predator,b.detritus})require(s.carbon<=limit&&s.nitrogen<=limit&&(!s.nitrogen||s.carbon),"invalid aquatic stock");for(auto r:{b.production,b.grazing,b.hunting,b.respiration,b.aeration})require(r<=1000,"invalid aquatic rate");auto t=total(b);require(t.carbon<=limit&&t.nitrogen<=limit,"aquatic element capacity");}
void move_stock(Stock& from,Stock& to,Amount carbon){const auto n=part(from.nitrogen,carbon,from.carbon);from.carbon-=carbon;from.nitrogen-=n;to.carbon+=carbon;to.nitrogen+=n;}
void consume(Stock& prey,Stock& predator,Stock& detritus,Amount carbon){Stock eaten;move_stock(prey,eaten,carbon);auto gain=eaten.carbon*600/1000;move_stock(eaten,predator,gain);if(eaten.carbon)move_stock(eaten,detritus,eaten.carbon);}
void breathe(Body& b,Stock& stock,Flux& flux){auto demand=part(stock.carbon,b.respiration,1000);auto resp=std::min(demand,b.oxygen);auto n=part(stock.nitrogen,resp,stock.carbon);stock.carbon-=resp;stock.nitrogen-=n;b.mineral_n+=n;b.oxygen-=resp;flux.oxygen_out+=resp;flux.carbon_out+=resp;if(demand>resp)move_stock(stock,b.detritus,std::min(stock.carbon,demand-resp));}
}
void Hydroscape::insert(BodyId id,Body b){validate(b);require(id&&bodies_.size()<65536&&bodies_.emplace(id,b).second,"invalid body id or capacity");}
void Hydroscape::connect(Link l){require(l.source!=l.target&&bodies_.count(l.source)&&bodies_.count(l.target)&&l.fraction&&l.fraction<=1000&&links_.size()<262144,"invalid watershed link");unsigned sum=l.fraction;for(auto x:links_)if(x.source==l.source){require(x.target!=l.target,"duplicate link");sum+=x.fraction;}require(sum<=1000,"outflow fraction exceeds capacity");links_.push_back(l);std::sort(links_.begin(),links_.end(),[](Link a,Link b){return std::tie(a.source,a.target)<std::tie(b.source,b.target);});}
Totals Hydroscape::totals()const noexcept{return total(bodies_);}
Totals Hydroscape::flow(const Body& source,unsigned fraction){
    auto w=part(source.water,fraction,1000);return {w,0,part(source.mineral_n,w,source.water),part(source.oxygen,w,source.water)};
}
void Hydroscape::advance_body(Body& b,Flux& f){if(b.water>b.capacity){auto w=b.water-b.capacity;auto n=part(b.mineral_n,w,b.water);auto o=part(b.oxygen,w,b.water);b.water-=w;b.mineral_n-=n;b.oxygen-=o;f.water_out+=w;f.nitrogen_out+=n;f.oxygen_out+=o;}
        auto aer=part(b.water-b.oxygen,b.aeration,1000);b.oxygen+=aer;f.oxygen_in+=aer;
        if(!b.water){for(auto* s:{&b.producer,&b.grazer,&b.predator})move_stock(*s,b.detritus,s->carbon);validate(b);return;}
        auto growth=b.producer.carbon?std::min({part(b.water,b.production,1000),b.mineral_n*10,limit-b.producer.carbon}):0;auto n=(growth+9)/10;b.mineral_n-=n;b.producer.carbon+=growth;b.producer.nitrogen+=n;f.carbon_in+=growth;auto oxygen=std::min(growth,b.water-b.oxygen);b.oxygen+=oxygen;f.oxygen_in+=oxygen;
        consume(b.producer,b.grazer,b.detritus,std::min(part(b.grazer.carbon,b.grazing,1000),b.producer.carbon));consume(b.grazer,b.predator,b.detritus,std::min(part(b.predator.carbon,b.hunting,1000),b.grazer.carbon));
        breathe(b,b.producer,f);breathe(b,b.grazer,f);breathe(b,b.predator,f);
        auto decay=std::min(part(b.detritus.carbon,b.respiration,1000),b.oxygen);auto mineral=part(b.detritus.nitrogen,decay,b.detritus.carbon);b.detritus.carbon-=decay;b.detritus.nitrogen-=mineral;b.mineral_n+=mineral;b.oxygen-=decay;f.carbon_out+=decay;f.oxygen_out+=decay;validate(b);
    }
void Hydroscape::step(){const auto before=totals();auto next=bodies_;Flux f;
    for(auto l:links_){const auto& src=bodies_.at(l.source);auto& a=next.at(l.source);auto& b=next.at(l.target);auto t=flow(src,l.fraction);auto w=t.water,n=t.nitrogen,o=t.oxygen;a.water-=w;a.mineral_n-=n;a.oxygen-=o;b.water+=w;b.mineral_n+=n;b.oxygen+=o;}
    for(auto& e:next)advance_body(e.second,f);
    auto after=total(next);require(before.water==after.water+f.water_out&&before.carbon+f.carbon_in==after.carbon+f.carbon_out&&before.nitrogen==after.nitrogen+f.nitrogen_out&&before.oxygen+f.oxygen_in==after.oxygen+f.oxygen_out,"aquatic budget mismatch");bodies_.swap(next);flux_=f;
}
void Hydroscape::exchange_body(landscape::Landscape& land,landscape::Coord position,Body& body,std::int64_t amount){require(amount>=-static_cast<std::int64_t>(limit)&&amount<=static_cast<std::int64_t>(limit),"invalid exchange amount");auto b=body;auto c=land.cell(position);if(amount>0){auto w=static_cast<Amount>(amount);require(w<=c.surface&&w<=b.capacity-b.water,"water exchange capacity");auto n=part(c.mineral_n,w,c.surface);c.surface-=w;c.mineral_n-=n;b.water+=w;b.mineral_n+=n;}else if(amount<0){auto w=static_cast<Amount>(-amount);require(w<=b.water&&w<=c.surface_capacity-c.surface,"water exchange capacity");auto n=part(b.mineral_n,w,b.water);require(b.oxygen<=b.water-w,"oxygen-bearing drainage requires prior degassing");b.water-=w;b.mineral_n-=n;c.surface+=w;c.mineral_n+=n;}validate(b);land.replace_cells({{position,std::move(c)}});body=b;}
void Hydroscape::exchange(landscape::Landscape& land,landscape::Coord position,BodyId id,std::int64_t amount){
    exchange_body(land,position,bodies_.at(id),amount);
}
void Hydroscape::balance_port(landscape::Landscape& land,landscape::Coord position,Body& body,unsigned fraction){
    require(fraction<=1000,"invalid water port fraction");
    const auto& c=land.cell(position);const auto& b=body;
    auto land_pressure=c.surface*b.capacity,water_pressure=b.water*c.surface_capacity;
    if(land_pressure>water_pressure){auto amount=std::min({c.surface*fraction/1000,b.capacity-b.water,c.surface});exchange_body(land,position,body,static_cast<std::int64_t>(amount));}
    else if(water_pressure>land_pressure){auto amount=std::min({b.water*fraction/1000,c.surface_capacity-c.surface,b.water-b.oxygen});exchange_body(land,position,body,-static_cast<std::int64_t>(amount));}
}
landscape::Landscape Hydroscape::port_window(const landscape::Landscape& land,const Ports& ports){
    landscape::Landscape window(land.config(),land.day(),std::max<std::size_t>(1,land.cells().size()));
    for(const auto& e:land.species())window.register_species(e.second);
    for(const auto& p:ports)if(!window.cells().count(p.first.first))window.insert(p.first.first,land.cell(p.first.first));
    return window;
}
void Hydroscape::publish_ports(landscape::Landscape& land,const landscape::Landscape& window){
    std::vector<std::pair<landscape::Coord,landscape::Cell>> changes(window.cells().begin(),window.cells().end());
    land.replace_cells(std::move(changes));
}
void Hydroscape::step(landscape::Landscape& land,const Ports& ports){
    if(ports.empty()){step();return;}
    auto staged_land=port_window(land,ports);auto staged=*this;
    for(const auto& p:ports)balance_port(staged_land,p.first.first,staged.bodies_.at(p.first.second),p.second);
    staged.step();publish_ports(land,staged_land);*this=std::move(staged);
}
}
