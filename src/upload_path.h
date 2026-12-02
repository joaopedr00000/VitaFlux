#ifndef VF_UPLOAD_PATH_H
#define VF_UPLOAD_PATH_H
#include <string.h>
#include <stddef.h>
#include <stdio.h>
/* Restrict selection to media storage. Never allow account files or traversal.
   Accept optional slash immediately after the Vita device name. */
static inline int vf_upload_path(const char *path,char *out,size_t cap){
 if(!path||!out||cap<8)return 0;
 size_t len=strlen(path);if(!len||len>=1024)return 0;
 const char *rel;const char *mount;int kind;
 if(!strncmp(path,"photo0:",7)){rel=path+7;mount="photo0:";kind=2;}
 else if(!strncmp(path,"ux0:",4)){rel=path+4;mount="ux0:";kind=1;}
 else return 0;
 while(*rel=='/')rel++;
 if(!*rel)return 0;
 if(kind==1&&strncmp(rel,"picture/",8)&&strncmp(rel,"video/",6)&&strncmp(rel,"data/VitaFlux/media/",sizeof("data/VitaFlux/media/")-1))return 0;
 for(const char *p=rel;*p;){
  const char *e=p;while(*e&&*e!='/'){unsigned char c=*e;if(c<32||c==127||c=='\\'||c==':')return 0;e++;}
  size_t n=(size_t)(e-p);if(!n||(n==1&&p[0]=='.')||(n==2&&p[0]=='.'&&p[1]=='.'))return 0;
  if(!*e)break;
  p=e+1;if(!*p)return 0;
 }
 int n=snprintf(out,cap,"%s%s",mount,rel);return n>0&&(size_t)n<cap?kind:0;
}
#endif
