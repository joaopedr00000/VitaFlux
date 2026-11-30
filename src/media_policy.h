#pragma once
#include <string.h>
/* Official instance media only, never attach authentication headers. Reject
 * credentials, port overrides, fragments and literal control characters. */
static inline int vf_media_url(const char *url){
 static const char base[]="https://fluxerusercontent.com/";
 if(!url||strncmp(url,base,sizeof base-1)||strlen(url)>=2048||strpbrk(url,"\r\n\t #\\")||strchr(url,'@'))return 0;
 const char *p=url+sizeof base-1;
 const char *const routes[]={"avatars/","icons/","banners/","splashes/","embed-splashes/","role-icons/","emojis/","stickers/","attachments/","external/","guilds/","channel-icons/"};
 for(unsigned i=0;i<sizeof routes/sizeof routes[0];i++)if(!strncmp(p,routes[i],strlen(routes[i])))return 1;
 return 0;
}
