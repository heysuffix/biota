#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <filesystem>
#include <memory>
#include <limits>
#include <string>
#include <vector>

namespace eco::fauna {

constexpr std::int64_t units_per_cell = 1024;
constexpr std::uint32_t no_slot = std::numeric_limits<std::uint32_t>::max();
constexpr std::size_t population_limit = 1'000'000;
constexpr std::uint64_t resource_limit = 1'000'000'000;

struct Handle {
    std::uint32_t slot = no_slot, generation = 0;
    friend bool operator==(Handle a, Handle b) noexcept {
        return a.slot == b.slot && a.generation == b.generation;
    }
    friend bool operator<(Handle a, Handle b) noexcept {
        return a.slot < b.slot || (a.slot == b.slot && a.generation < b.generation);
    }
};
struct Position { std::int64_t x = 0, y = 0; };
struct Tile { std::int32_t x = 0, y = 0; };
using Passable = std::function<bool(Tile)>;

struct Genome {
    // Two alleles for each of six quantitative traits, measured in per-mille units.
    std::array<std::array<std::uint16_t, 2>, 6> alleles{{
        {{1000,1000}}, {{1000,1000}}, {{1000,1000}},
        {{1000,1000}}, {{1000,1000}}, {{1000,1000}}
    }};
};
struct Animal {
    std::uint32_t species = 0;
    Position position;
    std::uint64_t carbon = 0, nitrogen = 0, energy = 0;
    std::uint32_t age = 0;
    bool female = false;
    Handle mother, father;
    Genome genome;
};
struct PopulationTotals { std::uint64_t carbon = 0, nitrogen = 0, energy = 0; };

Tile tile_at(Position position);
bool clear_segment(Position start, Position end, const Passable& passable);
std::uint16_t expression(const Genome& genome, std::size_t trait);
Genome inherit(const Genome& mother, const Genome& father, std::uint64_t seed,
               std::uint64_t birth_key, unsigned mutation_per_mille, unsigned mutation_span);

class Population {
public:
    explicit Population(std::size_t capacity = 4096);
    Population(const Population&) = delete;
    Population& operator=(const Population&) = delete;
    Population(Population&&) noexcept = default;
    Population& operator=(Population&&) noexcept = default;
    Population clone() const;
    void page_to_disk(const std::filesystem::path& directory,std::size_t cache_pages=8);
    void make_resident();
    void flush_pages() const;
    bool paged() const noexcept {return bool(pages_);}
    std::size_t cached_pages() const noexcept;
    std::string state_image() const;
    static Population restore(const std::string& image);
    std::size_t size() const noexcept { return owners_.size(); }
    std::size_t capacity() const noexcept { return capacity_; }
    bool contains(Handle handle) const noexcept;
    Handle spawn(const Animal& animal);
    bool erase(Handle handle);
    Animal get(Handle handle) const;
    void update(Handle handle, const Animal& animal);
    bool move(Handle handle, Position destination, const Passable& passable);
    std::vector<Handle> handles() const;
    PopulationTotals totals() const noexcept;
private:
    struct Pages;
    std::shared_ptr<Pages> pages_;
    Population(std::size_t capacity,bool resident);
    void append(const Animal& animal);
    struct Slot { std::uint32_t generation = 1, dense = no_slot; };
    std::size_t capacity_;
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_;
    std::vector<Handle> owners_;
    std::vector<std::uint32_t> species_, age_;
    std::vector<Position> positions_;
    std::vector<std::uint64_t> carbon_, nitrogen_, energy_;
    std::vector<std::uint8_t> female_;
    std::vector<Handle> mothers_, fathers_;
    std::vector<Genome> genomes_;
    std::size_t index(Handle handle) const;
    void write(std::size_t i, const Animal& animal) noexcept;
};

} // namespace eco::fauna
