#include <eco/ecosystem.hpp>
#include <eco/frame.hpp>
#include <stdexcept>
int main(){
    eco::landscape::Landscape land;
    land.insert({0,0},{});
    eco::ecosystem::Ecosystem world(std::move(land),8);
    world.step();
    auto bytes=eco::wire::encode(eco::wire::Kind::ecosystem,world.save());
    auto restored=eco::ecosystem::Ecosystem::load(std::string(eco::wire::decode(bytes,eco::wire::Kind::ecosystem)));
    if(restored.save()!=world.save()||restored.land().day()!=1)throw std::runtime_error("installed consumer roundtrip");
}
