#include <assert.h>
#include "timezone_choices.h"
#include "paste_units.h"
#include "scroll_physics.h"
static int coast(float v,unsigned dt){vf_scroll_motion m=vf_scroll_launch(v,0);int n=0;for(int i=0;i<1000&&m.v;i++)n+=vf_scroll_step(&m,dt);assert(!m.v);return n;}
int main(void){
 char b[32];int z=vf_tz_index("Etc/GMT+3");assert(z>=0);vf_tz_label(z,b,sizeof b);assert(!strcmp(b,"UTC-03:00"));
 z=vf_tz_index("Asia/Kathmandu");vf_tz_label(z,b,sizeof b);assert(!strcmp(b,"UTC+05:45"));
 assert(vf_tz_index("Etc/UTC")>=0&&vf_tz_index("Etc/GMT-14")>=0);
 for(int i=1;i<VF_TZ_COUNT;i++)assert(vf_timezones[i-1].minutes<=vf_timezones[i].minutes);
 uint16_t old[]={65,66,0},add[]={0xd83d,0xde00,67,0},out[10];int pos;
 assert(vf_paste_units(out,8,old,2,1,add,&pos)==5&&pos==4&&out[0]==65&&out[1]==0xd83d&&out[2]==0xde00&&out[3]==67&&out[4]==66);
 assert(vf_paste_units(out,3,old,2,1,add,&pos)==2&&out[1]==66);
 assert(vf_paste_units(out,4,old,2,1,add,&pos)==4&&out[3]==66);
 assert(coast(0.1f,16)==0);
 int slow=coast(0.5f,16),medium=coast(1.5f,16),fast=coast(4.0f,16);
 assert(slow>0&&medium>slow*3&&fast>medium*3&&fast<1800);
 assert(coast(-4.0f,16)==-fast);
 assert(vf_scroll_abs((float)(coast(3.0f,8)-coast(3.0f,16)))<=3);
 assert(!vf_scroll_launch(4.0f,120).v&&vf_scroll_launch(4.0f,100).v<2.0f);
 assert(vf_scroll_sample(3.0f,-16,16,1)==-1.0f);
 assert(vf_scroll_sample(0,1000,16,0)==4.0f);
 vf_scroll_motion stalled=vf_scroll_launch(3.0f,0);assert(!vf_scroll_step(&stalled,151)&&!stalled.v);
 return 0;
}
