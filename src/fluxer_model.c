#include "fluxer.h"
#include "instance_build.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>
void vf_clear(void *p,size_t n){volatile unsigned char *q=p;while(n--)*q++=0;}
int vf_secure_endpoint(const char *u,const char *scheme){
 if(!u||!scheme||strlen(u)>=512||strncmp(u,scheme,strlen(scheme)))return 0;
 const char *p=u+strlen(scheme),*end=p;while(*end&&*end!='/')end++;
 if(p==end||*p=='.'||end[-1]=='.')return 0;
 /* Official instance only for first build; discovery is authoritative within its domain. */
 size_t n=end-p;int allowed=0;
#ifdef VF_SELFHOST_ORIGIN
 allowed=n==strlen(VF_SELFHOST_HOST)&&!memcmp(p,VF_SELFHOST_HOST,n);
#else
 const char *domains[]={"fluxer.com","fluxer.app"};
 for(size_t i=0;i<2;i++){size_t d=strlen(domains[i]);if(n>=d&&!memcmp(end-d,domains[i],d)&&(n==d||end[-(int)d-1]=='.'))allowed=1;}
#endif
 if(!allowed)return 0;
 for(const char *q=p;q<end;q++){unsigned char c=*q;if(!isalnum(c)&&c!='-'&&c!='.')return 0;}
 for(const char *q=end;*q;q++){unsigned char c=*q;if(c<=32||c>=127||c=='?'||c=='#'||c=='%'||c=='@'||c=='\\')return 0;}
 return 1;
}
int vf_id(const char *s){if(!s||!*s||strlen(s)>20)return 0;for(;*s;s++)if(*s<'0'||*s>'9')return 0;return 1;}
static int atom(const char *s,size_t max){if(!s||!*s||strlen(s)>=max)return 0;for(;*s;s++)if(!isalnum((unsigned char)*s)&&*s!='-'&&*s!='_')return 0;return 1;}
int vf_token(const char *s){return s&&!strncmp(s,"flx_",4)&&strlen(s)>8&&atom(s,512);}
int vf_discovery(vf_session *s,json_t *root){
 json_t *e=json_object_get(root,"endpoints");const char *a=json_string_value(json_object_get(e,"api_public")),*g=json_string_value(json_object_get(e,"gateway"));
 if(!vf_secure_endpoint(a,"https://")||!vf_secure_endpoint(g,"wss://"))return 0;
#ifdef VF_SELFHOST_ORIGIN
 const char *m=json_string_value(json_object_get(e,"media")),*w=json_string_value(json_object_get(e,"webapp"));
 if(!m||!w||(strcmp(m,VF_SELFHOST_ORIGIN "/media")&&strcmp(m,VF_SELFHOST_ORIGIN "/media/"))||(strcmp(w,VF_SELFHOST_ORIGIN)&&strcmp(w,VF_SELFHOST_ORIGIN "/")))return 0;
 if(strcmp(a,VF_SELFHOST_ORIGIN)&&strcmp(a,VF_SELFHOST_ORIGIN "/")&&strcmp(a,VF_SELFHOST_ORIGIN "/api")&&strcmp(a,VF_SELFHOST_ORIGIN "/api/"))return 0;
#endif
 snprintf(s->api,sizeof s->api,"%s",a);snprintf(s->gateway,sizeof s->gateway,"%s",g);return 1;
}
int vf_handoff(vf_session *s,json_t *root){
 const char *c=json_string_value(json_object_get(root,"code")),*p=json_string_value(json_object_get(root,"poll_secret"));
 if(!atom(c,sizeof s->code)||!atom(p,sizeof s->secret))return 0;
 snprintf(s->code,sizeof s->code,"%s",c);snprintf(s->secret,sizeof s->secret,"%s",p);return 1;
}
int vf_poll(vf_session *s,json_t *root){
 const char *state=json_string_value(json_object_get(root,"status"));
 if(!state)return -1;
 if(!strcmp(state,"pending"))return 0;
 if(!strcmp(state,"completed")){const char *t=json_string_value(json_object_get(root,"token"));if(!vf_token(t))return -1;snprintf(s->token,sizeof s->token,"%s",t);vf_clear(s->secret,sizeof s->secret);vf_clear(s->code,sizeof s->code);return 1;}
 if(!strcmp(state,"denied")||!strcmp(state,"expired")){vf_clear(s->secret,sizeof s->secret);vf_clear(s->code,sizeof s->code);return -2;}
 return -1;
}
