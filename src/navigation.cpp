#include <eco/navigation.hpp>
#include <eco/chunks.hpp>
#include <algorithm>
#include <limits>
#include <queue>
#include <stdexcept>

namespace eco::navigation {
namespace {
constexpr Amount infinity=std::numeric_limits<Amount>::max();
using Point=std::pair<Amount,Coord>;
struct Greater {bool operator()(const Point& a,const Point& b)const{return b<a;}};
std::vector<Coord> adjacent(Coord p) {
    std::vector<Coord> result;
    for(auto d:{Coord{-1,0},Coord{1,0},Coord{0,-1},Coord{0,1}}) {
        auto x=std::int64_t(p.x)+d.x,y=std::int64_t(p.y)+d.y;
        if(x>=INT32_MIN&&x<=INT32_MAX&&y>=INT32_MIN&&y<=INT32_MAX)result.push_back({static_cast<int>(x),static_cast<int>(y)});
    }
    return result;
}
}
Network::Network(const std::map<Coord,landscape::Cell>& cells,const std::map<Coord,unsigned>& barriers) {
    for(const auto& e:cells){
        auto b=barriers.find(e.first);unsigned cost=b==barriers.end()?0:b->second;
        if(cost>1000)throw std::invalid_argument("invalid navigation cost");
        if(e.second.fire||cost==1000)continue;
        auto a=streaming::address(e.first);regions_[a.chunk].cost[a.offset]=1+cost;
    }
    build_portals();
}
Network::Network(const std::vector<std::pair<Coord,unsigned>>& costs){
    for(auto e:costs){if(!e.second||e.second>1000)throw std::invalid_argument("invalid entry cost");auto a=streaming::address(e.first);auto& value=regions_[a.chunk].cost[a.offset];if(value)throw std::invalid_argument("duplicate entry cost");value=e.second;}
    build_portals();
}
void Network::build_portals(){
    for(auto& e:regions_)for(std::size_t i=0;i<size;++i){
        if(!e.second.cost[i]||(i%width!=0&&i%width!=width-1&&i/width!=0&&i/width!=width-1))continue;
        auto p=streaming::global(e.first,i);
        for(auto q:adjacent(p)){auto a=streaming::address(q);if(a.chunk==e.first)continue;auto r=regions_.find(a.chunk);if(r!=regions_.end()&&r->second.cost[a.offset]){e.second.portals.push_back(i);break;}}
    }
}
Network::Local Network::local(const Region& region,const std::vector<std::pair<std::size_t,Amount>>& starts){
    Local d;d.fill(infinity);
    using Node=std::pair<Amount,std::size_t>;
    std::priority_queue<Node,std::vector<Node>,std::greater<Node>> q;
    for(auto s:starts)if(s.second<d[s.first]){d[s.first]=s.second;q.push({s.second,s.first});}
    while(!q.empty()){
        const auto node=q.top();q.pop();const auto cost=node.first;const auto i=node.second;if(cost!=d[i])continue;
        auto relax=[&](std::size_t j){if(!region.cost[j])return;auto next=cost+region.cost[i];if(next<d[j]){d[j]=next;q.push({next,j});}};
        if(i%width)relax(i-1);
        if(i%width+1<width)relax(i+1);
        if(i>=width)relax(i-width);
        if(i+width<size)relax(i+width);
    }
    return d;
}
Distances Network::field(Coord target)const{
    auto a=streaming::address(target);auto target_region=regions_.find(a.chunk);
    if(target_region==regions_.end()||!target_region->second.cost[a.offset])return {};
    Distances boundary;
    std::priority_queue<Point,std::vector<Point>,Greater> q;
    auto relax=[&](Coord p,Amount cost){auto i=boundary.find(p);if(i==boundary.end()||cost<i->second){boundary[p]=cost;q.push({cost,p});}};
    // Project the target into the portal graph using exact within-chunk distances.
    auto first=local(target_region->second,{{a.offset,0}});
    for(auto i:target_region->second.portals)if(first[i]!=infinity)relax(streaming::global(a.chunk,i),first[i]);
    while(!q.empty()){
        auto [cost,p]=q.top();q.pop();if(boundary.at(p)!=cost)continue;
        auto at=streaming::address(p);const auto& r=regions_.at(at.chunk);
        auto edge=r.edges.find(at.offset);
        if(edge==r.edges.end()){
            auto d=local(r,{{at.offset,0}});std::vector<std::pair<std::size_t,Amount>> e;
            for(auto i:r.portals)if(i!=at.offset&&d[i]!=infinity)e.push_back({i,d[i]});
            edge=r.edges.emplace(at.offset,std::move(e)).first;
        }
        for(auto e:edge->second)relax(streaming::global(at.chunk,e.first),cost+e.second);
        for(auto n:adjacent(p)){auto b=streaming::address(n);if(b.chunk==at.chunk)continue;auto other=regions_.find(b.chunk);if(other!=regions_.end()&&other->second.cost[b.offset])relax(n,cost+r.cost[at.offset]);}
    }
    // Expand each chunk once from its globally optimal boundary labels.
    Distances result;
    for(const auto& e:regions_){
        std::vector<std::pair<std::size_t,Amount>> starts;
        if(e.first==a.chunk)starts.push_back({a.offset,0});
        for(auto i:e.second.portals){auto b=boundary.find(streaming::global(e.first,i));if(b!=boundary.end())starts.push_back({i,b->second});}
        if(starts.empty())continue;
        auto d=local(e.second,starts);
        for(std::size_t i=0;i<size;++i)if(d[i]!=infinity)result.emplace(streaming::global(e.first,i),d[i]);
    }
    return result;
}
}
