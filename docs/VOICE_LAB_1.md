# VitaFlux Voice Lab 1 — Gateway signaling only

This is an experimental branch, not a release and not a working audio call. Use a dedicated empty test voice channel or a DM with a consenting test account. Selecting a voice channel or the phone action can briefly create visible voice membership. No ring REST request is sent. No microphone or speaker is opened for this probe, and media-ready always remains false.

1. Sign in, wait for the Gateway to connect, and stop any microphone test.
2. Choose an empty voice channel or open the test DM and select Test voice signaling / phone action.
3. The client sends opcode 4 with self_mute and self_deaf true. It waits for a matching VOICE_SERVER_UPDATE, checks the grant structure, and immediately sends a targeted leave using the returned connection_id. It waits for a matching leave state, with bounded timeouts; on unknown connection/timeout the Gateway socket is closed and the normal reconnect path runs. Verify on the official client that the test membership disappeared. Do not test in an active call.
4. Send ux0:data/VitaFlux/log.txt after the test (redact unrelated account details). Expected markers: requested, join sent, grant received secure_livekit=1, targeted leave sent, result=1. Result 2 cancelled; 3 timeout; 4 disconnected; 5 invalid or unsupported grant followed by leave. A P2P-only grant is not supported. Tokens, keys and endpoint are not printed by the lab.

Next steps: implement or port a small WebRTC transport with ICE/STUN, DTLS-SRTP and LiveKit protobuf signaling, validate certificates, then decode one remote Opus stream and only then enable explicit microphone publish. Test packet loss, jitter, CPU, latency, and reconnection. Keep the media backend replaceable for Fluxer's announced new voice system. No claim of E2EE or live voice support yet.

Docs: https://docs.fluxer.com/gateway/commands/ and https://docs.fluxer.com/gateway/events/ and https://docs.fluxer.com/voice/.
