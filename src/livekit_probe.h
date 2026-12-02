#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "instance_build.h"
/* Official Fluxer instance only. Media grants never carry the account token. */
static inline int vf_lk_url(const char *endpoint,const char *jwt,char *out,size_t cap){
 if(!endpoint||!jwt||!out||strncmp(endpoint,"wss://",6)||strlen(endpoint)>400||strlen(jwt)>3000||strlen(jwt)<20)return 0;
 const char *h=endpoint+6,*end=strchr(h,'/');if(!end)end=h+strlen(h);
 size_t n=(size_t)(end-h);if(!n||n>=128)return 0;
 int ok=0;
#ifdef VF_SELFHOST_ORIGIN
 ok=n==strlen(VF_SELFHOST_HOST)&&!memcmp(h,VF_SELFHOST_HOST,n);
#else
 const char *domains[]={"fluxer.app","fluxer.com","fluxer.media"};
 for(unsigned i=0;i<3;i++){size_t d=strlen(domains[i]);if(n>=d&&!memcmp(end-d,domains[i],d)&&(n==d||end[-(int)d-1]=='.'))ok=1;}
#endif
 if(!ok)return 0;
 for(const char *p=h;p<end;p++)if(!((*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='.'))return 0;
 for(const char *p=end;*p;p++)if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='_'||*p=='/'))return 0;
 if(strstr(end,"//"))return 0;
 int dots=0;for(const char *p=jwt;*p;p++){if(*p=='.'){dots++;continue;}if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='_'))return 0;}if(dots!=2)return 0;
 size_t len=strlen(endpoint);while(len>6&&endpoint[len-1]=='/')len--;
 const char *tail=len>=4&&!memcmp(endpoint+len-4,"/rtc",4)?"":"/rtc";
 int m=snprintf(out,cap,"%.*s%s?access_token=%s&auto_subscribe=1&protocol=17&sdk=vitaflux&version=0.1",(int)len,endpoint,tail,jwt);
 return m>0&&(size_t)m<cap;
}
static inline int vf_pb_var(const unsigned char *p,size_t n,size_t *i,uint64_t *v){
 *v=0;for(unsigned k=0;k<10;k++){if(*i>=n)return 0;unsigned b=p[(*i)++];if(k==9&&b>1)return 0;*v|=(uint64_t)(b&127)<<(k*7);if(!(b&128))return 1;}return 0;
}
/* SignalResponse.join = field 1; validate full protobuf framing. */
static inline int vf_lk_signal(const unsigned char *p,size_t n){
 if(!p||!n||n>1024*1024)return -1;
 size_t i=0;int join=0;
 while(i<n){uint64_t k=0,z=0;if(!vf_pb_var(p,n,&i,&k)||!(k>>3))return -1;
  switch(k&7){case 0:if(!vf_pb_var(p,n,&i,&z))return -1;break;
   case 1:if(n-i<8)return -1;i+=8;break;
   case 2:if(!vf_pb_var(p,n,&i,&z)||z>n-i)return -1;if((k>>3)==1&&z)join=1;i+=(size_t)z;break;
   case 5:if(n-i<4)return -1;i+=4;break;
   default:return -1;}
 }
 return join;
}
