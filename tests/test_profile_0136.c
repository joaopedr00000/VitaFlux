#include "profile_0136.h"
#include <assert.h>
int main(void){unsigned x;assert(vf_hex_rgb("#184A19",&x)&&x==0x184a19);assert(vf_rgb_abgr(x)==0xff194a18);assert(!vf_hex_rgb("#xyz123",&x));assert(!vf_hex_rgb("123",&x));assert(vf_bio_count("abc")==3);assert(vf_bio_count("\xf0\x9f\x98\x80")==1);assert(vf_bio_count("\xc0\x80")==-1);return 0;}
