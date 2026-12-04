# VitaFlux roadmap

Status: release frozen pending complete background voice and foreground call restoration.

## Next UI milestone — automatic incoming call mode

- [ ] Recognize standard vs P2P incoming DM calls automatically, using authenticated gateway call/voice-state metadata and the existing vf_incoming_p2p consent hint. Correlate the exact call/channel and peer; handle CALL_CREATE, CALL_UPDATE, VOICE_STATE_UPDATE and late/out-of-order updates. Clear stale mode when a call ends. Unknown mode stays unknown until verified; do not infer P2P from a name or silently connect.
- [ ] Show a clear localized "Incoming P2P call" / "Chamada P2P recebida" indicator in the full incoming call screen and compact DM call area, updating if authoritative metadata changes. Standard calls retain normal acceptance.
- [ ] On Accept for P2P, show full-screen risks/benefits before joining: direct media, potentially lower latency, peer IP visibility, current two-person limit, direct-connect failure and standard-call alternative, experimental Vita viewing up to 540p24 (experimental target) (no 4K or free Plutonium claim). Provide Accept P2P and Decline; decline uses actual incoming-call rejection/ignore path, not a standard-call fallback. Preserve microphone-muted default.
- [ ] Add a checkbox "Don't show this warning again" / "Não exibir mais este aviso", unchecked by default, persist only on explicit acceptance in account-local settings, and add a reset/toggle in settings. Suppressing the explanatory dialog must NOT auto-answer calls, bypass gateway grant/peer consent, or join a different call type. The explicit incoming P2P Accept action remains required. No IPs or sensitive signaling in logs.
- [ ] Tests: standard and P2P caller/recipient in both roles, compact/fullscreen, late classification, rejection, call cancellation, reconnect, restart persistence, account isolation, settings reset, warning enabled/disabled, controller/touch and no audio/video regressions. If metadata is incomplete, retain safe consent-required recovery.

## Video milestone — sustained 540p24

- [ ] Run Video Lab 1.0 START quick suite, full X suite, then 30-minute stress on the most promising configuration (current stress mode rotates paths); compare 333/444 MHz with current clock where supported. Collect exact unique reports. Existing lab's 540p output tests target 15 fps for 1080p input; 540p30 source is tested separately. Add a targeted 1080p30 -> 540p30 test before making any performance claim.
- [ ] Rank AVC hardware, planar YUV direct GPU, locally scaled NV12, RGBA fallback, and VPx thread configurations by measured p95/p99 local service latency, throughput, dropped frames, memory, image/color correctness and sustained behavior. Protect call audio and UI responsiveness.
- [ ] Target 960x540 at 24 presented fps (41.67 ms/frame), ideally without mandatory plugins; preserve 540p15 / 480p30 / 360p30 and lower fallbacks. Distinguish received source FPS, decoded FPS, presented FPS and live end-to-end latency.
- [ ] Validate on real calls, including Full HD source, remote webcam, screen sharing, and simultaneous audio/camera. No forced sender resolution changes; no claim of stable 540p24 or higher advertised capability until hardware and real-call validation. Update the P2P notice only after verification.

See [Video Lab](VIDEO_LAB.md) and [previous VP9 experiments](VP9_LAB.md).

### Video Lab 1.1 results and decision
- [x] Offline 1080p30 -> 540p30 paced: NV12 29.07 FPS, direct planar 29.19 FPS, zero decode errors, P95 local latency 24.241 / 6.913 ms at 500 MHz. Short synthetic test, not sustained or live validation. The unpaced planar cases were incomplete (hardware output count), not a valid throughput pass.
- [x] User chose a conservative 540p24 live target. Use the existing validated NV12 mailbox path, deadline-based rate limiter (30->24 without systematic half-rate), sustained adaptation 24->15->10 and recovery. Preserve non-HD lower profiles. Direct mapped YUV remains experimental until cross-thread ownership and long-run visual correctness are verified.
- [ ] Validate live 540p24 (including actual presented FPS, memory, audio, latency and stock clocks). No release until checked.

## Release freeze — mandatory owner approval

No GitHub Release, prerelease, tag-driven publication, updater distribution, or public launch until the owner explicitly approves after all mandatory checks pass. CI artifacts are test builds only. Background voice is a release blocker, not a post-release optional milestone. Existing releases are not changed.

- [ ] Integrate the opt-in ThePurpleChat-derived resident plugin with the native Fluxer audio engine; confirm real incoming/outgoing standard and P2P calls, bidirectional audio, microphone/mute/deafen, stable connection and game audio compatibility.
- [ ] Explicit handoff to background and return to foreground: opening VitaFlux during an active resident call must restore the exact account/channel/peer and open the call UI directly, not login or initiate another call. Allow viewing shared screens and webcams immediately, including 540p24 experimental profile. Preserve consent, mute/deafen, and call identity. Avoid double gateway/RTC/audio ownership; use authenticated local session state, atomic ownership transfer, timeout/rollback, no token on disk, and fail safely. Prefer continuity without audible interruption; if reconnect is unavoidable, measure it and require owner acceptance.
- [ ] Test the round trip repeatedly (VitaFlux → game → VitaFlux → game), including a friend asking to view their screen, long sessions, reconnects, low memory, stopped plugin, app close/reopen, and cleanup. Verify incoming P2P recognition and persistent warning preference as part of the same release gate.
- [ ] Validate real hardware and resolve all reproducible blocking call regressions; "100%" means all agreed acceptance tests pass, not a guarantee against every possible future failure.
- [ ] Owner explicitly approves release after reviewing results. Until then only downloadable CI artifacts; automatic GitHub publishing disabled.

## Shared VitaParty requirement
One installed VitaParty stack maintained in ThePurpleChat; no duplicate VitaFluxPartyBridge or QuickMenuReborn installation. Use existing shared diagnostic ABI and provider-specific audio engines within the shared distribution, with isolated credentials, explicit handoff, single owner, and same-call restoration. Experimental integration: branch experimental/background-voice, commit 53b4245bc162. Release freeze remains mandatory.

### Call UI and share audio follow-up
Single native Accept for incoming calls, P2P label and explicit consent preserved. Separate share volume 0–200% with mute/restore, independent of voice mix. Share audio prefill 60ms, rebuffer rather than advancing RTP cursor on empty queue, per-track playout counters at teardown. Live audio gaps not yet attributed to a measured cause; validate on hardware with 540p24, simultaneous camera and voice. No release.

### Standard call and four-person mesh follow-up
- Prefer H264 payload order in subscriber SDP offer/answer without stripping VP9 or other codecs. Server/publisher ultimately chooses encoding; 540p24 only if H264 negotiated and actual source permits. Keep VP9 360p cap; normal VP9 single worker to reserve audio CPU, validate quality. Standard audio bounded 12-packet queue, 40ms voice/80ms share prefill, recover near live edge, RX priority. Validate physical Vita with normal share and audio counters.
- Overlay: tap blank space to hide immediately, tap again to show; functions only act when visible; retain five-second timeout. 
- Four-person P2P experimental target: 3 authenticated remote peers, isolated per-peer SDP/ICE queues, common Opus capture and mix, one selected video, independent peer join/leave; confirm Fluxer group grant support. Existing one-peer global media and RTC teardown must be refactored before enabling group P2P; no live group support in this build. No release.

### Live VP9 overload / adaptive audio DSP
Build 152 standard stream was VP9 1280x720 despite H264 preference and 144p5 requests: 21 displayed, 17 queue overflows, 876 waiting-key frames, 145–330ms first-frame decode. P2P H264 134 displayed, no drops, ~21ms processed frame; not sustained 24fps. Next build keeps intact queued reference prefix, expands already allocated queue to eight AUs, isolates VP9 on available CPU3 (two-thread fallback), accepts only signaled base temporal layer on oversized normal VP9, reports actual FPS and elapsed viewing duration. A single-layer source cannot be resized before software decode. Adaptive SpeexDSP fixed-point 16kHz / 20ms / 200ms tail replaces experimental echo correlator when initialized; use final mixed speaker output including share, filter before mic gain, denoise -18dB, residual suppression -35/-12dB, no hard noise gate; retain fallback correlation if allocation fails. Validate echo with speakers and mic unmuted, simultaneous speech, headphones, and DSP timing. No physical validation yet; no release.
