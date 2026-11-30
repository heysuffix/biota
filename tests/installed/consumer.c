#include <eco/native.h>
#include <eco/land_native.h>
#include <eco/system_native.h>
#include <stdlib.h>
#include <stdio.h>

#define CHECK(x) do {if(!(x)){fprintf(stderr,"consumer failed at %d\n",__LINE__);goto fail;}}while(0)
int main(void){
    eco_land* land=NULL;eco_sim* sim=NULL;void* bytes=NULL;
    eco_land_config c;eco_land_cell cell;eco_sim_info i;
    uint64_t n=0,digest=0;
    CHECK(eco_abi_version()==1&&eco_land_abi()==1&&eco_sim_abi()==1);
    CHECK(eco_land_default_config(&c)==ECO_OK);c.ignition=0;
    CHECK(eco_land_create(&c,&land)==ECO_OK);
    CHECK(eco_land_default_cell(&cell)==ECO_OK);cell.surface=100;
    CHECK(eco_land_insert(land,0,&cell)==ECO_OK);
    CHECK(eco_land_save(land,1,NULL,0,&n)==ECO_OK);
    bytes=malloc((size_t)n);CHECK(bytes);
    CHECK(eco_land_save(land,1,bytes,n,&n)==ECO_OK);
    CHECK(eco_sim_from_land(bytes,n,8,&sim)==ECO_OK);
    CHECK(eco_sim_get_info(sim,&i)==ECO_OK&&i.day==0&&i.cells==1);
    CHECK(eco_sim_step(sim,0,1)==ECO_OK);
    CHECK(eco_sim_get_info(sim,&i)==ECO_OK&&i.day==1);
    CHECK(eco_sim_digest(sim,1,&digest)==ECO_OK);
    free(bytes);eco_land_destroy(land);eco_sim_destroy(sim);
    return 0;
fail:
    free(bytes);eco_land_destroy(land);eco_sim_destroy(sim);return 1;
}
