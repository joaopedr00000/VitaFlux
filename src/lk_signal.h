#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
/* LiveKit SignalResponse is a protobuf oneof. Only inspect its outer framing.
 * No token, SDP, candidate or participant data is logged. */
static inline int vf_lk_varint(const unsigned char **p,const unsigned char *end,uint64_t *out){
 uint64_t v=0;
 for(unsigned i=0;i<10;i++){
  if(*p==end)return 0;
  unsigned b=*(*p)++;
  if(i==9&&(b&0xfe))return 0;
  v|=(uint64_t)(b&127)<<(i*7);
  if(!(b&128)){*out=v;return 1;}
 }
 return 0;
}
static inline int vf_lk_fields(const unsigned char *data,size_t n){
 if(!data||!n)return -1;
 const unsigned char *p=data,*end=data+n;int mask=0;
 while(p<end){
  uint64_t tag,len=0;
  if(!vf_lk_varint(&p,end,&tag)||!(tag>>3)||(tag>>3)>0x1fffffff)return -1;
  unsigned field=(unsigned)(tag>>3),wire=(unsigned)(tag&7);
  switch(wire){
  case 0:if(!vf_lk_varint(&p,end,&len))return -1;len=0;break;
  case 1:len=8;break;
  case 2:if(!vf_lk_varint(&p,end,&len))return -1;break;
  case 5:len=4;break;
  default:return -1;
  }
  if(len>(uint64_t)(end-p))return -1;
  if(wire==2){if(field==1&&len)mask|=1;if(field==3&&len)mask|=2;if(field==8)mask|=4;}
  p+=(size_t)len;
 }
 return mask;
}
/* The grant is a JWT; accepting only its URL-safe alphabet avoids query injection. */
static inline int vf_lk_url(char *out,size_t cap,const char *endpoint,const char *token){
 if(!out||!cap||!endpoint||!token||strncmp(endpoint,"wss://",6)||strlen(endpoint)>512||!token[0]||strlen(token)>8192)return 0;
 const char *host=endpoint+6;
 if(!*host||*host=='/'||strpbrk(endpoint,"@?#\\ \t\r\n%"))return 0;
 for(const unsigned char *p=(const unsigned char*)endpoint;*p;p++)if(*p<33||*p>126)return 0;
 unsigned dots=0;
 for(const unsigned char *p=(const unsigned char*)token;*p;p++){
  if(*p=='.'){dots++;continue;}
  if(!((*p>='A'&&*p<='Z')||(*p>='a'&&*p<='z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='_'))return 0;
 }
 if(dots!=2||token[0]=='.'||token[strlen(token)-1]=='.'||strstr(token,".."))return 0;
 size_t n=strlen(endpoint);while(n>6&&endpoint[n-1]=='/')n--;
 int has_rtc=n>=4&&!memcmp(endpoint+n-4,"/rtc",4);
 int r=snprintf(out,cap,"%.*s%s?access_token=%s&auto_subscribe=0&sdk=unknown&protocol=17&version=0.1",(int)n,endpoint,has_rtc?"":"/rtc",token);
 return r>0&&(size_t)r<cap;
}
