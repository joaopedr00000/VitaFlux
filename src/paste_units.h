#pragma once
#include <stdint.h>
#include <string.h>
/* cap excludes NUL. Preserve existing text and do not split surrogate pairs. */
static inline int vf_paste_units(uint16_t *out,int cap,const uint16_t *old,int n,int at,const uint16_t *add,int *caret){
 if(!out||!old||!add||!caret||cap<0||n<0||n>cap||at<0||at>n)return -1;
 if(at>0&&at<n&&old[at-1]>=0xd800&&old[at-1]<=0xdbff&&old[at]>=0xdc00&&old[at]<=0xdfff)at++;
 int take=0;while(take<cap-n&&add[take])take++;
 if(take&&add[take-1]>=0xd800&&add[take-1]<=0xdbff)take--;
 memcpy(out,old,(size_t)at*sizeof *out);memcpy(out+at,add,(size_t)take*sizeof *out);
 memcpy(out+at+take,old+at,(size_t)(n-at)*sizeof *out);out[n+take]=0;*caret=at+take;return n+take;
}
