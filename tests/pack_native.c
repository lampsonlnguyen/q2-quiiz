#include "q2quiz/pack.h"
#include <assert.h>
int main(int argc,char **argv){
    assert(argc==4);qz_pack_info info;
    assert(!qz_pack_validate(argv[1],&info)&&info.movies==1&&info.tv==1);
    assert(!qz_pack_install(argv[1],argv[3]));
    assert(qz_pack_install(argv[2],argv[3])<0);
    assert(!qz_pack_validate(argv[3],&info)&&info.movies==1);
    assert(!qz_pack_remove(argv[3]));
    assert(qz_pack_validate(argv[3],&info)<0);
    return 0;
}
