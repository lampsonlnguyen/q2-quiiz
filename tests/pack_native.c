#include "q2quiz/pack.h"
#include <assert.h>
#include <string.h>
int main(int argc,char **argv){
    assert(argc==5);qz_pack_info info;
    assert(!qz_pack_validate(argv[1],&info)&&info.movies==1&&info.tv==1);
    assert(!qz_pack_install(argv[1],argv[3]));
    assert(qz_pack_install(argv[2],argv[3])<0);
    assert(!qz_pack_validate(argv[3],&info)&&info.movies==1);
    assert(!qz_pack_remove(argv[3]));
    assert(qz_pack_validate(argv[3],&info)<0);
    char a[1024],b[1024];
    assert(qz_pack_slot_path(a,sizeof a,argv[4],5)<0);
    assert(qz_pack_slot_path(a,1,argv[4],0)<0);
    assert(!qz_pack_slot_path(a,sizeof a,argv[4],1));
    assert(!qz_pack_slot_path(b,sizeof b,argv[4],2));
    assert(strcmp(a,b));
    assert(!qz_pack_install(argv[1],a)&&!qz_pack_install(argv[1],b));
    assert(qz_pack_install(argv[2],a)<0);
    assert(!qz_pack_validate(a,&info)&&!qz_pack_validate(b,&info));
    assert(qz_pack_slot_load(argv[4])==0);
    assert(!qz_pack_slot_save(argv[4],2)&&qz_pack_slot_load(argv[4])==2);
    assert(qz_pack_slot_save(argv[4],5)<0&&qz_pack_slot_load(argv[4])==2);
    assert(!qz_pack_remove(a)&&!qz_pack_validate(b,&info));
    assert(!qz_pack_slot_save(argv[4],0)&&qz_pack_slot_load(argv[4])==0);
    return 0;
}
