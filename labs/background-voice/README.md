# VitaFlux Background Voice Lab 1.0

Independent experimental branch, based on the MIT ThePurpleChat VitaPartyBridge from b9e6fee25b16aab090f9c736efa98893b85cb238. This is the resident audio/memory diagnostic, not a working background Fluxer call. No Discord or Fluxer token, network, microphone capture, config editing or foreground handoff. No official release. Do not install the Discord voice service for Fluxer.

Manual opt-in for experienced testers only: keep a backup of tai config and a known working boot recovery method. Copy VitaFluxPartyBridge.suprx to ur0:tai, add ur0:tai/VitaFluxPartyBridge.suprx under the existing *main section of the active taiHEN config, reboot. Do not load it together with another bridge audio test. To remove it, remove only that line and reboot. It is a user plugin for SceShell, NOT a kernel plugin. This does not install or modify VitaFlux. If the console has boot trouble use the existing taiHEN recovery procedure.

The plugin records memory and VOICE port availability every 30 seconds in ux0:data/VitaFlux/party-lab/bridge.log (early boot diagnostic ur0:tai/VF-bridge-boot.log). For an explicit five-second low-volume 440Hz output test, create an empty tone.request in that folder via VitaShell, or create tone-delayed.request before reboot for a single delayed test 45 seconds after plugin thread start; start a game before the test. There is no mic capture. memory.request records a snapshot, bridge.stop stops the resident worker; remove stop before reboot if testing again. Do not reuse a stale log as a new test: rename bridge.log before reboot. If logs fail, fallback under ur0:tai/VF-. Test stock clock and actual free memory with a game running. Send the new logs and whether the tone was audible.

Next steps (not implemented in this lab):
1. Measure SceShell memory in LiveArea and in game; the old ThePurpleChat loader requires at least 24 MiB free USER_RW, and its 16 MiB heap plus network/TLS/RTC may still fail. Foreground free RAM is not SceShell free RAM.
2. Adapt VitaPartyQuickMenu and its one-time RAM handoff protocol with distinct Fluxer names, explicit opt-in and stop. Never share Discord credentials, or write tokens to storage.
3. Build a reduced Fluxer audio-only service with its actual gateway/LiveKit stack and P2P consent preserved; no rendering, image cache, video decoders, or webcam. Measure load, authorization, reconnection muted, in-game audio, and cleanup. No promise of seamless connection or simultaneous games until validated.
4. Preserve standard/P2P foreground call path and app title ID. Do not merge into release until a physical test verifies background receive and mic, game compatibility and stop/recovery.

## Mandatory return-to-app acceptance

## Release freeze — mandatory owner approval

No GitHub Release, prerelease, tag-driven publication, updater distribution, or public launch until the owner explicitly approves after all mandatory checks pass. CI artifacts are test builds only. Background voice is a release blocker, not a post-release optional milestone. Existing releases are not changed.

- [ ] Integrate the opt-in ThePurpleChat-derived resident plugin with the native Fluxer audio engine; confirm real incoming/outgoing standard and P2P calls, bidirectional audio, microphone/mute/deafen, stable connection and game audio compatibility.
- [ ] Explicit handoff to background and return to foreground: opening VitaFlux during an active resident call must restore the exact account/channel/peer and open the call UI directly, not login or initiate another call. Allow viewing shared screens and webcams immediately, including 540p24 experimental profile. Preserve consent, mute/deafen, and call identity. Avoid double gateway/RTC/audio ownership; use authenticated local session state, atomic ownership transfer, timeout/rollback, no token on disk, and fail safely. Prefer continuity without audible interruption; if reconnect is unavoidable, measure it and require owner acceptance.
- [ ] Test the round trip repeatedly (VitaFlux → game → VitaFlux → game), including a friend asking to view their screen, long sessions, reconnects, low memory, stopped plugin, app close/reopen, and cleanup. Verify incoming P2P recognition and persistent warning preference as part of the same release gate.
- [ ] Validate real hardware and resolve all reproducible blocking call regressions; "100%" means all agreed acceptance tests pass, not a guarantee against every possible future failure.
- [ ] Owner explicitly approves release after reviewing results. Until then only downloadable CI artifacts; automatic GitHub publishing disabled.
