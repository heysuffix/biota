#include <eco/population.hpp>

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace eco::fauna;
namespace {
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
template<class F> void rejects(F action) {
    try { action(); } catch (const std::exception&) { return; }
    throw std::runtime_error("expected rejection");
}
Animal specimen(std::uint32_t species = 1) {
    Animal a; a.species = species; a.carbon = 100; a.nitrogen = 20; a.energy = 80; return a;
}
void lifecycle() {
    Population p(3);
    auto a = p.spawn(specimen()), b = p.spawn(specimen(2)), c = p.spawn(specimen(3));
    rejects([&]{p.spawn(specimen());});
    auto changed = p.get(c); changed.age = 31; changed.energy = 15; p.update(c, changed);
    check(p.erase(b) && !p.erase(b), "stale erase");
    check(p.get(c).species == 3 && p.get(c).age == 31 && p.get(c).energy == 15, "dense relocation");
    auto d = p.spawn(specimen(4));
    check(d.slot == b.slot && d.generation != b.generation && !p.contains(b), "generation reuse");
    rejects([&]{p.get(b);}); rejects([&]{p.update(b, specimen());});
    changed = p.get(a); changed.species = 4; rejects([&]{p.update(a, changed);});
    changed = p.get(a); changed.position.x = 1024; rejects([&]{p.update(a, changed);});
    changed = p.get(a); changed.genome.alleles[0][0] = 800; rejects([&]{p.update(a, changed);});
    changed = specimen(); changed.carbon = resource_limit + 1;
    check(p.erase(d), "remove replacement"); rejects([&]{p.spawn(changed);});
    check(p.size() == 2 && p.totals().carbon == 200 && p.totals().nitrogen == 40 && p.totals().energy == 95, "stock sums");
    auto hs = p.handles(); check(std::is_sorted(hs.begin(), hs.end()), "stable traversal");
}
void movement() {
    check(tile_at({-1,-1025}).x == -1 && tile_at({-1,-1025}).y == -2, "negative floor");
    const auto open = [](Tile){return true;};
    const auto wall = [](Tile t){return t.x != 1;};
    check(!clear_segment({512,512},{4608,512},wall), "swept wall");
    check(!clear_segment({4608,512},{512,512},wall), "reverse wall");
    check(!clear_segment({512,512},{1536,1536},[](Tile t){return t.x != 1 || t.y != 0;}), "corner blocking");
    check(clear_segment({-900,-900},{2000,3000},open), "negative traversal");
    check(clear_segment({0,0},{-1,-1},open), "negative boundary crossing");
    check(clear_segment({0,0},{1024,0},open), "positive endpoint");
    const auto high = (std::int64_t(std::numeric_limits<std::int32_t>::max())+1)*units_per_cell-1;
    check(clear_segment({high-2048,0},{high,0},open), "maximum tile");
    rejects([&]{clear_segment({high,0},{high+1,0},open);});
    rejects([&]{clear_segment({0,0},{65*units_per_cell,0},open);});
    Population p(1); auto a = p.spawn(specimen());
    check(!p.move(a,{4096,0},wall) && p.get(a).position.x == 0, "blocked move atomic");
    check(p.move(a,{-3000,0},open) && p.get(a).position.x == -3000, "move commit");
}
void genetics() {
    Genome mother, father;
    for (auto& pair : mother.alleles) pair = {500,700};
    for (auto& pair : father.alleles) pair = {1200,1500};
    for (std::uint64_t key=0;key<10000;++key) {
        const auto child = inherit(mother,father,42,key,0,0);
        for (const auto& pair : child.alleles) {
            check((pair[0]==500 || pair[0]==700) && (pair[1]==1200 || pair[1]==1500), "parental segregation");
        }
        const auto mutant = inherit(mother,father,42,key,1000,1000);
        check(mutant.alleles == inherit(mother,father,42,key,1000,1000).alleles,"deterministic mutation");
        for (std::size_t i=0;i<mutant.alleles.size();++i) {
            check(expression(mutant,i)>=500 && expression(mutant,i)<=1500,"trait bounds");
        }
    }
    mother.alleles[0][0] = 0; rejects([&]{inherit(mother,father,1,1,0,0);});
}
void stress() {
    Population p(100000);
    std::vector<Handle> first;
    for (std::size_t i=0;i<p.capacity();++i) first.push_back(p.spawn(specimen()));
    for (std::size_t i=0;i<first.size();i+=2) check(p.erase(first[i]),"stress erase");
    for (std::size_t i=0;i<first.size();i+=2) p.spawn(specimen(2));
    for (std::size_t i=0;i<first.size();++i) check(p.contains(first[i]) == (i%2!=0),"stress generation");
    check(p.size()==100000 && p.totals().carbon==10000000,"stress totals");
    for (auto h : p.handles()) check(p.erase(h),"stress drain");
    check(!p.size() && !p.totals().carbon,"stress empty");
}
}
int main() {
    try { lifecycle(); movement(); genetics(); stress(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
    std::cout << "Population regressions passed\n";
}
