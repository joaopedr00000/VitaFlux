#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
/* Bounded protobuf wire editing, retaining every unmodified field verbatim.
 * Official schema: SyncedPreferences.favorites=40, FavoritesState.channels=1.
 * Reject malformed/ambiguous messages; no write on parse failure. */
typedef struct {size_t start,end,body,len;unsigned field,wire;uint64_t value;} vf_pb_field;
static inline int vf_fav_pb_var(const unsigned char *b,size_t n,size_t *at,uint64_t *out){
 uint64_t v=0;for(unsigned i=0;i<10;i++){if(*at>=n)return 0;unsigned char x=b[(*at)++];if(i==9&&(x&0xfe))return 0;v|=(uint64_t)(x&127)<<(7*i);if(!(x&128)){*out=v;return 1;}}return 0;
}
static inline int vf_pb_next(const unsigned char *b,size_t n,size_t *at,vf_pb_field *f){
 if(*at==n)return 0;
 memset(f,0,sizeof *f);f->start=*at;uint64_t k=0,v=0;if(!vf_fav_pb_var(b,n,at,&k)||!(k>>3)||(k>>3)>0x1fffffff)return -1;
 f->field=(unsigned)(k>>3);f->wire=(unsigned)(k&7);f->body=*at;
 switch(f->wire){case 0:if(!vf_fav_pb_var(b,n,at,&f->value))return -1;break;
 case 1:if(n-*at<8)return -1;*at+=8;break;
 case 2:if(!vf_fav_pb_var(b,n,at,&v)||v>n-*at)return -1;f->body=*at;f->len=(size_t)v;*at+=(size_t)v;break;
 case 5:if(n-*at<4)return -1;*at+=4;break;
 default:return -1;}
 f->end=*at;return 1;
}
static inline size_t vf_pb_put(unsigned char *b,uint64_t v){size_t n=0;do{b[n++]=(unsigned char)((v&127)|(v>=128?128:0));v>>=7;}while(v);return n;}
static inline size_t vf_pb_blob(unsigned char *b,unsigned field,const void *v,size_t n){size_t k=vf_pb_put(b,(uint64_t)field*8+2);k+=vf_pb_put(b+k,n);if(n)memcpy(b+k,v,n);return k+n;}
static inline int vf_pb_text(const unsigned char *b,const vf_pb_field *f,char *out,size_t cap){
 if(f->wire!=2||f->len>=cap||memchr(b+f->body,0,f->len))return 0;
 memcpy(out,b+f->body,f->len);out[f->len]=0;return 1;
}
typedef struct {char cid[24],gid[24],label[80];int position;} vf_favorite_row;
static inline int vf_favorite_parse(const unsigned char *b,size_t n,vf_favorite_row *r){
 memset(r,0,sizeof *r);size_t at=0;vf_pb_field f;int rc,seen=0;
 while((rc=vf_pb_next(b,n,&at,&f))>0){
  if(f.field==1){if(seen++||!vf_pb_text(b,&f,r->cid,sizeof r->cid))return 0;}
  else if(f.field==2){if(!vf_pb_text(b,&f,r->gid,sizeof r->gid))return 0;}
  else if(f.field==4){if(f.wire!=0||f.value>0x7fffffff)return 0;r->position=(int)f.value;}
  else if(f.field==5&&f.wire==2){size_t k=f.len<sizeof r->label-1?f.len:sizeof r->label-1;memcpy(r->label,b+f.body,k);r->label[k]=0;}
 }
 return rc==0&&r->cid[0]&&r->gid[0];
}
static inline int vf_favorites_find(const unsigned char *b,size_t n,vf_pb_field *out){
 size_t at=0;vf_pb_field f;int rc,found=0;memset(out,0,sizeof *out);
 while((rc=vf_pb_next(b,n,&at,&f))>0)if(f.field==40){if(found||f.wire!=2)return -1;*out=f;found=1;}
 return rc<0?-1:found;
}
static inline int vf_favorites_rows(const unsigned char *b,size_t n,vf_favorite_row *rows,int cap){
 size_t at=0;vf_pb_field f;int rc,count=0;while((rc=vf_pb_next(b,n,&at,&f))>0)if(f.field==1){vf_favorite_row r;if(f.wire!=2||!vf_favorite_parse(b+f.body,f.len,&r))return -1;if(count<cap)rows[count++]=r;}
 return rc<0?-1:count;
}
/* Returns bytes written, -1 on invalid data, -2 when already in requested state.
 * Output capacity must be input length + 128. Preserve categories and unknown
 * fields, including channels the Vita does not currently know about. */
static inline int vf_favorites_edit(const unsigned char *b,size_t n,const char *cid,const char *gid,int add,unsigned char *out,size_t cap){
 if(!cid||!*cid||strlen(cid)>=24||!gid||!*gid||strlen(gid)>=24||cap<n||cap-n<128)return -1;
 size_t at=0,w=0;vf_pb_field f;int rc,found=0,maxpos=-1;
 while((rc=vf_pb_next(b,n,&at,&f))>0){
  if(f.field==1){vf_favorite_row r;if(f.wire!=2||!vf_favorite_parse(b+f.body,f.len,&r))return -1;if(r.position>maxpos)maxpos=r.position;if(!strcmp(r.cid,cid)){found=1;if(!add)continue;}}
  memcpy(out+w,b+f.start,f.end-f.start);w+=f.end-f.start;
 }
 if(rc<0)return -1;
 if((add&&found)||(!add&&!found))return -2;
 if(add){if(maxpos==0x7fffffff)return -1;unsigned char row[80];size_t k=vf_pb_blob(row,1,cid,strlen(cid));k+=vf_pb_blob(row+k,2,gid,strlen(gid));k+=vf_pb_put(row+k,32);k+=vf_pb_put(row+k,(unsigned)(maxpos+1));w+=vf_pb_blob(out+w,1,row,k);}
 return (int)w;
}
