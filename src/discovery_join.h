#pragma once
#include <stdio.h>
#include <string.h>
static inline int vf_discovery_join_path(const char *gid,char *out,size_t cap){
 if(!gid||!out||!cap||!*gid||strlen(gid)>20||strspn(gid,"0123456789")!=strlen(gid))return 0;
 int n=snprintf(out,cap,"/v1/discovery/guilds/%s/join",gid);
 return n>0&&(size_t)n<cap;
}
