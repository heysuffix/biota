#include <eco/population.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <map>
#include <stdexcept>
#include <utility>
#include <locale>
#include <sstream>

namespace eco::fauna {
namespace {
constexpr auto min_position = std::int64_t(std::numeric_limits<std::int32_t>::min()) * units_per_cell;
constexpr auto max_position = (std::int64_t(std::numeric_limits<std::int32_t>::max()) + 1) * units_per_cell - 1;
constexpr auto max_travel = 64 * units_per_cell;
constexpr unsigned allele_min = 500, allele_max = 1500;

void require(bool ok, const char* message) {
    if (!ok) throw std::invalid_argument(message);
}
void validate(Position p) {
    require(p.x >= min_position && p.x <= max_position && p.y >= min_position && p.y <= max_position,
            "position outside signed tile range");
}
void validate(const Genome& genome) {
    for (const auto& pair : genome.alleles)
        for (auto allele : pair) require(allele >= allele_min && allele <= allele_max, "allele outside range");
}
void validate(const Animal& a) {
    validate(a.position); validate(a.genome);
    require(a.species && a.carbon && a.carbon <= resource_limit && a.nitrogen <= resource_limit &&
            a.energy <= resource_limit, "invalid animal stock or species");
}
std::int32_t floor_tile(std::int64_t v) noexcept {
    auto q = v / units_per_cell;
    if (v % units_per_cell < 0) --q;
    return static_cast<std::int32_t>(q);
}
std::uint64_t mix(std::uint64_t x) noexcept {
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}
}

struct Population::Pages {
    static constexpr std::size_t width=256, byte_limit=128*1024;
    using Records=std::map<std::uint32_t,Animal>;
    struct File {
        std::filesystem::path directory,path;
        std::size_t bytes=0;
        std::uint64_t hash=0;
        ~File(){std::error_code ec;if(!path.empty())std::filesystem::remove(path,ec);if(!directory.empty())std::filesystem::remove(directory,ec);}
    };
    struct Cached { Records records; bool dirty=false; std::uint64_t used=0; };
    std::filesystem::path scratch;
    std::size_t budget;
    mutable std::map<std::uint32_t,std::shared_ptr<const File>> disk;
    mutable std::map<std::uint32_t,Cached> cache;
    mutable std::uint64_t clock=0;
    PopulationTotals stocks;

    Pages(const std::filesystem::path& directory,std::size_t pages):scratch(std::filesystem::absolute(directory)),budget(pages){
        require(pages&&pages<=64&&std::filesystem::is_directory(scratch),"invalid population page budget or directory");
    }
    static std::uint64_t checksum(const std::string& bytes){std::uint64_t h=UINT64_C(14695981039346656037);for(unsigned char c:bytes){h^=c;h*=UINT64_C(1099511628211);}return h;}
    static std::string encode(std::uint32_t key,const Records& records){
        std::ostringstream out;out.imbue(std::locale::classic());out<<"ECO-ANIMALS 1 "<<key<<' '<<records.size()<<'\n';
        for(const auto& e:records){const auto& a=e.second;out<<e.first<<' '<<a.species<<' '<<a.position.x<<' '<<a.position.y<<' '<<a.carbon<<' '<<a.nitrogen<<' '<<a.energy<<' '<<a.age<<' '<<a.female<<' '<<a.mother.slot<<' '<<a.mother.generation<<' '<<a.father.slot<<' '<<a.father.generation;for(auto pair:a.genome.alleles)out<<' '<<pair[0]<<' '<<pair[1];out<<'\n';}
        return out.str();
    }
    Records read(std::uint32_t key)const{
        auto entry=disk.find(key);if(entry==disk.end())return {};
        const auto& f=*entry->second;require(std::filesystem::is_regular_file(f.path)&&!std::filesystem::is_symlink(f.path)&&std::filesystem::file_size(f.path)==f.bytes&&f.bytes<=byte_limit,"invalid animal page file");
        std::ifstream in(f.path,std::ios::binary);std::string bytes(f.bytes,'\0');in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));require(bool(in)&&in.peek()==std::char_traits<char>::eof()&&!in.bad()&&checksum(bytes)==f.hash,"animal page checksum");
        std::istringstream rows(bytes);rows.imbue(std::locale::classic());std::string magic;unsigned version=0,id=0;std::size_t count=0;
        require(bool(rows>>magic>>version>>id>>count)&&magic=="ECO-ANIMALS"&&version==1&&id==key&&count<=width,"invalid animal page header");
        Records records;
        for(std::size_t i=0;i<count;++i){Animal a;std::uint32_t slot=0;unsigned female=0;
            require(bool(rows>>slot>>a.species>>a.position.x>>a.position.y>>a.carbon>>a.nitrogen>>a.energy>>a.age>>female>>a.mother.slot>>a.mother.generation>>a.father.slot>>a.father.generation)&&slot/width==key&&female<=1,"invalid animal page record");
            a.female=female!=0;for(auto& p:a.genome.alleles)require(bool(rows>>p[0]>>p[1]),"invalid animal page alleles");validate(a);require(records.emplace(slot,a).second,"duplicate animal page slot");
        }
        require(encode(key,records)==bytes,"noncanonical animal page");return records;
    }
    std::shared_ptr<const File> store(std::uint32_t key,const Records& records)const{
        const auto bytes=encode(key,records);require(bytes.size()<=byte_limit,"animal page size");static std::atomic<std::uint64_t> serial{0};auto f=std::make_shared<File>();
        for(unsigned i=0;i<128;++i){auto p=scratch/("eco-fauna-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(serial.fetch_add(1)));if(std::filesystem::create_directory(p)){f->directory=std::move(p);break;}}
        require(!f->directory.empty(),"cannot reserve animal page");f->path=f->directory/"page.eco";f->bytes=bytes.size();f->hash=checksum(bytes);
        std::ofstream out(f->path,std::ios::binary|std::ios::trunc);require(bool(out),"cannot open animal page");out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));out.close();require(bool(out),"cannot write animal page");return f;
    }
    void flush(std::uint32_t key,Cached& page)const{
        if(!page.dirty)return;
        if(page.records.empty())disk.erase(key);else disk.insert_or_assign(key,store(key,page.records));
        page.dirty=false;
    }
    void flush_all()const{for(auto& e:cache)flush(e.first,e.second);}
    Cached& touch(std::uint32_t key)const{
        auto found=cache.find(key);if(found!=cache.end()){found->second.used=++clock;return found->second;}
        if(cache.size()==budget){auto oldest=std::min_element(cache.begin(),cache.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});flush(oldest->first,oldest->second);cache.erase(oldest);}
        return cache.emplace(key,Cached{read(key),false,++clock}).first->second;
    }
    Animal get(std::uint32_t slot)const{return touch(slot/width).records.at(slot);}
    void add(const Animal& a){stocks.carbon+=a.carbon;stocks.nitrogen+=a.nitrogen;stocks.energy+=a.energy;}
    void subtract(const Animal& a){stocks.carbon-=a.carbon;stocks.nitrogen-=a.nitrogen;stocks.energy-=a.energy;}
    void put(std::uint32_t slot,const Animal& a){auto& p=touch(slot/width);auto old=p.records.find(slot);if(old==p.records.end())p.records.emplace(slot,a);else{subtract(old->second);old->second=a;}add(a);p.dirty=true;}
    void erase(std::uint32_t slot){auto& p=touch(slot/width);auto old=p.records.find(slot);require(old!=p.records.end(),"missing animal page slot");subtract(old->second);p.records.erase(old);p.dirty=true;}
    std::shared_ptr<Pages> clone()const{flush_all();auto result=std::make_shared<Pages>(scratch,budget);result->disk=disk;result->stocks=stocks;return result;}
};

Tile tile_at(Position position) {
    validate(position);
    return {floor_tile(position.x), floor_tile(position.y)};
}

bool clear_segment(Position start, Position end, const Passable& passable) {
    auto tile = tile_at(start);
    const auto target = tile_at(end);
    require(static_cast<bool>(passable), "missing passability query");
    const auto dx = end.x - start.x, dy = end.y - start.y;
    const auto ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    require(ax <= max_travel && ay <= max_travel, "movement exceeds daily sweep limit");
    if (!passable(tile)) return false;
    const int sx = (dx > 0) - (dx < 0), sy = (dy > 0) - (dy < 0);
    auto nx = sx > 0 ? (std::int64_t(tile.x) + 1) * units_per_cell - start.x
                     : start.x - std::int64_t(tile.x) * units_per_cell;
    auto ny = sy > 0 ? (std::int64_t(tile.y) + 1) * units_per_cell - start.y
                     : start.y - std::int64_t(tile.y) * units_per_cell;
    while (tile.x != target.x || tile.y != target.y) {
        const bool x_left = tile.x != target.x, y_left = tile.y != target.y;
        const auto tx = nx * ay, ty = ny * ax;
        const bool cross_x = x_left && (!y_left || tx <= ty);
        const bool cross_y = y_left && (!x_left || ty <= tx);
        if (cross_x && cross_y) {
            if (!passable({static_cast<std::int32_t>(tile.x + sx), tile.y}) ||
                !passable({tile.x, static_cast<std::int32_t>(tile.y + sy)})) return false;
        }
        if (cross_x) { tile.x += sx; nx += units_per_cell; }
        if (cross_y) { tile.y += sy; ny += units_per_cell; }
        if (!passable(tile)) return false;
    }
    return true;
}

std::uint16_t expression(const Genome& genome, std::size_t trait) {
    validate(genome);
    const auto& pair = genome.alleles.at(trait);
    return static_cast<std::uint16_t>((unsigned(pair[0]) + pair[1]) / 2);
}
Genome inherit(const Genome& mother, const Genome& father, std::uint64_t seed,
               std::uint64_t birth_key, unsigned mutation_per_mille, unsigned mutation_span) {
    validate(mother); validate(father);
    require(mutation_per_mille <= 1000 && mutation_span <= 1000, "invalid mutation parameters");
    Genome child;
    const auto key = mix(seed ^ mix(birth_key));
    for (std::size_t i = 0; i < child.alleles.size(); ++i) {
        for (unsigned parent = 0; parent < 2; ++parent) {
            const auto& source = parent ? father : mother;
            const auto r = mix(key ^ (i * 2 + parent));
            int value = source.alleles[i][r & 1];
            if (mix(r) % 1000 < mutation_per_mille) {
                const int delta = int(mix(r ^ UINT64_C(0xd1b54a32d192ed03)) % (2 * mutation_span + 1)) - int(mutation_span);
                value = std::clamp(value + delta, int(allele_min), int(allele_max));
            }
            child.alleles[i][parent] = static_cast<std::uint16_t>(value);
        }
    }
    return child;
}

Population::Population(std::size_t capacity):Population(capacity,true) {}
Population::Population(std::size_t capacity,bool resident) : capacity_(capacity) {
    require(capacity > 0 && capacity <= population_limit, "invalid population capacity");
    slots_.reserve(capacity); free_.reserve(capacity); owners_.reserve(capacity);
    if(!resident)return;
    species_.reserve(capacity); age_.reserve(capacity); positions_.reserve(capacity);
    carbon_.reserve(capacity); nitrogen_.reserve(capacity); energy_.reserve(capacity);
    female_.reserve(capacity); mothers_.reserve(capacity); fathers_.reserve(capacity); genomes_.reserve(capacity);
}
Population Population::clone() const {
    Population result(capacity_,!pages_);
    result.slots_=slots_; result.free_=free_; result.owners_=owners_;
    if(pages_){result.pages_=pages_->clone();return result;}
    result.species_=species_; result.age_=age_; result.positions_=positions_;
    result.carbon_=carbon_; result.nitrogen_=nitrogen_; result.energy_=energy_;
    result.female_=female_; result.mothers_=mothers_; result.fathers_=fathers_; result.genomes_=genomes_;
    return result;
}
void Population::page_to_disk(const std::filesystem::path& directory,std::size_t cache_pages){
    auto storage=std::make_shared<Pages>(directory,cache_pages);
    for(auto h:handles())storage->put(h.slot,get(h));
    storage->flush_all();
    Population next(capacity_,false);next.slots_=slots_;next.free_=free_;next.owners_=owners_;next.pages_=std::move(storage);*this=std::move(next);
}
void Population::make_resident(){
    if(!pages_)return;
    Population next(capacity_);next.slots_=slots_;next.free_=free_;next.owners_=owners_;
    for(auto h:owners_)next.append(get(h));
    *this=std::move(next);
}
void Population::flush_pages()const{if(pages_)pages_->flush_all();}
std::size_t Population::cached_pages()const noexcept{return pages_?pages_->cache.size():0;}
void Population::append(const Animal& a){
    species_.push_back(a.species);age_.push_back(a.age);positions_.push_back(a.position);
    carbon_.push_back(a.carbon);nitrogen_.push_back(a.nitrogen);energy_.push_back(a.energy);
    female_.push_back(a.female);mothers_.push_back(a.mother);fathers_.push_back(a.father);genomes_.push_back(a.genome);
}
std::string Population::state_image() const {
    std::ostringstream out;out.imbue(std::locale::classic());
    out<<capacity_<<' '<<slots_.size()<<' '<<free_.size()<<'\n';
    for(const auto& slot:slots_)out<<slot.generation<<' '<<(slot.dense!=no_slot)<<'\n';
    for(auto slot:free_)out<<slot<<' ';
    out<<'\n';
    for(auto h:handles()) {
        auto a=get(h);out<<h.slot<<' '<<h.generation<<' '<<a.species<<' '<<a.position.x<<' '<<a.position.y<<' '<<a.carbon<<' '<<a.nitrogen<<' '<<a.energy<<' '<<a.age<<' '<<a.female<<' '<<a.mother.slot<<' '<<a.mother.generation<<' '<<a.father.slot<<' '<<a.father.generation;
        for(auto pair:a.genome.alleles)out<<' '<<pair[0]<<' '<<pair[1];
        out<<'\n';
    }
    return out.str();
}
bool Population::contains(Handle h) const noexcept {
    return h.slot < slots_.size() && slots_[h.slot].generation == h.generation && slots_[h.slot].dense != no_slot;
}
std::size_t Population::index(Handle h) const {
    if (!contains(h)) throw std::out_of_range("stale animal handle");
    return slots_[h.slot].dense;
}
void Population::write(std::size_t i, const Animal& a) noexcept {
    species_[i] = a.species; positions_[i] = a.position; carbon_[i] = a.carbon;
    nitrogen_[i] = a.nitrogen; energy_[i] = a.energy; age_[i] = a.age; female_[i] = a.female;
    mothers_[i] = a.mother; fathers_[i] = a.father; genomes_[i] = a.genome;
}
Handle Population::spawn(const Animal& a) {
    validate(a);
    if (free_.empty() && slots_.size() == capacity_) throw std::length_error("population capacity exhausted");
    const auto slot=free_.empty()?static_cast<std::uint32_t>(slots_.size()):free_.back();
    if(pages_)pages_->put(slot,a);
    if(free_.empty())slots_.push_back({});else free_.pop_back();
    const Handle h{slot,slots_[slot].generation};
    slots_[slot].dense=static_cast<std::uint32_t>(size());owners_.push_back(h);
    if(!pages_)append(a);
    return h;
}
Animal Population::get(Handle h) const {
    const auto i = index(h);
    if(pages_)return pages_->get(h.slot);
    return {species_[i], positions_[i], carbon_[i], nitrogen_[i], energy_[i], age_[i],
            female_[i] != 0, mothers_[i], fathers_[i], genomes_[i]};
}
void Population::update(Handle h, const Animal& a) {
    const auto i = index(h); validate(a);
    const auto old=get(h);
    require(a.species==old.species&&a.mother==old.mother&&a.father==old.father,"immutable animal identity");
    require(a.position.x==old.position.x&&a.position.y==old.position.y&&a.female==old.female&&a.genome.alleles==old.genome.alleles,"immutable position, sex or genome in stock update");
    if(pages_)pages_->put(h.slot,a);else write(i,a);
}
bool Population::erase(Handle h) {
    if (!contains(h)) return false;
    auto& slot = slots_[h.slot];
    const auto i = slot.dense;
    const auto last = size() - 1;
    if(pages_)pages_->erase(h.slot);
    if (i != last) {
        const auto moved = owners_[last];
        if(!pages_)write(i,get(moved));
        owners_[i]=moved;
        slots_[moved.slot].dense = i;
    }
    owners_.pop_back();
    if(!pages_){species_.pop_back(); age_.pop_back(); positions_.pop_back();
    carbon_.pop_back(); nitrogen_.pop_back(); energy_.pop_back(); female_.pop_back();
    mothers_.pop_back(); fathers_.pop_back(); genomes_.pop_back();}
    slot.dense = no_slot;
    if (slot.generation != std::numeric_limits<std::uint32_t>::max()) {
        ++slot.generation; free_.push_back(h.slot);
    }
    return true;
}
bool Population::move(Handle h, Position destination, const Passable& passable) {
    const auto origin=get(h).position;
    if (!clear_segment(origin, destination, passable)) return false;
    const auto current=index(h);auto animal=get(h);
    if(animal.position.x!=origin.x||animal.position.y!=origin.y)throw std::logic_error("animal moved during passability query");
    animal.position=destination;
    if(pages_)pages_->put(h.slot,animal);else positions_[current]=destination;
    return true;
}
std::vector<Handle> Population::handles() const {
    auto result = owners_;
    std::sort(result.begin(), result.end());
    return result;
}
PopulationTotals Population::totals() const noexcept {
    if(pages_)return pages_->stocks;
    PopulationTotals result;
    for (std::size_t i = 0; i < size(); ++i) {
        result.carbon += carbon_[i]; result.nitrogen += nitrogen_[i]; result.energy += energy_[i];
    }
    return result;
}

} // namespace eco::fauna
