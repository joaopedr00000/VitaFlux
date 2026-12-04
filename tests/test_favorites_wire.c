#include "livekit_probe.h"
#include "favorites_wire.h"
#include <assert.h>
int main(void){
 unsigned char b[512]={0},out[640],top[640];size_t n=0;vf_favorite_row r[4];vf_pb_field f;
 n+=vf_pb_blob(b+n,2,"category",8);n+=vf_pb_blob(b+n,9,"unknown",7);
 int k=vf_favorites_edit(b,n,"123","456",1,out,sizeof out);assert(k>0&&!memcmp(b,out,n));
 assert(vf_favorites_rows(out,(size_t)k,r,4)==1&&!strcmp(r[0].cid,"123")&&!strcmp(r[0].gid,"456"));
 assert(vf_favorites_edit(out,(size_t)k,"123","456",1,b,sizeof b)==-2);
 size_t t=vf_pb_blob(top,40,out,(size_t)k);assert(vf_favorites_find(top,t,&f)==1&&f.len==(size_t)k);
 assert(vf_favorites_edit(out,(size_t)k,"123","456",0,b,sizeof b)==(int)n);
 assert(vf_favorites_rows(b,n,r,4)==0);
 unsigned char invalid[]={0x0a,0x80};assert(vf_favorites_rows(invalid,sizeof invalid,r,4)<0);
 return 0;
}
