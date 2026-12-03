# Call interface and receive-only video fixes (01.41, unbuilt)

- Private/group call card uses real gateway/LiveKit presence and distinct incoming, ignored/ongoing and locally connected states. Accept, reject and ignore remain distinct. Ignore silences the local invite without sending a decline. Existing calls can be joined without ringing again. Fullscreen shows wider paired participant cards; compact avatars open their available media or the full call panel. Existing P2P consent flow remains separate.
- Outgoing ringing is latched once a remote participant is observed or the server explicitly clears ringing recipients. Leaving does not re-arm the invitation or waiting avatar.
- libdatachannel returns RTC_ERR_TOO_SMALL when several payload types match a one-entry array. Accept all negotiated H264/VP8 payload types, use the packet's actual PT, and allow bounded SDP descriptions up to 32 KiB. Log remote video advertisement, callback setup, track binding, RTP reception and assembled access units. Request selected track priority and keyframes; do not change the working H264 camera publisher.
- No claim that live receive is fixed on hardware. VP9/AV1 and high-resolution VP8 are unsupported. Validate desktop camera, desktop screen sharing, and a call with remote leave/rejoin before release. Use logs for negotiated codec, subscription and decode.
- Changes intentionally not compiled per owner request.

AVC parameter sets are cached separately (bounded SPS/PPS) and prepended when opening the decoder on an IDR, including when SPS and IDR arrived in separate access units. Actual playback on Vita is unverified.
