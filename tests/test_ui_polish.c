#include <assert.h>
#include "timezone_choices.h"
#include "paste_units.h"
int main(void){
 char b[32];int z=vf_tz_index("Etc/GMT+3");assert(z>=0);vf_tz_label(z,b,sizeof b);assert(!strcmp(b,"UTC-03:00"));
 z=vf_tz_index("Asia/Kathmandu");vf_tz_label(z,b,sizeof b);assert(!strcmp(b,"UTC+05:45"));
 assert(vf_tz_index("Etc/UTC")>=0&&vf_tz_index("Etc/GMT-14")>=0);
 for(int i=1;i<VF_TZ_COUNT;i++)assert(vf_timezones[i-1].minutes<=vf_timezones[i].minutes);
 uint16_t old[]={65,66,0},add[]={0xd83d,0xde00,67,0},out[10];int pos;
 assert(vf_paste_units(out,8,old,2,1,add,&pos)==5&&pos==4&&out[0]==65&&out[1]==0xd83d&&out[2]==0xde00&&out[3]==67&&out[4]==66);
 assert(vf_paste_units(out,3,old,2,1,add,&pos)==2&&out[1]==66);
 assert(vf_paste_units(out,4,old,2,1,add,&pos)==4&&out[3]==66);
 return 0;
}
