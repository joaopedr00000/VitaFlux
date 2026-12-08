#pragma once
#include <jansson.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#define VF_MESH_SDP_MAX 12000
#define VF_MESH_QUEUE 32
typedef struct {char mid[80];int pt,codec;} vf_mesh_line;
/* Four media sections in official order: mic, camera, share video, share audio.
 * Parse only the needed Opus format and exact mids, not arbitrary SDP. */
static inline int vf_mesh_layout(const char *s,vf_mesh_line out[4]){
 if(!s||strlen(s)>=VF_MESH_SDP_MAX)return 0;
 memset(out,0,4*sizeof *out);for(int i=0;i<4;i++)out[i].pt=-1;
 int m=-1,h264_pt[4][128]={{0}},compatible[4][128]={{0}};
 for(const char *p=s;*p;){
  const char *e=strchr(p,'\n');if(!e)e=p+strlen(p);size_t n=(size_t)(e-p);if(n&&p[n-1]=='\r')n--;
  if(n>=2&&!memcmp(p,"m=",2)){if(++m>=4)return 0;const char *kind=m==0||m==3?"m=audio ":"m=video ";if(n<strlen(kind)||memcmp(p,kind,strlen(kind)))return 0;}
  else if(m>=0&&n>6&&!memcmp(p,"a=mid:",6)){
   size_t k=n-6;if(k>=sizeof out[m].mid||strspn(p+6,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")<k)return 0;memcpy(out[m].mid,p+6,k);out[m].mid[k]=0;
  }else if(m>=0&&n>9&&!memcmp(p,"a=rtpmap:",9)){
   int pt=-1;char codec[64]="";if(sscanf(p+9,"%d %63s",&pt,codec)==2&&pt>=0&&pt<=127){
    if((m==0||m==3)&&!strncmp(codec,"opus/",5))out[m].pt=pt;
    if(m==1||m==2){
     if(!strncmp(codec,"VP8/",4)){out[m].pt=pt;out[m].codec=1;}
     else if(!strncmp(codec,"H264/",5)){if(out[m].pt<0){out[m].pt=pt;out[m].codec=2;}h264_pt[m][pt]=1;}
    }
   }
  }else if((m==1||m==2)&&n>7&&!memcmp(p,"a=fmtp:",7)){
   int pt=-1;char line[512];if(n<sizeof line){memcpy(line,p,n);line[n]=0;if(sscanf(line+7,"%d",&pt)==1&&pt>=0&&pt<128&&strstr(line,"packetization-mode=1")&&strstr(line,"profile-level-id=42e01f"))compatible[m][pt]=1;}
  }
  p=*e?e+1:e;
 }
 if(m!=3)return 0;
 for(int i=1;i<=2;i++)for(int pt=0;pt<128;pt++)if(h264_pt[i][pt]&&compatible[i][pt]){out[i].pt=pt;out[i].codec=2;break;}
 for(int i=0;i<4;i++){if(!out[i].mid[0]||out[i].pt<0)return 0;for(int k=0;k<i;k++)if(!strcmp(out[i].mid,out[k].mid))return 0;}
 return 1;
}
/* A newer authenticated offer requires a fresh transport; never mix ICE
 * candidates across generations. Same-generation ICE restarts are separate. */
static inline int vf_mesh_new_generation(int offerer,int remote,json_int_t current,json_int_t incoming){
 return !offerer&&remote&&incoming>current;
}
/* Generations must be monotonic during a process lifetime: the answerer
 * rejects a stale generation. A random number for every new offer violates
 * this rule. The first seed is random, later generations increment. */
static inline json_int_t vf_mesh_next_generation(json_int_t previous,uint64_t seed){
 if(previous>0&&previous<INT64_C(9007199254740991))return previous+1;
 return (json_int_t)((seed&UINT64_C(0x000fffffffffffff))|1u);
}
static inline int vf_mesh_retryable_transport(int result){return result==-3||result==-4||result==-6||result==-8;}
static inline int vf_mesh_rejoin_budget(unsigned used,unsigned long long elapsed){
 return elapsed>=30000||used<3;
}
static inline int vf_mesh_offerer(const char *self,const char *peer){return strcmp(self,peer)<0;}
static inline int vf_mesh_conn_ok(const char *s){return s&&*s&&strlen(s)<129&&strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==strlen(s);}
static inline int vf_mesh_signal_ok(json_t *j){
 const char *t=json_string_value(json_object_get(j,"t"));if(!t)return 0;
 if(!strcmp(t,"tracks")||!strcmp(t,"want")){json_t *v=json_object_get(j,"v"),*a=json_object_get(j,!strcmp(t,"tracks")?"tracks":"sids");if(!json_is_integer(v)||json_integer_value(v)<=0||json_integer_value(v)>INT64_C(9007199254740991)||!json_is_array(a)||json_array_size(a)>4)return 0;
  size_t i;json_t *item;json_array_foreach(a,i,item){
   const char *sid=json_string_value(!strcmp(t,"tracks")?json_object_get(item,"sid"):item);
   if(!sid||!*sid||strlen(sid)>=160)return 0;
   if(!strcmp(t,"tracks")){const char *src=json_string_value(json_object_get(item,"src"));if(!src||!*src||strlen(src)>=48)return 0;}
  }return 1;}
 json_t *g=json_object_get(j,"g");if(!json_is_integer(g)||json_integer_value(g)<0||json_integer_value(g)>INT64_C(9007199254740991))return 0;
 if(!strcmp(t,"offer")||!strcmp(t,"answer")){const char *s=json_string_value(json_object_get(j,"sdp"));return s&&*s&&strlen(s)<VF_MESH_SDP_MAX&&json_integer_value(g)>0;}
 if(!strcmp(t,"need-offer"))return 1;
 if(strcmp(t,"ice"))return 0;
 json_t *c=json_object_get(j,"c");if(json_is_null(c))return 1;
 const char *cand=json_string_value(json_object_get(c,"candidate")),*mid=json_string_value(json_object_get(c,"sdpMid"));
 return cand&&strlen(cand)<512&&mid&&strlen(mid)<80;
}
