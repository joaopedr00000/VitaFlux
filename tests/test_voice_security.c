#include <assert.h>
#include "voice_security.h"
int main(void){
 assert(vf_voice_admit(VF_VOICE_LIVEKIT,0,0)==VF_VOICE_ALLOW_LEGACY);
 assert(vf_voice_admit(VF_VOICE_LIVEKIT,1,0)==VF_VOICE_DENY_P2P);
 assert(vf_voice_admit(VF_VOICE_LIVEKIT,0,1)==VF_VOICE_DENY_E2EE);
 assert(vf_voice_admit(VF_VOICE_QUIC,0,1)==VF_VOICE_DENY_E2EE);
 assert(vf_voice_admit(VF_VOICE_QUIC,0,0)==VF_VOICE_DENY_E2EE);
 assert(vf_voice_admit(VF_VOICE_UNKNOWN,0,0)==VF_VOICE_DENY_PROTOCOL);
 return 0;
}
