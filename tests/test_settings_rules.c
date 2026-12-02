#include <assert.h>
#include "settings_rules.h"
int main(void){
 assert(vf_settings_clamp(-1,400)==0);
 assert(vf_settings_clamp(500,400)==400);
 assert(vf_settings_reveal(0,800,510,44,70,532)==22);
 assert(vf_settings_reveal(300,800,20,44,70,532)==250);
 assert(vf_settings_reveal(20,800,90,44,70,532)==20);
 assert(vf_settings_next_flags(4,2,8,32|4)==40);
 assert(vf_settings_next_flags(4,1,32,8)==40);
 assert(vf_settings_next_flags(4,1,32,40)==8);
 assert(vf_settings_next_flags(1,1,4,3)==7);
 assert(vf_settings_next_flags(1,1,1,7)==6);
 assert(vf_settings_next_flags(2,3,0,1)==0);
 assert(vf_settings_next_flags(2,3,0,0)==1);
 assert(vf_settings_next_flags(9,0,2,1)==-1);
 assert(vf_settings_next_flags(0,0,3,1)==-1);
 assert(vf_settings_next_flags(7,0,2,1)==2);
 assert(vf_settings_next_flags(5,0,16,8)==16);
 assert(vf_settings_next_flags(2,1,1,0)==-1);
 assert(vf_settings_next_flags(10,3,0,1)==0);
 assert(vf_settings_next_flags(10,3,0,0)==1);
 return 0;
}
