/* Host prototype: read-only local library trivia. */
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int ask(sqlite3 *db) {
    sqlite3_stmt *s = NULL;
    const char *sql = "SELECT name,songer FROM songtable WHERE name IS NOT NULL AND trim(name)<>'' AND songer IS NOT NULL AND trim(songer)<>'' GROUP BY name HAVING count(DISTINCT songer)=1 ORDER BY random() LIMIT 1";
    char *title = NULL, *artist = NULL;
    char *choices[4] = {0};
    int count = 0, result = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &s, NULL) != SQLITE_OK) goto done;
    if (sqlite3_step(s) != SQLITE_ROW) goto done;
    title = sqlite3_mprintf("%s", sqlite3_column_text(s,0));
    artist = sqlite3_mprintf("%s", sqlite3_column_text(s,1));
    sqlite3_finalize(s); s = NULL;
    if (!title || !artist) goto done;
    if (sqlite3_prepare_v2(db, "SELECT DISTINCT songer FROM songtable WHERE songer IS NOT NULL AND trim(songer)<>'' AND songer<>? COLLATE NOCASE ORDER BY random() LIMIT 3", -1, &s, NULL) != SQLITE_OK) goto done;
    sqlite3_bind_text(s,1,artist,-1,SQLITE_TRANSIENT);
    choices[count++] = sqlite3_mprintf("%s",artist);
    while (count < 4 && sqlite3_step(s)==SQLITE_ROW) {
        choices[count++] = sqlite3_mprintf("%s",sqlite3_column_text(s,0));
    }
    sqlite3_finalize(s); s=NULL;
    if (count < 4) goto done;
    for(int i=0;i<4;i++) if(!choices[i]) goto done;
    for(int i=3;i>0;i--) { int j=rand()%(i+1); char *t=choices[i]; choices[i]=choices[j]; choices[j]=t; }
    printf("Who performs %s?\n",title);
    for(int i=0;i<4;i++) printf("%d. %s\n",i+1,choices[i]);
    char line[64]; if(!fgets(line,sizeof line,stdin)) {result=-2; goto done;}
    char *end; long v=strtol(line,&end,10);
    if(end==line || v<1 || v>4 || (*end!='\n' && *end!='\0')) {puts("Invalid answer."); result=0; goto done;}
    result=strcmp(choices[v-1],artist)==0;
    printf("%s Correct answer: %s\n",result?"Correct!":"Incorrect.",artist);
done:
    sqlite3_finalize(s);
    sqlite3_free(title); sqlite3_free(artist);
    for(int i=0;i<4;i++) sqlite3_free(choices[i]);
    return result;
}
int main(int argc,char **argv) {
    sqlite3 *db=NULL;
    if(argc!=2) {fprintf(stderr,"Usage: %s LIBRARY_DB\n",argv[0]); return 2;}
    if(sqlite3_open_v2(argv[1],&db,SQLITE_OPEN_READONLY,NULL)!=SQLITE_OK) {fprintf(stderr,"Cannot open library\n"); sqlite3_close(db); return 1;}
    sqlite3_busy_timeout(db,250);
    srand((unsigned)time(NULL));
    int score=0, played=0;
    for(int i=0;i<10;i++) {
        int r=ask(db);
        if(r==-2) break;
        if(r<0) {fprintf(stderr,"Need a compatible library with at least four distinct artists.\n"); sqlite3_close(db); return 1;}
        score+=r; played++;
    }
    printf("Score: %d/%d\n",score,played);
    sqlite3_close(db);
    return 0;
}
