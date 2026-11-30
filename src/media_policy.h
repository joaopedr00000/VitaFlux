#pragma once
#include <string.h>
/* Official instance media only, never attach authentication headers. Reject
 * credentials, port overrides, fragments and literal control characters. */
static inline int vf_public_media_url(const char *url){
 static const char base[]="https://fluxerusercontent.com/";
 if(!url||strncmp(url,base,sizeof base-1)||strlen(url)>=2048||strpbrk(url,"\r\n\t #\\")||strchr(url,'@'))return 0;
 const char *p=url+sizeof base-1;
 const char *const routes[]={"avatars/","icons/","banners/","splashes/","embed-splashes/","role-icons/","emojis/","stickers/","attachments/","external/","guilds/","channel-icons/","branding/"};
 for(unsigned i=0;i<sizeof routes/sizeof routes[0];i++)if(!strncmp(p,routes[i],strlen(routes[i])))return 1;
 return 0;
}

/* Only the documented attachment route can receive a session credential. */
static inline int vf_api_attachment(const char *url){
 const char *bases[]={"https://fluxer.com/api/v1/channels/","https://api.fluxer.app/v1/channels/"};
 if(!url||strlen(url)>=2048||strpbrk(url,"\r\n\t #\\")||strchr(url,'@'))return 0;
 const char *p=0;for(unsigned i=0;i<2;i++)if(!strncmp(url,bases[i],strlen(bases[i])))p=url+strlen(bases[i]);
 if(!p)return 0;
 size_t n=strspn(p,"0123456789");if(!n||n>23||strncmp(p+n,"/attachments/",13))return 0;
 p+=n+13;n=strspn(p,"0123456789");if(!n||n>23||p[n]!='/'||!p[n+1])return 0;
 p+=n+1;size_t fn=strcspn(p,"?");if(!fn||memchr(p,'/',fn)||(memchr(p,'%',fn)&&(!strncmp(p,"%2e",3)||!strncmp(p,"%2E",3)))||!strncmp(p,"..",2))return 0;
 return 1;
}
static inline int vf_media_url(const char *url){return vf_public_media_url(url)||vf_api_attachment(url);}
