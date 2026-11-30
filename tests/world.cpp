#include <eco/clock.hpp>
#include <eco/world.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
void check(bool condition, const char* description) {
    if (!condition) throw std::runtime_error(description);
}
template<class F> void rejects(F f) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error("invalid operation was accepted");
}
std::string snapshot(const eco::World& world) {
    std::ostringstream out;
    world.save(out);
    return out.str();
}
eco::World fixture() {
    eco::Config c;
    c.width = 16; c.height = 16; c.seed = 5; c.animal_limit = 400;
    eco::World w(c);
    eco::PlantSpecies p;
    p.seed_chance = 0.2;
    const auto plant = w.add_plant_species(p);
    eco::AnimalSpecies a;
    a.metabolism = 0.01; a.thirst = 0.01;
    const auto deer = w.add_animal_species(a);
    a.diet = eco::Diet::carnivore;
    const auto wolf = w.add_animal_species(a);
    for (int y = 0; y < c.height; ++y)
        for (int x = 0; x < c.width; ++x) {
            w.set_terrain({x, y}, x * 5.0, 0.8, 0.9);
            if ((x + y) % 2 == 0) w.plant({x, y}, plant, 0.5);
        }
    for (int i = 0; i < 40; ++i) w.spawn({i % 8, i / 8}, deer);
    for (int i = 0; i < 4; ++i) w.spawn({i, 0}, wolf);
    return w;
}
void invariants(const eco::World& w) {
    const auto in_unit = [](double v) { return std::isfinite(v) && v >= 0 && v <= 1; };
    const auto& cfg = w.config();
    for (int y = 0; y < cfg.height; ++y)
        for (int x = 0; x < cfg.width; ++x) {
            const auto& c = w.cell({x,y});
            check(in_unit(c.water) && in_unit(c.nutrients) && in_unit(c.biomass) && in_unit(c.litter), "cell bounds");
            check((c.plant == 0) == (c.biomass == 0), "plant identity");
        }
    eco::Id last = 0;
    for (const auto& a : w.animals()) {
        check(a.id > last && a.energy > 0 && a.hydration > 0 && in_unit(a.energy) && in_unit(a.hydration), "animal state");
        w.cell(a.position);
        last = a.id;
    }
    unsigned total = 0;
    for (auto n : w.statistics().population) total += n;
    check(total == w.animals().size() && total <= cfg.animal_limit, "population accounting");
}
void validation() {
    eco::Config c; c.width = 0;
    rejects([&] { eco::World w(c); });
    eco::World w;
    rejects([&] { w.cell({-1,0}); });
    rejects([&] { w.spawn({0,0}, 0); });
    rejects([&] { w.set_terrain({0,0}, 0, std::numeric_limits<double>::quiet_NaN(), 0); });
    eco::AnimalSpecies a; a.lifespan = a.maturity;
    rejects([&] { w.add_animal_species(a); });
    rejects([&] { eco::Clock clock(0); });
}
void replay() {
    auto a = fixture(), b = fixture();
    for (int day = 0; day < 180; ++day) {
        if (day == 30) { a.ignite({0,0}); b.ignite({0,0}); }
        a.step(); b.step();
        invariants(a);
        check(snapshot(a) == snapshot(b), "deterministic replay");
        if (day % 10 == 0) {
            std::istringstream in(snapshot(b));
            b = eco::World::load(in);
            check(snapshot(a) == snapshot(b), "round-trip state");
        }
    }
    const auto data = snapshot(a);
    std::istringstream truncated(data.substr(0, data.size() / 2));
    rejects([&] { eco::World::load(truncated); });
    std::istringstream trailing(data + "extra");
    rejects([&] { eco::World::load(trailing); });
    std::istringstream version("ECO 99");
    rejects([&] { eco::World::load(version); });
}
void ecology() {
    eco::Config c;
    c.width = 1; c.height = 1; c.rainfall = 0; c.evaporation = 0; c.fire_chance = 0;
    eco::World w(c);
    eco::PlantSpecies p; p.water_need = 0;
    const auto plant = w.add_plant_species(p);
    w.plant({0,0}, plant, 0.6);
    w.step();
    check(w.cell({0,0}).biomass > 0.6, "plant growth");
    const auto before = w.cell({0,0}).biomass;
    w.ignite({0,0}); w.step();
    check(w.cell({0,0}).biomass < before && w.cell({0,0}).fire == 2, "fire consumes plants");

    eco::World hunt(c);
    eco::AnimalSpecies prey; prey.metabolism = 0; prey.thirst = 0;
    auto h = hunt.add_animal_species(prey);
    eco::AnimalSpecies predator; predator.diet = eco::Diet::carnivore;
    predator.metabolism = 0.2; predator.attack_chance = 1; predator.thirst = 0;
    auto k = hunt.add_animal_species(predator);
    const auto victim = hunt.spawn({0,0}, h);
    const auto killer = hunt.spawn({0,0}, k);
    hunt.step();
    check(hunt.animals().size() == 1 && hunt.animals()[0].id == killer, "predation");
    check(hunt.cell({0,0}).litter > 0, "carcass nutrients");
    check(std::any_of(hunt.events().begin(), hunt.events().end(), [&](const eco::Event& e) {
        return e.kind == eco::EventKind::predation && e.subject == killer && e.other == victim;
    }), "predation event");
}
void vegetation_and_water() {
    eco::Config c; c.width = 2; c.height = 1; c.rainfall = 0; c.evaporation = 0; c.fire_chance = 0;
    eco::World w(c);
    eco::PlantSpecies strong;
    strong.growth = 0; strong.water_need = 0; strong.seed_chance = 1; strong.competitive_strength = 4;
    eco::PlantSpecies weak = strong;
    weak.seed_chance = 0; weak.competitive_strength = 0;
    const auto pioneer = w.add_plant_species(strong);
    const auto resident = w.add_plant_species(weak);
    w.set_terrain({0,0}, 100, 0.8, 0.5);
    w.set_terrain({1,0}, 0, 0.2, 0.5);
    w.plant({0,0}, pioneer, 0.6);
    w.plant({1,0}, resident, 0.01);
    w.step();
    check(w.cell({0,0}).water < 0.8 && w.cell({1,0}).water > 0.2, "downhill runoff");
    check(std::abs(w.statistics().water - 1) < 1e-12, "runoff balance");
    check(w.cell({1,0}).plant == pioneer && w.cell({1,0}).litter > 0, "vegetation succession");
    check(w.plant_species(pioneer).competitive_strength == 4, "species query");
}
void habitats() {
    eco::Config c; c.width = 2; c.height = 1; c.rainfall = 0; c.evaporation = 0.1; c.fire_chance = 0;
    eco::World w(c);
    eco::Biome wet; wet.evaporation_multiplier = 0; wet.temperature_offset = -5;
    auto id = w.add_biome(wet);
    w.set_biome({1,0}, id);
    w.step();
    check(w.cell({1,0}).water > w.cell({0,0}).water, "biome water balance");
    check(w.temperature({1,0}) < w.temperature({0,0}), "biome temperature");
    eco::AnimalSpecies prey; prey.metabolism = 0; prey.thirst = 0;
    auto p = w.add_animal_species(prey);
    eco::AnimalSpecies predator; predator.diet = eco::Diet::carnivore;
    auto h = w.add_animal_species(predator);
    w.set_predation(h,p,0);
    check(w.predation(h,p) == 0, "feeding rule");
    std::istringstream in(snapshot(w));
    auto restored = eco::World::load(in);
    check(snapshot(restored) == snapshot(w) && restored.predation(h,p) == 0, "habitat persistence");
}
void disturbances_and_commands() {
    eco::Config c; c.width = 1; c.height = 1; c.rainfall = 0.3; c.evaporation = 0.1; c.fire_chance = 0;
    eco::World w(c);
    eco::PlantSpecies p; p.water_need = 0.1;
    auto plant = w.add_plant_species(p);
    w.plant({0,0}, plant, 0.7);
    check(std::abs(w.harvest({0,0}, 0.2) - 0.2) < 1e-12, "harvest quantity");
    w.ignite({0,0});
    check(w.extinguish({0,0}) && !w.extinguish({0,0}), "extinguish");
    eco::Weather dry; dry.rainfall_multiplier = 0; dry.evaporation_multiplier = 4;
    w.set_weather(dry);
    for (int i = 0; i < 10; ++i) w.step();
    check(w.cell({0,0}).water == 0 && w.cell({0,0}).biomass < 0.5, "drought");
    const auto biomass = w.cell({0,0}).biomass;
    std::istringstream saved(snapshot(w));
    auto restored = eco::World::load(saved);
    check(restored.weather().rainfall_multiplier == 0, "weather persistence");
    eco::Weather wet; wet.rainfall_multiplier = 4; wet.evaporation_multiplier = 0;
    w.set_weather(wet);
    for (int i = 0; i < 20; ++i) w.step();
    check(w.cell({0,0}).biomass > biomass && w.cell({0,0}).water > 0, "drought recovery");
    eco::AnimalSpecies a; a.metabolism = 0; a.thirst = 0; a.maturity = 0; a.reproduction_chance = 1;
    auto species = w.add_animal_species(a);
    auto id = w.spawn({0,0}, species);
    w.spawn({0,0}, species);
    w.step();
    check(w.animals().size() > 2, "reproduction");
    auto frame = w.snapshot();
    check(w.remove_animal(id) && !w.remove_animal(id), "explicit removal");
    check(frame.animals.size() == w.animals().size() + 1 && frame.width == 1 && frame.height == 1, "independent snapshot");
    check(w.animal(id) == nullptr && w.animal(w.animals().front().id) != nullptr, "animal lookup");
    rejects([&] { w.harvest({0,0}, -1); });
    rejects([&] { eco::Weather bad; bad.rainfall_multiplier = -1; w.set_weather(bad); });
    auto malformed = snapshot(w);
    auto seed = malformed.find("1 1 1 ");
    check(seed != std::string::npos, "save header layout");
    malformed.replace(seed, 6, "1 1 -1 ");
    std::istringstream bad_save(malformed);
    rejects([&] { eco::World::load(bad_save); });
}
void test_clock() {
    auto w = fixture();
    eco::Clock timer(0.25, 2);
    unsigned observed = 0;
    check(timer.advance(w, 1.0, [&](const eco::World&) { ++observed; }) == 2, "catch-up cap");
    check(timer.advance(w, 0) == 2 && w.day() == 4 && observed == 2, "catch-up backlog");
    check(w.nearby({0,0}, 100).size() == w.animals().size(), "spatial query");
}
void stress() {
    eco::Config c; c.width = 128; c.height = 128; c.animal_limit = 2000;
    eco::World w(c);
    const auto p = w.add_plant_species({});
    eco::AnimalSpecies a; a.metabolism = 0.01; a.thirst = 0.01;
    const auto s = w.add_animal_species(a);
    for (int i = 0; i < 2000; ++i) {
        eco::Position pos{i % 128, i / 128};
        w.plant(pos, p, 0.8);
        w.spawn(pos, s);
    }
    for (int i = 0; i < 30; ++i) { w.step(); invariants(w); }
}
}
int main(int argc, char** argv) {
    struct Test { const char* name; void (*run)(); };
    const Test cases[] = {{"validation", validation}, {"replay", replay}, {"ecology", ecology},
        {"vegetation", vegetation_and_water}, {"habitats", habitats},
        {"disturbances", disturbances_and_commands}, {"clock", test_clock}, {"stress", stress}};
    try {
        bool ran = false;
        for (const auto& test : cases) {
            if (argc > 1 && std::string(argv[1]) != test.name) continue;
            test.run();
            ran = true;
            std::cout << test.name << " passed\n";
        }
        check(ran, "unknown test case");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
