#pragma once
#include <string.h>
#define VF_EXPRESSION_MAX 24
typedef struct {char id[128],title[128],url[768],provider[32],preview[768];} vf_expression;
static inline int vf_expression_share_url(const char *s){
 if(!s||strncmp(s,"https://",8)||strlen(s)>=768||strpbrk(s,"\r\n\t <>\\@"))return 0;
 const char *host=s+8,*slash=strchr(host,'/');return slash&&slash>host&&slash[1]&&memchr(host,'.',(size_t)(slash-host))!=NULL;
}
int vf_expression_list(int stickers,const char *gid,const char *query,vf_expression *out,int max);
int vf_expression_send(const char *cid,int stickers,const vf_expression *item,const char *query);
void vf_expression_modal(const char *cid,const char *gid);
