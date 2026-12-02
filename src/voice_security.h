#pragma once
/* No cryptographic implementation is claimed by this policy. It is the
 * capability boundary between today's LiveKit backend and future QUIC/MLS.
 * The real future wire adapter must populate these fields from a verified grant. */
enum vf_voice_transport { VF_VOICE_UNKNOWN=0,VF_VOICE_LIVEKIT=1,VF_VOICE_QUIC=2 };
enum vf_voice_admission { VF_VOICE_ALLOW_LEGACY=0,VF_VOICE_DENY_P2P=3,VF_VOICE_DENY_E2EE=4,VF_VOICE_DENY_PROTOCOL=5 };
static inline int vf_voice_admit(enum vf_voice_transport transport,int p2p,int requires_e2ee){
 if(requires_e2ee||transport==VF_VOICE_QUIC)return VF_VOICE_DENY_E2EE;
 if(p2p)return VF_VOICE_DENY_P2P;
 if(transport!=VF_VOICE_LIVEKIT)return VF_VOICE_DENY_PROTOCOL;
 return VF_VOICE_ALLOW_LEGACY;
}
