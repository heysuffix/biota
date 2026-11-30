#include <eco/land_native.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,eco_land_error());return 1;}}while(0)
int main(void){
    eco_land_config cfg;eco_land_species s;eco_land_cell c, page[2];eco_land_info info;
    eco_land *a=NULL,*b=NULL;uint64_t n=0,bytes=0;
    CHECK(eco_land_abi()==1&&eco_land_default_config(&cfg)==ECO_OK);
    CHECK(eco_land_create(&cfg,&a)==ECO_OK);
    CHECK(eco_land_default_species(&s)==ECO_OK);s.id=1;
    CHECK(eco_land_register(a,0,&s)==ECO_OK);
    CHECK(eco_land_default_cell(&c)==ECO_OK);c.x=2;c.surface=1000;c.mineral_n=200;
    CHECK(eco_land_insert(a,1,&c)==ECO_OK);c.x=-2;
    CHECK(eco_land_insert(a,2,&c)==ECO_OK);
    CHECK(eco_land_read_cells(a,2,0,page,2,&n)==ECO_LAND_STALE);
    CHECK(eco_land_read_cells(a,3,0,page,2,&n)==ECO_OK&&n==2&&page[0].x==-2&&page[1].x==2);
    eco_land_command cmd[2]={{ECO_LAND_PLANT,-2,0,1,100,10},{ECO_LAND_WATER,99,0,0,10,0}};
    CHECK(eco_land_apply(a,3,cmd,2)==ECO_NOT_FOUND);
    CHECK(eco_land_get_info(a,&info)==ECO_OK&&info.revision==3&&info.carbon==0);
    CHECK(eco_land_apply(a,3,cmd,1)==ECO_OK);
    eco_land_cohort cohort;
    CHECK(eco_land_read_cohorts(a,4,-2,0,&cohort,0,&n)==ECO_LAND_BUFFER&&n==1);
    CHECK(eco_land_read_cohorts(a,4,-2,0,&cohort,1,&n)==ECO_OK&&cohort.carbon==100);
    CHECK(eco_land_step(a,4,0)==ECO_INVALID);
    CHECK(eco_land_step(a,4,1)==ECO_OK);
    CHECK(eco_land_save(a,5,NULL,0,&bytes)==ECO_OK&&bytes>24);
    unsigned char* buf=(unsigned char*)malloc((size_t)bytes);CHECK(buf);
    CHECK(eco_land_save(a,5,buf,bytes-1,&n)==ECO_LAND_BUFFER&&n==bytes);
    CHECK(eco_land_save(a,5,buf,bytes,&n)==ECO_OK);
    buf[bytes-1]^=1;CHECK(eco_land_load(buf,bytes,&b)==ECO_INVALID&&b==NULL);buf[bytes-1]^=1;
    CHECK(eco_land_load(buf,bytes,&b)==ECO_OK);
    CHECK(eco_land_get_info(b,&info)==ECO_OK&&info.revision==0&&info.day==1);
    CHECK(eco_land_step(a,5,1)==ECO_OK&&eco_land_step(b,0,4)==ECO_OK);
    CHECK(eco_land_save(a,6,NULL,0,&bytes)==ECO_OK&&eco_land_save(b,1,NULL,0,&n)==ECO_OK&&bytes==n);
    free(buf);buf=(unsigned char*)malloc((size_t)bytes);unsigned char* other=(unsigned char*)malloc((size_t)bytes);CHECK(buf&&other);
    CHECK(eco_land_save(a,6,buf,bytes,&n)==ECO_OK&&eco_land_save(b,1,other,bytes,&n)==ECO_OK);
    CHECK(memcmp(buf,other,(size_t)bytes)==0);
    free(buf);free(other);eco_land_destroy(a);eco_land_destroy(b);
    return 0;
}
