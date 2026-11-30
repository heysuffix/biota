#pragma once
#include <eco/landscape.hpp>
#include <array>
#include <bitset>
#include <map>
#include <optional>
#include <filesystem>
#include <memory>

namespace eco::streaming {
using landscape::Coord;
using landscape::Cell;
using landscape::Amount;
constexpr int chunk_width=16;
constexpr std::size_t chunk_cells=chunk_width*chunk_width;
struct Address {Coord chunk;std::size_t offset;};
Address address(Coord cell) noexcept;
Coord global(Coord chunk,std::size_t offset);
class Chunk {
public:
    bool contains(std::size_t i) const {return present_.test(i);}
    std::size_t size() const noexcept{return present_.count();}
    void set(std::size_t i,Cell cell);
    Cell get(std::size_t i) const;
private:
    std::bitset<chunk_cells> present_;
    std::array<int,chunk_cells> elevation_{},temperature_{};
    std::array<unsigned,chunk_cells> rain_{},permeability_{},fire_{},fire_count_{};
    std::array<std::uint64_t,chunk_cells> last_burn_{};
    std::array<Amount,chunk_cells> surface_capacity_{},ground_capacity_{},surface_{},ground_{},snow_{},mineral_{},litter_c_{},litter_n_{};
    std::array<std::vector<landscape::Cohort>,chunk_cells> cohorts_;
    std::array<std::vector<landscape::SeedBank>,chunk_cells> seeds_;
};
class CoupledAtlas;
class Atlas {
public:
    class BoundedTick;
    explicit Atlas(landscape::Config config={});
    void register_species(landscape::Species species);
    void schedule_weather(landscape::WeatherRegion region);
    void insert(Coord position,Cell cell);
    std::optional<Cell> read(Coord position) const;
    std::map<Coord,Cell> read_chunk(Coord chunk) const;
    std::map<Coord,Cell> read_cells(const std::vector<Coord>& positions) const;
    void replace_cells(std::vector<std::pair<Coord,Cell>> cells);
    void unload(Coord chunk);
    void spill(Coord chunk,const std::filesystem::path& directory);
    void focus(const std::vector<Coord>& positions,std::size_t resident_budget,const std::filesystem::path& directory);
    void save_catalog(const std::filesystem::path& directory) const;
    static Atlas open_catalog(const std::filesystem::path& directory);
    static Atlas open_catalog(const std::filesystem::path& directory,const std::filesystem::path& scratch);
    bool disk_backed(Coord chunk) const noexcept;
    void load(Coord chunk);
    bool resident(Coord chunk)const noexcept{return hot_.count(chunk)!=0;}
    std::size_t resident_chunks()const noexcept{return hot_.size();}
    std::size_t stored_chunks()const noexcept{return hot_.size()+cold_.size();}
    std::size_t cell_count()const noexcept{return cell_count_;}
    std::vector<Coord> chunk_keys()const;
    std::uint64_t day()const noexcept{return day_;}
    std::vector<std::pair<Coord,Cell>> halo(Coord chunk)const;
    landscape::Totals totals()const;
    // All stored chunks advance through staged boundary exchanges.
    const landscape::Flux& flux()const noexcept{return flux_;}
    void step(unsigned workers=1);
    // Exact out-of-core tick; cold chunks must already be disk-backed.
    void step_bounded(const std::filesystem::path& directory,unsigned workers=1);
    BoundedTick begin_bounded(const std::filesystem::path& directory) const;
private:
    friend class CoupledAtlas;
    landscape::Config config_;
    std::uint64_t day_=0;
    std::size_t cell_count_=0;
    landscape::Flux flux_{};
    std::map<landscape::SpeciesId,landscape::Species> species_;
    std::map<unsigned,landscape::WeatherRegion> weather_;
    std::map<Coord,Chunk> hot_;
    struct DiskChunk;
    struct Cold {
        std::string bytes;
        std::shared_ptr<const DiskChunk> disk;
        std::string read() const;
    };
    std::map<Coord,Cold> cold_;
    static Cold store(std::string bytes,const std::filesystem::path& directory);
    landscape::Landscape empty(std::uint64_t day,std::size_t capacity=landscape::cell_limit)const;
    Chunk decode(Coord chunk,const std::string& checkpoint)const;
    std::string encode(Coord chunk,const Chunk& value,std::uint64_t day)const;
};
// An immutable source snapshot and a staged next day. Only finish publishes a result.
class Atlas::BoundedTick {
public:
    BoundedTick(const BoundedTick&)=delete;
    BoundedTick& operator=(const BoundedTick&)=delete;
    BoundedTick(BoundedTick&&)=delete;
    BoundedTick& operator=(BoundedTick&&)=delete;
    std::size_t remaining()const noexcept{return keys_.size()-cursor_;}
    std::size_t advance(std::size_t chunk_budget,unsigned workers=1);
    Atlas finish();
private:
    friend class Atlas;
    BoundedTick(const Atlas& source,const std::filesystem::path& directory);
    Atlas source_,next_;
    std::filesystem::path directory_;
    std::vector<Coord> keys_;
    std::size_t cursor_=0;
    bool failed_=false,finished_=false;
    landscape::Totals before_,after_;
    landscape::Flux ledger_;
};
}
