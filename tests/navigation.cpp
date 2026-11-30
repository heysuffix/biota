#include <eco/navigation.hpp>
#include <iostream>
#include <queue>
#include <stdexcept>
namespace {
using namespace eco;
using landscape::Coord;
using landscape::Amount;
using Cells=std::map<Coord,landscape::Cell>;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
navigation::Distances reference(const Cells& cells,const std::map<Coord,unsigned>& barriers,Coord target){
    auto cost=[&](Coord p){auto it=cells.find(p);auto b=barriers.find(p);if(it==cells.end()||it->second.fire||(b!=barriers.end()&&b->second==1000))return 0u;return b==barriers.end()?1u:1+b->second;};
    navigation::Distances d;if(!cost(target))return d;
    using Node=std::pair<Amount,Coord>;auto greater=[](const Node& a,const Node& b){return b<a;};std::priority_queue<Node,std::vector<Node>,decltype(greater)> q(greater);
    d[target]=0;q.push({0,target});while(!q.empty()){auto [v,p]=q.top();q.pop();if(v!=d.at(p))continue;for(auto step:{Coord{-1,0},Coord{1,0},Coord{0,-1},Coord{0,1}}){Coord n{p.x+step.x,p.y+step.y};if(!cost(n))continue;auto t=v+cost(p);auto i=d.find(n);if(i==d.end()||t<i->second){d[n]=t;q.push({t,n});}}}return d;
}
void run(){for(unsigned seed=0;seed<12;++seed){Cells cells;std::map<Coord,unsigned> barriers;for(int y=-19;y<22;++y)for(int x=-21;x<27;++x){Coord p{x,y};auto r=landscape::random_key(seed,0,p,0,9)%100;if(r<10)continue;cells[p]={};if(r<22)barriers[p]=1000;else if(r<70)barriers[p]=static_cast<unsigned>(r);}
    for(auto target:{Coord{0,0},Coord{-17,17},Coord{17,-17}}){cells[target]={};barriers.erase(target);}navigation::Network graph(cells,barriers);for(auto target:{Coord{0,0},Coord{-17,17},Coord{17,-17}})check(graph.field(target)==reference(cells,barriers,target),"portal route differs from flat Dijkstra");
    cells[{0,0}].fire=3;barriers[{16,0}]=1000;navigation::Network changed(cells,barriers);check(changed.field({0,0}).empty()&&changed.field({-17,17})==reference(cells,barriers,{-17,17}),"dynamic topology rebuild");}}
}
int main(){try{run();std::cout<<"hierarchical route regression passed\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
