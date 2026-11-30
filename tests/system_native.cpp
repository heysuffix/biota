#include <eco/system_native.h>
#include <eco/frame.hpp>
#include <eco/journal.hpp>
#include <eco/landscape.hpp>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
namespace {
void check(bool b,const char* what){if(!b)throw std::runtime_error(std::string(what)+": "+eco_sim_error());}
using H=std::unique_ptr<eco_sim,decltype(&eco_sim_destroy)>;
std::string save(eco_sim* h,uint64_t rev){
    uint64_t n=0;check(eco_sim_save(h,rev,nullptr,0,&n)==ECO_OK,"size");
    std::string s(static_cast<std::size_t>(n),'\0');check(eco_sim_save(h,rev,s.data(),n,&n)==ECO_OK,"save");return s;
}
eco_sim_info info(eco_sim* h){eco_sim_info i{};check(eco_sim_get_info(h,&i)==ECO_OK,"info");return i;}
void same(eco_sim* a,eco_sim* b){
    const auto x=info(a),y=info(b);
    check(x.day==y.day&&x.cells==y.cells&&x.individuals==y.individuals&&x.water==y.water&&x.carbon==y.carbon&&x.nitrogen==y.nitrogen,"world totals differ");
    eco_sim_coord points[]={{-1,0},{0,0},{16,0},{99,99},{-1,0}};
    eco_land_cell l[5]{},r[5]{};uint8_t lp[5]{},rp[5]{};
    check(eco_sim_read_cells(a,x.revision,points,5,l,lp)==ECO_OK,"resident cells");
    check(eco_sim_read_cells(b,y.revision,points,5,r,rp)==ECO_OK,"atlas cells");
    for(unsigned j=0;j<5;++j)check(lp[j]==rp[j]&&l[j].surface==r[j].surface&&l[j].mineral_n==r[j].mineral_n&&l[j].cohort_count==r[j].cohort_count&&l[j].fire==r[j].fire,"cell differs");
    check(!lp[3]&&lp[4],"holes and duplicates");
    eco_sim_individual ap[32],bp[32];uint64_t an=0,bn=0;
    check(eco_sim_read_animals(a,x.revision,0,ap,32,&an)==ECO_OK&&eco_sim_read_animals(b,y.revision,0,bp,32,&bn)==ECO_OK&&an==bn,"animal page");
    for(uint64_t j=0;j<an;++j){auto& u=ap[j];auto& v=bp[j];
        check(u.handle.slot==v.handle.slot&&u.handle.generation==v.handle.generation&&u.animal.x==v.animal.x&&u.animal.y==v.animal.y&&u.animal.carbon==v.animal.carbon&&u.animal.energy==v.animal.energy,"animal differs");}
    eco_sim_water aw,bw;
    check(eco_sim_read_water(a,x.revision,1,&aw)==ECO_OK&&eco_sim_read_water(b,y.revision,1,&bw)==ECO_OK&&aw.water==bw.water&&aw.oxygen==bw.oxygen,"water differs");
}
uint64_t digest(eco_sim* h){
    uint64_t d=0;check(eco_sim_digest(h,info(h).revision,&d)==ECO_OK,"digest");return d;
}
void replay(eco_sim* h,eco::wire::Kind kind){
    using namespace eco::wire;
    auto start=info(h);auto before=digest(h);
    Journal j{before,start.day,{{start.day,Operation::batch,{{0,-1,0,0,10,0}}},{start.day,Operation::step,{}}}};
    auto bad=j;bad.records.push_back({start.day+1,Operation::batch,{{0,99,0,0,1,0}}});
    auto invalid=encode_journal(bad,kind);
    check(eco_sim_replay(h,start.revision,invalid.data(),invalid.size(),1)==ECO_NOT_FOUND,"journal rollback");
    check(digest(h)==before&&info(h).revision==start.revision,"journal changed on rejection");
    auto wrong=encode_journal(j,Kind::commands);
    check(eco_sim_replay(h,start.revision,wrong.data(),wrong.size(),1)==ECO_INVALID,"journal domain");
    auto valid=encode_journal(j,kind);
    check(eco_sim_replay(h,start.revision,valid.data(),valid.size(),2)==ECO_OK,"journal replay");
    check(info(h).day==start.day+1&&info(h).revision==start.revision+1,"journal progression");
}
void setup(eco_sim* h){
    eco_sim_species s;check(eco_sim_default_species(&s)==ECO_OK,"species defaults");s.id=1;s.breeding=0;
    check(eco_sim_register_species(h,0,&s)==ECO_OK,"species");
    eco_sim_strain strain;check(eco_sim_default_strain(&strain)==ECO_OK,"strain defaults");strain.id=1;
    check(eco_sim_register_strain(h,1,&strain)==ECO_OK,"strain");
    eco_sim_animal a;check(eco_sim_default_animal(&a)==ECO_OK,"animal defaults");a.species=1;a.carbon=200;a.nitrogen=20;a.energy=500;a.x=-1024;
    eco_sim_handle id;check(eco_sim_spawn(h,2,&a,&id)==ECO_OK,"spawn");
    check(eco_sim_infect(h,3,id,1)==ECO_OK,"infection");
    eco_sim_water w;check(eco_sim_default_water(&w)==ECO_OK,"water defaults");w.water=2000;w.oxygen=100;w.producer_c=30;w.producer_n=3;
    check(eco_sim_add_water(h,4,1,&w)==ECO_OK,"water");
    check(eco_sim_water_port(h,5,{0,0},1,100)==ECO_OK,"port");
    eco_land_command batch[]={{ECO_LAND_WATER,-1,0,0,50,0},{ECO_LAND_WATER,99,0,0,1,0}};
    check(eco_sim_apply_land(h,6,batch,2)==ECO_NOT_FOUND,"reject missing cell");
    check(info(h).revision==6,"rollback revision");
    check(eco_sim_apply_land(h,6,batch,1)==ECO_OK,"atomic command");
    check(eco_sim_step(h,6,1)==ECO_LAND_STALE,"stale step");
}
}
int main(int argc,char** argv){try{
    namespace fs=std::filesystem;
    check(argc==2,"scratch argument");const fs::path root=fs::u8path(argv[1]);
    check(fs::create_directory(root),"unique test directory");
    struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{root};
    fs::create_directory(root/"scratch");fs::create_directory(root/"restore");
    eco::landscape::Config cfg;cfg.ignition=0;eco::landscape::Landscape land(cfg);
    eco::landscape::Species grass;grass.id=1;land.register_species(grass);
    for(int x=-2;x<=16;++x){eco::landscape::Cell c;c.surface=3000;c.mineral_n=500;c.cohorts.push_back({1,1000,100});land.insert({x,0},c);}
    const auto frame=eco::wire::encode(eco::wire::Kind::landscape,land.save());
    eco_sim* raw=nullptr;check(eco_sim_from_land(frame.data(),frame.size(),32,&raw)==ECO_OK,"resident create");H a(raw,eco_sim_destroy);
    const auto scratch=(root/"scratch").u8string();
    check(eco_sim_atlas_from_land(frame.data(),frame.size(),32,scratch.c_str(),&raw)==ECO_OK,"atlas create");H b(raw,eco_sim_destroy);
    setup(a.get());setup(b.get());same(a.get(),b.get());
    const auto base_digest=digest(b.get());
    check(eco_sim_focus(b.get(),7,nullptr,0,0)==ECO_OK,"zero residency");
    check(eco_sim_page_water(b.get(),8,1)==ECO_OK&&eco_sim_page_fauna(b.get(),9,1,2)==ECO_OK,"page state");
    check(digest(b.get())==base_digest,"paging changed logical digest");
    replay(a.get(),eco::wire::Kind::ecosystem_commands);replay(b.get(),eco::wire::Kind::atlas_commands);same(a.get(),b.get());
    for(int i=0;i<3;++i){check(eco_sim_step(a.get(),info(a.get()).revision,1)==ECO_OK,"resident step");check(eco_sim_step(b.get(),info(b.get()).revision,4)==ECO_OK,"atlas step");same(a.get(),b.get());}
    const auto saved=save(a.get(),info(a.get()).revision);auto bad=saved;bad.back()^=1;raw=nullptr;
    check(eco_sim_load(bad.data(),bad.size(),&raw)==ECO_INVALID&&raw==nullptr,"corrupt frame");
    check(eco_sim_load(saved.data(),saved.size(),&raw)==ECO_OK,"resident restore");a.reset(raw);
    const auto atlas_digest=digest(b.get());
    const auto catalog=(root/"catalog").u8string(),restore=(root/"restore").u8string();
    check(eco_sim_save_catalog(b.get(),info(b.get()).revision,catalog.c_str(),1)==ECO_OK,"paged catalog");
    check(eco_sim_open_catalog(catalog.c_str(),restore.c_str(),1,2,&raw)==ECO_OK,"catalog restore");b.reset(raw);
    check(info(a.get()).revision==0&&info(b.get()).revision==0,"restore revision");
    check(digest(b.get())==atlas_digest,"catalog changed logical digest");
    same(a.get(),b.get());
    for(int i=0;i<2;++i){check(eco_sim_step(a.get(),info(a.get()).revision,1)==ECO_OK,"restored resident step");check(eco_sim_step(b.get(),info(b.get()).revision,2)==ECO_OK,"restored atlas step");same(a.get(),b.get());}
    std::cout<<"resident and streamed C ABI parity passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
