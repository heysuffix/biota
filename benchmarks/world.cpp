#include <eco/world.hpp>
#include <chrono>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    const bool layered = argc > 1 && std::string(argv[1]) == "layered";
    eco::Config config;
    config.width = 512;
    config.height = 512;
    config.seed = 2026;
    config.animal_limit = 40000;
    eco::World world(config);
    eco::PlantSpecies vegetation;
    vegetation.seed_chance = 0.1;
    const auto plant = world.add_plant_species(vegetation);
    eco::Species shrub=0, tree=0;
    if (layered) {
        vegetation.stratum=eco::Stratum::shrub; vegetation.seed_dormancy=0.3;
        shrub=world.add_plant_species(vegetation);
        vegetation.stratum=eco::Stratum::canopy; vegetation.opacity=0.8; vegetation.root_depth=0.6;
        tree=world.add_plant_species(vegetation);
    }
    eco::AnimalSpecies grazer;
    grazer.metabolism = 0.012;
    grazer.thirst = 0.015;
    if (layered) { grazer.browse_mask=3; grazer.pollination=0.3; grazer.susceptibility=0.5; }
    const auto herbivore = world.add_animal_species(grazer);
    eco::AnimalSpecies hunter;
    hunter.diet = eco::Diet::carnivore;
    hunter.metabolism = 0.01;
    const auto predator = world.add_animal_species(hunter);
    for (int y = 0; y < config.height; ++y)
        for (int x = 0; x < config.width; ++x) {
            world.set_terrain({x,y}, y * 0.5, 0.8, 0.8);
            if ((x + y) % 2 == 0) world.plant({x,y}, plant, 0.6);
            if (layered) {
                world.set_soil({x,y},0.3,0.2,0.2);
                if ((x+y)%3==0) world.plant({x,y},shrub,0.4);
                if ((x+y)%4==0) world.plant({x,y},tree,0.8);
            }
        }
    for (int i = 0; i < 20000; ++i) {
        const int cell = (i * 37) % (config.width * config.height);
        world.spawn({cell % config.width, cell / config.width}, i % 20 ? herbivore : predator);
    }
    if (layered) world.infect(world.animals().at(1).id,0.8);
    const auto start = std::chrono::steady_clock::now();
    constexpr int ticks = 60;
    for (int i = 0; i < ticks; ++i) world.step();
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << (layered ? "layered " : "ground ") << "cells " << config.width * config.height << " initial animals 20000 ticks " << ticks
              << " elapsed seconds " << elapsed << " mean ms/tick " << elapsed * 1000 / ticks
              << " final animals " << world.animals().size() << '\n';
}
