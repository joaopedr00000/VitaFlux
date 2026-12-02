#pragma once
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {int minutes;const char *iana;} vf_tz_choice;
static const vf_tz_choice vf_timezones[]={
 {-720,"Etc/GMT+12"},
 {-660,"Etc/GMT+11"},
 {-600,"Etc/GMT+10"},
 {-570,"Pacific/Marquesas"},
 {-540,"Etc/GMT+9"},
 {-480,"Etc/GMT+8"},
 {-420,"Etc/GMT+7"},
 {-360,"Etc/GMT+6"},
 {-300,"Etc/GMT+5"},
 {-240,"Etc/GMT+4"},
 {-210,"America/St_Johns"},
 {-180,"Etc/GMT+3"},
 {-180,"America/Sao_Paulo"},
 {-120,"Etc/GMT+2"},
 {-60,"Etc/GMT+1"},
 {0,"Etc/UTC"},
 {60,"Etc/GMT-1"},
 {120,"Etc/GMT-2"},
 {180,"Etc/GMT-3"},
 {210,"Asia/Tehran"},
 {240,"Etc/GMT-4"},
 {270,"Asia/Kabul"},
 {300,"Etc/GMT-5"},
 {330,"Asia/Kolkata"},
 {345,"Asia/Kathmandu"},
 {360,"Etc/GMT-6"},
 {390,"Asia/Yangon"},
 {420,"Etc/GMT-7"},
 {480,"Etc/GMT-8"},
 {525,"Australia/Eucla"},
 {540,"Etc/GMT-9"},
 {570,"Australia/Darwin"},
 {600,"Etc/GMT-10"},
 {630,"Australia/Lord_Howe"},
 {660,"Etc/GMT-11"},
 {720,"Etc/GMT-12"},
 {765,"Pacific/Chatham"},
 {780,"Etc/GMT-13"},
 {840,"Etc/GMT-14"}
};
#define VF_TZ_COUNT ((int)(sizeof vf_timezones/sizeof vf_timezones[0]))
static inline void vf_tz_label(int i,char *out,size_t cap){
 if(i<0||i>=VF_TZ_COUNT){if(cap)out[0]=0;return;}
 int m=vf_timezones[i].minutes;
 snprintf(out,cap,"UTC%c%02d:%02d",m<0?'-':'+',abs(m)/60,abs(m)%60);
}
static inline int vf_tz_index(const char *id){
 for(int i=0;i<VF_TZ_COUNT;i++)if(!strcmp(vf_timezones[i].iana,id))return i;
 return -1;
}
