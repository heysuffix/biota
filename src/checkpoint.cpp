#include <eco/ecosystem.hpp>

#include <charconv>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace {
constexpr std::size_t max_bytes = 1024ull * 1024 * 1024;
void require(bool condition, const char* message) {
    if (!condition) throw std::invalid_argument(message);
}
class Reader {
public:
    explicit Reader(std::string_view input) : input_(input) {}
    bool empty() {
        while (!input_.empty() && (input_.front() == ' ' || input_.front() == '\n')) input_.remove_prefix(1);
        return input_.empty();
    }
    std::string_view token() {
        require(!empty(), "missing checkpoint field");
        auto n = input_.find_first_of(" \n");
        auto result = input_.substr(0, n);
        input_.remove_prefix(result.size());
        return result;
    }
    template<class T> void number(T& value) {
        auto t = token();
        auto r = std::from_chars(t.data(), t.data() + t.size(), value);
        require(r.ec == std::errc{} && r.ptr == t.data() + t.size(), "invalid checkpoint number");
    }
    template<class... T> void read(T&... values) { (number(values), ...); }
private:
    std::string_view input_;
};
std::uint64_t checksum(std::string_view bytes) noexcept {
    std::uint64_t result = UINT64_C(14695981039346656037);
    for (unsigned char c : bytes) { result ^= c; result *= UINT64_C(1099511628211); }
    return result;
}
}

namespace eco::fauna {
Population Population::restore(const std::string& image) {
    require(image.size() <= max_bytes, "population checkpoint size");
    Reader in(image);
    std::size_t capacity=0, slots=0, free=0;
    in.read(capacity, slots, free);
    require(capacity && capacity <= population_limit && slots <= capacity && free <= slots, "population checkpoint bounds");
    Population result(capacity);
    std::vector<bool> active(slots), available(slots);
    result.slots_.resize(slots);
    std::size_t live = 0;
    for (std::size_t i = 0; i < slots; ++i) {
        unsigned occupied=0;
        in.read(result.slots_[i].generation, occupied);
        require(result.slots_[i].generation && occupied <= 1, "invalid slot record");
        active[i] = occupied != 0;
        live += occupied;
    }
    for (std::size_t i = 0; i < free; ++i) {
        std::uint32_t slot=0;
        in.read(slot);
        require(slot < slots && !active[slot] && !available[slot] && result.slots_[slot].generation > 1, "invalid free slot");
        available[slot] = true;
        result.free_.push_back(slot);
    }
    for (std::size_t i = 0; i < slots; ++i)
        require(active[i] || available[i] || result.slots_[i].generation == UINT32_MAX, "missing free slot");
    // Rebuild the dense storage in canonical handle order without recycling saved slots.
    Population dense(capacity);
    for (std::size_t i = 0; i < live; ++i) {
        Handle h;
        Animal a;
        unsigned female=0;
        in.read(h.slot, h.generation, a.species, a.position.x, a.position.y, a.carbon, a.nitrogen,
                a.energy, a.age, female, a.mother.slot, a.mother.generation, a.father.slot, a.father.generation);
        require(h.slot < slots && active[h.slot] && result.slots_[h.slot].generation == h.generation && female <= 1, "invalid live handle");
        a.female = female != 0;
        for (auto& pair : a.genome.alleles) in.read(pair[0], pair[1]);
        dense.spawn(a);
        active[h.slot] = false;
        result.slots_[h.slot].dense = static_cast<std::uint32_t>(i);
        dense.owners_.back() = h;
    }
    result.owners_.swap(dense.owners_); result.species_.swap(dense.species_); result.age_.swap(dense.age_);
    result.positions_.swap(dense.positions_); result.carbon_.swap(dense.carbon_); result.nitrogen_.swap(dense.nitrogen_);
    result.energy_.swap(dense.energy_); result.female_.swap(dense.female_); result.mothers_.swap(dense.mothers_);
    result.fathers_.swap(dense.fathers_); result.genomes_.swap(dense.genomes_);
    require(in.empty() && result.state_image() == image, "noncanonical population checkpoint");
    return result;
}
}

namespace eco::ecosystem {
std::string Ecosystem::save() const {
    const auto land = land_.save();
    const auto population = animals_.state_image();
    auto body = state_image();
    require(body.size() <= max_bytes - 128, "ecosystem checkpoint size");
    std::ostringstream header;
    header.imbue(std::locale::classic());
    unsigned version=1;
    for(const auto& e:species_){const auto& s=e.second;if(s.gestation_days||s.juvenile_food!=1000||s.juvenile_metabolism!=1000||s.memory_days)version=2;}
    header << "ECO-SYSTEM " << version << ' ' << land.size() << ' ' << population.size() << ' ' << body.size() << ' ' << checksum(body) << '\n';
    return header.str() + body;
}
Ecosystem Ecosystem::load(const std::string& image) {return load(image,landscape::cell_limit);}
Ecosystem Ecosystem::load(const std::string& image,std::size_t terrain_capacity) {
    require(image.size() <= max_bytes, "ecosystem checkpoint size");
    const auto end = image.find('\n');
    require(end != std::string::npos && end <= 127, "invalid ecosystem checkpoint header");
    Reader header(std::string_view(image).substr(0, end));
    require(header.token() == "ECO-SYSTEM", "invalid ecosystem checkpoint magic");
    unsigned version=0;
    std::size_t land_size=0, population_size=0, body_size=0;
    std::uint64_t digest=0;
    header.read(version, land_size, population_size, body_size, digest);
    require((version == 1 || version == 2) && header.empty() && body_size == image.size() - end - 1 && land_size <= body_size && population_size <= body_size - land_size, "invalid ecosystem checkpoint framing");
    const auto body = std::string_view(image).substr(end + 1);
    require(checksum(body) == digest, "ecosystem checkpoint checksum");
    auto land = landscape::Landscape::load(std::string(body.substr(0, land_size)),terrain_capacity);
    auto animals = fauna::Population::restore(std::string(body.substr(land_size, population_size)));
    Ecosystem result(std::move(land), 1);
    result.animals_ = std::move(animals);
    auto metadata = body.substr(land_size + population_size);
    while (!metadata.empty()) {
        auto newline = metadata.find('\n');
        require(newline != std::string_view::npos && newline <= 4096, "invalid ecosystem record");
        Reader row(metadata.substr(0, newline));
        metadata.remove_prefix(newline + 1);
        const auto tag = row.token();
        if (tag == "S") {
            Species s;
            row.read(s.id, s.food, s.metabolism, s.thirst, s.body_capacity, s.offspring, s.maturity,
                     s.lifespan, s.breeding, s.mutation, s.browse_mask, s.assimilation, s.social, s.prey);
            result.register_species(s);
        } else if (tag == "T") {
            std::uint32_t id=0;unsigned gestation=0,food=0,metabolism=0,memory=0;
            row.read(id,gestation,food,metabolism,memory);
            require(version==2&&result.species_.count(id)&&gestation<=10000&&food<=2000&&metabolism<=2000&&memory<=10000,"invalid extended species traits");
            auto& s=result.species_.at(id);s.gestation_days=gestation;s.juvenile_food=food;s.juvenile_metabolism=metabolism;s.memory_days=memory;
        } else if (tag == "I") {
            Strain s;
            row.read(s.id, s.transmission, s.recovery, s.immunity_days, s.virulence, s.shedding, s.decay, s.environmental);
            result.register_strain(s);
        } else if (tag == "A") {
            Handle h; State state; unsigned memory;
            row.read(h.slot, h.generation, state.group.slot, state.group.generation, memory);
            require(result.animals_.contains(h) && memory <= 1, "invalid animal state handle");
            if (memory) { Coord p; row.read(p.x, p.y); require(result.land_.cells().count(p), "invalid animal memory"); state.memory = p; }
            while (!row.empty()) {
                std::uint32_t id; Infection i;
                row.read(id, i.remaining, i.immune);
                auto strain = result.strains_.find(id);
                require(strain != result.strains_.end() && i.remaining <= strain->second.recovery && i.immune <= strain->second.immunity_days && !(i.remaining && i.immune), "invalid infection state");
                require(state.infections.emplace(id, i).second, "duplicate infection");
            }
            require(result.states_.emplace(h, std::move(state)), "duplicate animal state");
        } else if (tag == "M") {
            Handle h;MemorySite m;
            row.read(h.slot,h.generation,m.position.x,m.position.y,m.day,m.quality);
            require(version==2&&result.states_.count(h)&&result.land_.cells().count(m.position)&&m.day<=result.land_.day()&&m.quality<=10000,"invalid remembered site");
            auto state=result.states_.at(h);const auto duration=result.species_.at(result.animals_.get(h).species).memory_days;
            require(duration&&state.memories.size()<4&&result.land_.day()-m.day<duration&&(state.memories.empty()||state.memories.back().position<m.position),"invalid memory history");
            state.memories.push_back(m);result.states_.put(h,std::move(state));
        } else if (tag == "G") {
            Handle h;Pregnancy p;unsigned female=0;
            row.read(h.slot,h.generation,p.due,p.father.slot,p.father.generation,p.carbon,p.nitrogen,female);
            require(version==2&&result.states_.count(h)&&female<=1&&p.father.slot!=fauna::no_slot&&p.father.generation&&!(p.father==h),"invalid gestation record");
            auto a=result.animals_.get(h);const auto& s=result.species_.at(a.species);
            require(a.female&&s.gestation_days&&p.due&&p.carbon==s.offspring&&p.nitrogen<=fauna::resource_limit&&(p.due<=result.land_.day()||p.due-result.land_.day()<=s.gestation_days)&&!result.states_.at(h).pregnancy,"invalid gestation state");
            p.female=female!=0;
            for(auto& pair:p.genome.alleles){row.read(pair[0],pair[1]);require(pair[0]>=500&&pair[0]<=1500&&pair[1]>=500&&pair[1]<=1500,"invalid gestation genome");}
            auto state=result.states_.at(h);state.pregnancy=p;result.states_.put(h,std::move(state));
        } else if (tag == "P") {
            Coord p; std::uint32_t id; Amount value;
            row.read(p.x, p.y, id, value);
            require(result.land_.cells().count(p) && result.strains_.count(id) && value <= fauna::resource_limit, "invalid pathogen reservoir");
            require(result.reservoirs_[p].emplace(id, value).second, "duplicate pathogen reservoir");
        } else if (tag == "B") {
            Coord p; unsigned cost;
            row.read(p.x, p.y, cost); result.set_barrier(p, cost);
        } else if (tag == "R") {
            std::uint32_t species; Coord summer, winter;
            row.read(species, summer.x, summer.y, winter.x, winter.y); result.set_route(species, summer, winter);
        } else if (tag == "W") {
            aquatic::BodyId id; aquatic::Body b;
            row.read(id, b.capacity, b.water, b.oxygen, b.mineral_n);
            for (auto* stock : {&b.producer, &b.grazer, &b.predator, &b.detritus}) row.read(stock->carbon, stock->nitrogen);
            row.read(b.production, b.grazing, b.hunting, b.respiration, b.aeration); result.add_water_body(id, b);
        } else if (tag == "L") {
            aquatic::Link link; row.read(link.source, link.target, link.fraction); result.connect_water(link);
        } else if (tag == "E") {
            Coord p; aquatic::BodyId id; unsigned fraction;
            row.read(p.x, p.y, id, fraction); result.set_water_port(p, id, fraction);
        } else throw std::invalid_argument("unknown ecosystem checkpoint record");
        require(row.empty(), "extra ecosystem checkpoint fields");
    }
    require(result.states_.size() == result.animals_.size(), "missing animal state");
    for (auto h : result.animals_.handles()) {
        auto a = result.animals_.get(h);
        auto s = result.species_.find(a.species);
        auto p = fauna::tile_at(a.position);
        require(s != result.species_.end() && a.carbon <= s->second.body_capacity && a.age < s->second.lifespan && result.land_.cells().count({p.x,p.y}), "invalid restored animal");
    }
    require(result.save() == image, "noncanonical ecosystem checkpoint");
    return result;
}
}
