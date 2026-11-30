#include <eco/world.hpp>
#include <iostream>
#include <sstream>

int main() {
    eco::Config config;
    config.width = 48;
    config.height = 48;
    config.seed = 721;
    eco::World world(config);
    eco::PlantSpecies grass;
    grass.seed_chance = 0.15;
    const auto vegetation = world.add_plant_species(grass);
    eco::AnimalSpecies deer;
    deer.food_gain = 0.6;
    const auto herbivore = world.add_animal_species(deer);
    eco::AnimalSpecies wolf;
    wolf.diet = eco::Diet::carnivore;
    wolf.metabolism = 0.018;
    wolf.food_gain = 0.8;
    const auto predator = world.add_animal_species(wolf);
    for (int y = 0; y < config.height; ++y)
        for (int x = 0; x < config.width; ++x) {
            world.set_terrain({x, y}, x * 4.0 + y, 0.7, 0.8);
            if ((x + y) % 3 == 0) world.plant({x, y}, vegetation, 0.6);
        }
    for (int i = 0; i < 80; ++i) world.spawn({i % 12 + 10, i / 12 + 10}, herbivore);
    for (int i = 0; i < 8; ++i) world.spawn({i + 12, 12}, predator);
    for (int day = 0; day < 365; ++day) {
        world.step();
        if (day == 89) world.ignite({15, 15});
        if ((day + 1) % 30 == 0) {
            const auto s = world.statistics();
            std::cout << "day " << s.day << " biomass " << s.biomass
                      << " deer " << s.population[0] << " wolves " << s.population[1] << '\n';
        }
    }
    std::stringstream save;
    world.save(save);
    auto restored = eco::World::load(save);
    return restored.day() == world.day() ? 0 : 1;
}
