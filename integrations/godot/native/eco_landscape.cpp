#include "eco_landscape.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <limits>
#include <string>
#include <vector>

namespace godot {
namespace {
constexpr uint64_t max_frame=256u*1024u*1024u+24u;
String decimal(uint64_t v){return String(std::to_string(v).c_str());}
}
EcoNativeLandscape::~EcoNativeLandscape(){reset();}
void EcoNativeLandscape::_bind_methods(){
    ClassDB::bind_method(D_METHOD("load_checkpoint","frame"),&EcoNativeLandscape::load_checkpoint);
    ClassDB::bind_method(D_METHOD("save_checkpoint"),&EcoNativeLandscape::save_checkpoint);
    ClassDB::bind_method(D_METHOD("step","workers"),&EcoNativeLandscape::step,DEFVAL(1));
    ClassDB::bind_method(D_METHOD("info"),&EcoNativeLandscape::info);
    ClassDB::bind_method(D_METHOD("cells","offset","count"),&EcoNativeLandscape::cells);
    ClassDB::bind_method(D_METHOD("reset"),&EcoNativeLandscape::reset);
}
bool EcoNativeLandscape::checked(int32_t status){
    if(status==ECO_OK)return true;
    UtilityFunctions::push_error(String("Eco: ")+String(eco_land_error()));return false;
}
bool EcoNativeLandscape::load_checkpoint(const PackedByteArray& frame){
    if(eco_land_abi()!=1||frame.size()<24||static_cast<uint64_t>(frame.size())>max_frame)return false;
    eco_land* next=nullptr;
    if(!checked(eco_land_load(frame.ptr(),static_cast<uint64_t>(frame.size()),&next)))return false;
    reset();world_=next;return true;
}
PackedByteArray EcoNativeLandscape::save_checkpoint()const{
    PackedByteArray bytes;
    if(!world_)return bytes;
    uint64_t rev=0,day=0,count=0,n=0;
    if(!checked(eco_land_get_clock(world_,&rev,&day,&count))||
        !checked(eco_land_save(world_,rev,nullptr,0,&n))||n<24||n>max_frame)return bytes;
    if(bytes.resize(static_cast<int64_t>(n))!=OK)return PackedByteArray{};
    uint64_t written=0;
    if(!checked(eco_land_save(world_,rev,bytes.ptrw(),n,&written))||written!=n)return PackedByteArray{};
    return bytes;
}
bool EcoNativeLandscape::step(int64_t workers){
    if(!world_||workers<1||workers>64)return false;
    uint64_t rev=0,day=0,count=0;
    return checked(eco_land_get_clock(world_,&rev,&day,&count))&&checked(eco_land_step(world_,rev,static_cast<uint32_t>(workers)));
}
Dictionary EcoNativeLandscape::info()const{
    Dictionary out;
    eco_land_info v{};
    if(!world_||!checked(eco_land_get_info(world_,&v)))return out;
    out["revision"]=decimal(v.revision);out["day"]=decimal(v.day);out["cells"]=static_cast<int64_t>(v.cell_count);
    out["water"]=decimal(v.water);out["carbon"]=decimal(v.carbon);out["nitrogen"]=decimal(v.nitrogen);
    return out;
}
Array EcoNativeLandscape::cells(int64_t offset,int64_t count)const{
    Array out;
    if(!world_||offset<0||count<1||count>4096)return out;
    uint64_t rev=0,day=0,total=0,n=0;
    if(!checked(eco_land_get_clock(world_,&rev,&day,&total)))return out;
    std::vector<eco_land_cell> data(static_cast<std::size_t>(count));
    if(!checked(eco_land_read_cells(world_,rev,static_cast<uint64_t>(offset),data.data(),data.size(),&n))||n>data.size())return out;
    for(uint64_t i=0;i<n;++i){
        const auto& c=data[static_cast<std::size_t>(i)];
        Dictionary row;row["x"]=c.x;row["y"]=c.y;row["elevation"]=c.elevation;
        row["surface"]=decimal(c.surface);row["groundwater"]=decimal(c.groundwater);
        row["fire"]=static_cast<int64_t>(c.fire);row["cohorts"]=static_cast<int64_t>(c.cohort_count);out.push_back(row);
    }
    return out;
}
void EcoNativeLandscape::reset(){eco_land_destroy(world_);world_=nullptr;}
}
