#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define VF_BIO_MAX 320
#define VF_BIO_CAP 1281
/* UTF-8 scalar count, rejecting malformed sequences, surrogates and overlong encodings. */
static inline int vf_bio_count(const char *s){
 if(!s)return -1;
 int n=0;const unsigned char *p=(const unsigned char*)s;
 while(*p){unsigned c=*p++;unsigned cp=c;int k=0;
 if(c>=0xc2&&c<=0xdf){cp=c&31;k=1;}
 else if(c>=0xe0&&c<=0xef){cp=c&15;k=2;}
 else if(c>=0xf0&&c<=0xf4){cp=c&7;k=3;}
 else if(c>=0x80)return -1;
 int len=k;while(k--){if((*p&0xc0)!=0x80)return -1;cp=(cp<<6)|(*p++&63);}
 if((len==1&&cp<128)||(len==2&&cp<2048)||(len==3&&cp<65536)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return -1;
 n++;
 }return n;
}
static inline int vf_hex_rgb(const char *s,unsigned *rgb){
 if(!s||!rgb)return 0;if(*s=='#')s++;if(strlen(s)!=6)return 0;
 unsigned v=0;for(int i=0;i<6;i++){unsigned c=(unsigned char)s[i],d;
 if(c>='0'&&c<='9')d=c-'0';else if(c>='a'&&c<='f')d=c-'a'+10;else if(c>='A'&&c<='F')d=c-'A'+10;else return 0;v=(v<<4)|d;}
 *rgb=v;return 1;
}
static inline unsigned vf_rgb_abgr(unsigned rgb){return 0xff000000u|((rgb&255u)<<16)|(rgb&0xff00u)|((rgb>>16)&255u);}
int vf_profile_save(unsigned rgb,const char *bio);
void vf_loading_identity(char name[96],char id[24],char avatar[40],char bio[VF_BIO_CAP]);
void vf_loading_avatar(int x,int y,int radius,const char *id,const char *avatar,const char *name);
