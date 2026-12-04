# VitaFlux roadmap

Status: planned, not implemented by this documentation update. Preserve the working client and collect Video Lab 1.0 results before selecting further video changes.

## Next UI milestone — automatic incoming call mode

- [ ] Recognize standard vs P2P incoming DM calls automatically, using authenticated gateway call/voice-state metadata and the existing vf_incoming_p2p consent hint. Correlate the exact call/channel and peer; handle CALL_CREATE, CALL_UPDATE, VOICE_STATE_UPDATE and late/out-of-order updates. Clear stale mode when a call ends. Unknown mode stays unknown until verified; do not infer P2P from a name or silently connect.
- [ ] Show a clear localized "Incoming P2P call" / "Chamada P2P recebida" indicator in the full incoming call screen and compact DM call area, updating if authoritative metadata changes. Standard calls retain normal acceptance.
- [ ] On Accept for P2P, show full-screen risks/benefits before joining: direct media, potentially lower latency, peer IP visibility, current two-person limit, direct-connect failure and standard-call alternative, experimental Vita viewing up to 540p15 (no 4K or free Plutonium claim). Provide Accept P2P and Decline; decline uses actual incoming-call rejection/ignore path, not a standard-call fallback. Preserve microphone-muted default.
- [ ] Add a checkbox "Don't show this warning again" / "Não exibir mais este aviso", unchecked by default, persist only on explicit acceptance in account-local settings, and add a reset/toggle in settings. Suppressing the explanatory dialog must NOT auto-answer calls, bypass gateway grant/peer consent, or join a different call type. The explicit incoming P2P Accept action remains required. No IPs or sensitive signaling in logs.
- [ ] Tests: standard and P2P caller/recipient in both roles, compact/fullscreen, late classification, rejection, call cancellation, reconnect, restart persistence, account isolation, settings reset, warning enabled/disabled, controller/touch and no audio/video regressions. If metadata is incomplete, retain safe consent-required recovery.

## Video milestone — sustained 540p30

- [ ] Run Video Lab 1.0 START quick suite, full X suite, then 30-minute stress on the most promising configuration (current stress mode rotates paths); compare 333/444 MHz with current clock where supported. Collect exact unique reports. Existing lab's 540p output tests target 15 fps for 1080p input; 540p30 source is tested separately. Add a targeted 1080p30 -> 540p30 test before making any performance claim.
- [ ] Rank AVC hardware, planar YUV direct GPU, locally scaled NV12, RGBA fallback, and VPx thread configurations by measured p95/p99 local service latency, throughput, dropped frames, memory, image/color correctness and sustained behavior. Protect call audio and UI responsiveness.
- [ ] Target 960x540 at 30 presented fps (33.33 ms/frame), ideally without mandatory plugins; preserve 540p15 / 480p30 / 360p30 and lower fallbacks. Distinguish received source FPS, decoded FPS, presented FPS and live end-to-end latency.
- [ ] Validate on real calls, including Full HD source, remote webcam, screen sharing, and simultaneous audio/camera. No forced sender resolution changes; no claim of stable 540p30 or higher advertised capability until hardware and real-call validation. Update the P2P notice only after verification.

See [Video Lab](VIDEO_LAB.md) and [previous VP9 experiments](VP9_LAB.md).
