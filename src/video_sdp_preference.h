#pragma once
#include <string.h>
#include <stdio.h>
#include <stddef.h>
/* Reorder only existing video payload tokens, never remove a codec, invent
 * a payload, alter attributes, or rewrite a non-video media section. */
static inline int vf_sdp_prefer_h264(char *s,size_t cap){
 if(!s||!cap||!memchr(s,0,cap))return 0;
 int changed=0;
 for(char *p=s;*p;){
  char *e=strchr(p,'\n');if(!e)e=p+strlen(p);
  if((size_t)(e-p)>8&&!memcmp(p,"m=video ",8)){
   char *end=e;if(end>p&&end[-1]=='\r')end--;
   char *section=*e?e+1:e;char *next=section;
   unsigned char h264[128]={0};
   while(*next&&strncmp(next,"m=",2)){
    if(!strncmp(next,"a=rtpmap:",9)){unsigned pt;char codec[64];if(sscanf(next+9,"%u %63s",&pt,codec)==2&&pt<128&&!strncmp(codec,"H264/",5))h264[pt]=1;}
    char *line=strchr(next,'\n');if(!line){next+=strlen(next);break;}next=line+1;
   }
   char *a=p;for(int i=0;i<3&&a<end;i++){while(a<end&&*a!=' ')a++;while(a<end&&*a==' ')a++;}
   /* Preserve token separators and length: only canonical single-space lists. */
   char *starts[128];size_t sizes[128];unsigned pts[128],count=0;int valid=1;
   for(char *q=a;q<end;){char *b=q;unsigned pt=0;while(q<end&&*q>='0'&&*q<='9'){pt=pt*10u+(unsigned)(*q-'0');q++;if(pt>127){valid=0;break;}}
    if(!valid||b==q||count==128||(q<end&&*q!=' ')){valid=0;break;}starts[count]=b;sizes[count]=(size_t)(q-b);pts[count++]=pt;
    if(q<end){q++;if(q==end||*q==' '){valid=0;break;}}
   }
   char buf[512];size_t len=0;
   if(valid&&count&&(size_t)(end-a)<sizeof buf){
    for(int pass=1;pass>=0;pass--)for(unsigned i=0;i<count;i++)if((int)h264[pts[i]]==pass){if(len)buf[len++]=' ';memcpy(buf+len,starts[i],sizes[i]);len+=sizes[i];}
    if(len==(size_t)(end-a)&&memcmp(a,buf,len)){memcpy(a,buf,len);changed++;}
   }
   p=next;continue;
  }
  p=*e?e+1:e;
 }
 return changed;
}
