#include <eco/world.hpp>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
void check(bool condition,const char* message) {
    if (!condition) throw std::runtime_error(message);
}
std::string save(const eco::World& w) {
    std::ostringstream stream; w.save(stream); return stream.str();
}
eco::Config config(int width=1,int height=1) {
    eco::Config c; c.width=width; c.height=height; c.seed=23;
    c.rainfall=0; c.evaporation=0; c.fire_chance=0;
    return c;
}
void layers() {
    eco::World w(config(2,1));
    eco::PlantSpecies ground; ground.shade_tolerance=0; ground.growth=0.2; ground.water_need=0;
    ground.seed_chance=0;
    auto grass=w.add_plant_species(ground);
    eco::PlantSpecies upper=ground; upper.stratum=eco::Stratum::canopy;
    upper.opacity=1; upper.growth=0;
    auto tree=w.add_plant_species(upper);
    w.plant({0,0},grass,0.2); w.plant({1,0},grass,0.2); w.plant({0,0},tree,1);
    check(w.light({0,0},eco::Stratum::ground)==0,"canopy shadow");
    w.step();
    check(w.cell({0,0}).biomass < w.cell({1,0}).biomass,"shade slows growth");
    const auto stats=w.statistics();
    check(stats.layer_biomass[3]==1 && stats.plant_diversity>0,"layer statistics");
    check(w.statistics({{0,0},{0,0}}).layer_biomass[3]==1,"regional statistics");
    check(w.harvest({0,0},eco::Stratum::canopy,0.4)==0.4,"layer harvest");
    check(w.stand({0,0},eco::Stratum::ground).species==grass,"ground intact");
    w.ignite({0,0}); w.step();
    check(w.stand({0,0},eco::Stratum::canopy).biomass<0.6,"fire affects upper vegetation");
}
void seeds_and_pollination() {
    eco::World w(config(2,1));
    eco::PlantSpecies p; p.stratum=eco::Stratum::shrub; p.seed_chance=1;
    p.pollinator_dependence=1; p.growth=0; p.water_need=0;
    auto flower=w.add_plant_species(p);
    w.plant({0,0},flower,0.7);
    w.step();
    check(w.stand({1,0},eco::Stratum::shrub).species==0,"pollinator dependence");
    eco::AnimalSpecies a; a.pollination=1; a.metabolism=0; a.thirst=0; a.browse_mask=0;
    auto pollinator=w.add_animal_species(a);
    w.spawn({0,0},pollinator); w.step();
    check(w.stand({1,0},eco::Stratum::shrub).species==flower,"pollination disperses");
    eco::World bank(config());
    p.seed_dormancy=0.1; p.pollinator_dependence=0;
    auto id=bank.add_plant_species(p);
    bank.seed({0,0},id,1);
    for(int n=0;n<100 && !bank.stand({0,0},eco::Stratum::shrub).species;++n)bank.step();
    check(bank.stand({0,0},eco::Stratum::shrub).species==id,"seed bank germination");
}
void hydrology() {
    auto c=config(); c.rainfall=0.2;
    eco::World w(c); w.set_terrain({0,0},0,0.2,0.5); w.set_soil({0,0},0.5,0,0.2);
    w.set_weather({1,1,-50}); w.step();
    check(w.cell({0,0}).snow>0,"snow accumulation");
    const auto before=w.cell({0,0}).snow+w.cell({0,0}).water+w.cell({0,0}).groundwater;
    w.set_weather({0,1,30}); w.step();
    const auto& cell=w.cell({0,0});
    check(cell.snow==0 && cell.groundwater>0 && cell.organic<0.2,"melt infiltration and mineralization");
    const auto after=cell.snow+cell.water+cell.groundwater;
    const auto& flux=w.hydrology();
    check(std::abs(after-before-flux.precipitation+flux.evaporation+flux.overflow)<1e-10,"water accounting");
}
void health_and_corridors() {
    eco::World w(config(2,1));
    w.set_barrier({1,0},1);
    eco::AnimalSpecies a; a.susceptibility=1; a.recovery=0.1;
    a.metabolism=0; a.thirst=0; a.maturity=100; a.lifespan=1000;
    auto species=w.add_animal_species(a);
    const auto first=w.spawn({0,0},species);
    for (int n=0;n<16;++n) w.spawn({0,0},species);
    w.infect(first,1);
    bool transmitted=false;
    for(int n=0;n<50;++n) {
        w.step();
        check(w.animals().size()==17,"animals survive infection");
        for (const auto& animal : w.animals()) {
            if (animal.id != first && animal.infection > 0) transmitted=true;
            check(animal.position.x==0,"barrier");
        }
    }
    check(transmitted,"local infection transmission");
    check(w.animal(first)->immunity>0,"recovery confers immunity");
}
void browsing_and_balance() {
    eco::World w(config());
    eco::PlantSpecies p; p.growth=0; p.seed_chance=0; p.water_need=0;
    auto grass=w.add_plant_species(p);
    p.stratum=eco::Stratum::shrub;
    auto shrub=w.add_plant_species(p);
    w.plant({0,0},grass,0.5); w.plant({0,0},shrub,0.5);
    eco::AnimalSpecies a; a.metabolism=0.1; a.thirst=0.1; a.browse_mask=2;
    const auto browser=w.add_animal_species(a); w.spawn({0,0},browser);
    const auto before=w.statistics().water;
    w.step();
    check(w.cell({0,0}).biomass==0.5 && w.stand({0,0},eco::Stratum::shrub).biomass<0.5,"layer browsing");
    check(std::abs(before-w.statistics().water-w.hydrology().drinking)<1e-12,"drinking balance");
    w.ignite({0,0});
    const auto water=w.statistics().water;
    w.step();
    const auto& flux=w.hydrology();
    check(std::abs(water-w.statistics().water-flux.drinking-flux.fire_loss-flux.plant_uptake)<1e-12,"fire and uptake balance");
}
void migration() {
    eco::World w(config(7,5));
    eco::AnimalSpecies a; a.migration=1; a.metabolism=0; a.thirst=0; a.browse_mask=0;
    auto species=w.add_animal_species(a);
    for (int y=0;y<4;++y) w.set_barrier({3,y},1);
    auto id=w.spawn({0,0},species);
    w.set_migration_route(species,{6,0},{0,0});
    for(int n=0;n<14;++n)w.step();
    check(w.animal(id)->position.x==6 && w.animal(id)->position.y==0,"migration detours around wall");
    std::istringstream input(save(w)); auto copy=eco::World::load(input);
    check(save(copy)==save(w) && copy.migration_routes().size()==1,"migration persistence");
    for(int n=0;n<182;++n){w.step();copy.step();}
    check(save(copy)==save(w),"migration replay");
    check(w.animal(id)->position.x==0 && w.animal(id)->position.y==0,"winter return");
    check(w.clear_migration_route(species) && !w.clear_migration_route(species),"route removal");
    w.set_migration_route(species,{6,0},{6,0});
    w.set_barrier({3,4},1);
    for(int n=0;n<20;++n)w.step();
    check(w.animal(id)->position.x<3,"unreachable destination cannot cross barrier");
    w.set_barrier({3,4},0);
    for(int n=0;n<20;++n)w.step();
    check(w.animal(id)->position.x==6 && w.animal(id)->position.y==0,"route recovers after corridor opens");
}
void persistence() {
    eco::World w(config(2,2));
    eco::PlantSpecies p; p.stratum=eco::Stratum::canopy; p.seed_dormancy=0.5;
    auto id=w.add_plant_species(p);
    w.plant({0,0},id,0.4); w.seed({1,1},id,0.8); w.set_soil({0,0},0.4,0.2,0.1);
    eco::AnimalSpecies a; a.susceptibility=0.7; a.recovery=0.03; a.browse_mask=8;
    auto animal=w.add_animal_species(a); auto individual=w.spawn({0,0},animal);
    w.infect(individual,0.4);
    std::istringstream input(save(w));
    auto copy=eco::World::load(input);
    check(save(copy)==save(w),"v4 round trip");
    for(int n=0;n<30;++n){w.step();copy.step();check(save(copy)==save(w),"v4 deterministic continuation");}
    std::istringstream legacy("ECO 3\n1 1 42 360 100 0 0 0\n5 42 1\n1 1 0\n0\n1\n0.04 0.03 0.02 1 0 40 1\n0\n0\n0 0.5 0.5 0 0.4 1 0 0\n0\nEND\n");
    auto old=eco::World::load(legacy);
    check(old.day()==5 && old.cell({0,0}).plant==1 && old.stand({0,0},eco::Stratum::canopy).species==0,"v3 migration");
    eco::World empty(config());
    auto v4=save(empty);
    v4.replace(4,1,"4");
    v4.erase(v4.rfind("0\nEND\n"),2);
    std::istringstream prior(v4);
    auto migrated=eco::World::load(prior);
    check(save(migrated)==save(empty) && migrated.migration_routes().empty(),"v4 migration");
}
}
int main() {
    try { layers(); seeds_and_pollination(); hydrology(); health_and_corridors(); browsing_and_balance(); migration(); persistence(); }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    std::cout<<"Expansion tests passed\n";
}
