#include <eco/land_native.h>
#include <eco/journal.hpp>
#include <memory>
#include <stdexcept>
#include <string>
namespace {
void check(bool b){if(!b)throw std::runtime_error(eco_land_error());}
using Handle=std::unique_ptr<eco_land,decltype(&eco_land_destroy)>;
std::string save(eco_land* w,uint64_t rev){
    uint64_t n=0;check(eco_land_save(w,rev,nullptr,0,&n)==ECO_OK);
    std::string s(static_cast<std::size_t>(n),'\0');check(eco_land_save(w,rev,s.data(),n,&n)==ECO_OK);return s;
}
}
int main(){
    using namespace eco::wire;
    eco_land_config c;eco_land_cell cell;eco_land* raw=nullptr;
    check(eco_land_default_config(&c)==ECO_OK);c.ignition=0;
    check(eco_land_create(&c,&raw)==ECO_OK);Handle a(raw,eco_land_destroy);
    check(eco_land_default_cell(&cell)==ECO_OK);cell.surface=100;
    check(eco_land_insert(a.get(),0,&cell)==ECO_OK);
    const auto initial=save(a.get(),1);
    check(eco_land_load(initial.data(),initial.size(),&raw)==ECO_OK);Handle b(raw,eco_land_destroy);
    uint64_t hash=0;check(eco_land_digest(a.get(),1,&hash)==ECO_OK);
    Journal j{hash,0,{{0,Operation::batch,{{0,0,0,0,50,0}}},{0,Operation::step,{}},{1,Operation::batch,{{1,0,0,0,20,0}}}}};
    auto invalid=j;invalid.records.back().commands[0].x=9;auto bad=encode_journal(invalid);
    check(eco_land_replay(a.get(),1,bad.data(),bad.size(),1)==ECO_NOT_FOUND);
    check(save(a.get(),1)==initial);
    const auto f=encode_journal(j);
    check(eco_land_replay(a.get(),1,f.data(),f.size(),4)==ECO_OK);
    eco_land_command water{0,0,0,0,50,0},nutrients{1,0,0,0,20,0};
    check(eco_land_apply(b.get(),0,&water,1)==ECO_OK);
    check(eco_land_step(b.get(),1,1)==ECO_OK);
    check(eco_land_apply(b.get(),2,&nutrients,1)==ECO_OK);
    check(save(a.get(),2)==save(b.get(),3));
    check(eco_land_replay(a.get(),2,f.data(),f.size(),1)==ECO_INVALID);
}
