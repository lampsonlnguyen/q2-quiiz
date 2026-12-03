#include "q2quiz/sync.h"
#include <assert.h>
#include <string.h>
int main(void){
    qz_mb_fact f;
    const char *good="{\"count\":1,\"artists\":[{\"name\":\"Example\",\"score\":100,\"id\":\"00000000-0000-4000-8000-000000000001\",\"begin-area\":{\"name\":\"Montr\\u00e9al\"}}]}";
    assert(qz_mb_parse(good,"Example",&f)==1);
    assert(!strcmp(f.area,"Montr\xc3\xa9" "al"));
    assert(qz_mb_parse(good,"Other",&f)==0);
    assert(qz_mb_parse("{\"count\":2,\"artists\":[]}","Example",&f)==0);
    assert(qz_mb_parse("{\"count\":0,\"artists\":[]} trailing","Example",&f)==-1);
    assert(qz_mb_parse("{\"count\":1,\"artists\":[","Example",&f)==-1);
    qz_wd_fact w;
    const char *wd="{\"results\":{\"bindings\":[{\"item\":{\"value\":\"http://www.wikidata.org/entity/Q1\"},\"kind\":{\"value\":\"birth_year\"},\"year\":{\"value\":\"1980\"}}]}}";
    assert(qz_wd_parse(wd,&w)==1&&!strcmp(w.year,"1980"));
    assert(qz_wd_parse("{\"results\":{\"bindings\":[]}}",&w)==0);
    assert(qz_wd_parse("{\"results\":{\"bindings\":[",&w)==-1);
    return 0;
}
