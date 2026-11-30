#include <eco/ecosystem.hpp>
#include <eco/frame.hpp>
#include <eco/journal.hpp>
#include <cstdlib>
#include <optional>
#include <cstdint>
#include <string>
#include <string_view>

namespace {
using namespace eco;
template<class World> void check_world(std::string_view input){
    std::optional<World> world;
    try{world.emplace(World::load(std::string(input)));}
    catch(const std::invalid_argument&){return;}catch(const std::out_of_range&){return;}
    const auto canonical=world->save();
    auto restored=World::load(canonical);
    if(restored.save()!=canonical)std::abort();
}
}
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,std::size_t size){
    if(size>65536)return 0;
    std::string_view bytes(reinterpret_cast<const char*>(data),size);
    check_world<eco::landscape::Landscape>(bytes);
    check_world<eco::ecosystem::Ecosystem>(bytes);
    for(auto kind:{eco::wire::Kind::landscape,eco::wire::Kind::ecosystem}){
        std::string_view payload;
        try{payload=eco::wire::decode(bytes,kind,65536);}
        catch(const std::invalid_argument&){continue;}
        if(kind==eco::wire::Kind::landscape)check_world<eco::landscape::Landscape>(payload);
        else check_world<eco::ecosystem::Ecosystem>(payload);
    }
    return 0;
}
