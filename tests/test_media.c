#include "media_policy.h"
#include <assert.h>
int main(void){
 assert(vf_media_url("https://fluxerusercontent.com/avatars/123/hash.png?size=128"));
 assert(vf_media_url("https://fluxerusercontent.com/attachments/123/456/test.ogg?ex=1&is=2&hm=3"));
 assert(vf_media_url("https://fluxerusercontent.com/external/signed/encoded"));
 assert(!vf_media_url("https://fluxerusercontent.com.evil.test/avatars/123/hash.png"));
 assert(!vf_media_url("https://fluxerusercontent.com@evil.test/attachments/test"));
 assert(!vf_media_url("https://cdn.discordapp.com/attachments/test"));
 assert(!vf_media_url("https://fluxerusercontent.com:443/attachments/test"));
 assert(!vf_media_url("https://fluxerusercontent.com/attachments/test\r\nX:"));
 assert(!vf_media_url("https://fluxerusercontent.com/_metrics"));
 return 0;
}
