#include "q2quiz/digest.h"
#include <assert.h>
#include <string.h>
int main(int argc,char **argv){
    assert(argc==3);char hex[65];
    assert(!qz_digest_file(argv[1],hex,0,0));assert(!strcmp(hex,argv[2]));
    assert(!qz_digest_parse(argv[2],64,hex));assert(!strcmp(hex,argv[2]));
    assert(qz_digest_parse("bad",3,hex));
    return 0;
}
