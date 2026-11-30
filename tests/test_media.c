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
 assert(vf_api_attachment("https://fluxer.com/api/v1/channels/123/attachments/456/voice.wav?mid=789"));
 assert(vf_media_url("https://api.fluxer.app/v1/channels/123/attachments/456/a.png"));
 assert(!vf_api_attachment("https://fluxer.com/api/v1/channels/123/messages"));
 assert(!vf_api_attachment("https://fluxer.com/api/v1/channels/123/attachments/456/../evil"));
 assert(!vf_api_attachment("https://evil.test/api/v1/channels/123/attachments/456/a.png"));
 return 0;
}
