#include <assert.h>
#include "guild_panel.h"
int main(void){
 assert(vf_guild_range(0,99));assert(vf_guild_range(100,199));
 assert(!vf_guild_range(-1,99));assert(!vf_guild_range(0,100));assert(!vf_guild_range(199,200));assert(!vf_guild_range(10,9));
 assert(vf_role_above(5,"100",4,"20"));assert(!vf_role_above(4,"10",5,"20"));
 assert(vf_role_above(5,"99",5,"100"));assert(!vf_role_above(5,"101",5,"100"));
 assert(vf_role_color(0x123456)==0xff563412u);
 return 0;
}
