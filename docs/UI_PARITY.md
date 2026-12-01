# ThePurpleChat UI parity — 01.21
Reference: 139b944e8c1fb3dc4858e7a259fa11a06a8ff845.
The inherited browser is compiled directly, preserving its layout, notification panel, controller and touch navigation, friends, profile, menus, compose and call views. This is not a claim that all provider actions are verified.
- Enabled: app lock with startup check; optional vault password with unlock/temporary mode; saved account roster and selection; add-account handoff; CPU/FPS/GPU/RAM/VRAM/battery overlay; original SELECT navigation and PTT; historical call summaries; global microphone/output gain, speech sensitivity and noise gate; local camera preview.
- Account switch/add exits the application deliberately, requiring reopening, so old account workers cannot access another account. No Discord sessions or APIs are imported.
- Existing adapted operations: messaging/replies/edit/delete/reactions/pins/forwarding/search, groups, invites, moderation, profiles, forums/threads, local attachments, recording/playback. Actual Fluxer API and Vita hardware tests still required.
- Pending: verified polls endpoint and rendering, participant-specific audio identity/volume/speaking, accurate voice RTT, actual echo cancellation, microphone route control, live video/screen share, automatic signed updates, full notification audio and account switching without restart. Local camera preview is not live video. Background execution explicitly deferred.

## 01.23
Port original notification/call sounds, ringback, call controls with explicit button hints, measured LiveKit signaling RTT (not RTP delay), remote track/user mapping from LiveKit identities and SDP track SIDs, real per-user mixing and speech activity where identity is known. Capture and rejected RTP counters. Hardware validation required. Calls still start muted; no background calls, no video or echo cancellation claim. Unmapped remote tracks remain audible with default gain; never assign them to a guessed user.

## 01.24 visual system
Use Phosphor Core 2.1.1 (MIT), the SVG source family used by Fluxer web. All six weights packed with generated native IDs and on-demand 128-cell atlas. Channel list, folders, toolbar, attachments, settings, friends and inbox use semantic icons. No claim that every web feature is available on Vita.

LiveArea uses the three user-supplied images, resized and converted to Vita-compatible indexed PNGs; no generated substitutes. The start gate preserves the original blue Fluxer wordmark, and the background uses the plain black texture. The supplied mark also appears in the app home rail.

## 01.25 voice receive
Join Fluxer with self_mute=true and self_deaf=false so the server grants canSubscribe. Track local participant SID and remote audio track IDs separately; explicitly request remote audio subscriptions after subscriber SDP answer, retry when subscription permission becomes allowed. Log only counts and booleans. No video subscriptions are explicitly requested. No hardware reception claim until RTP and listening test pass.

## 01.26 call switching
A different DM or voice channel queues the requested destination, silences and leaves the current call, stops old ringing and waits for its RTC worker to finish before sending the next join. Latest requested destination wins. Explicit hangup or gateway disconnect cancels the pending destination. Unconfirmed transport cleanup blocks further calls until restart. Same active channel reopens controls. New calls start muted. Foreground only. Host queue tests cover replacement, cancellation, busy gating and failed cleanup; hardware validation remains required.

## 01.27 — selective 01.31 foreground sync
Reference 199973cdd11a0b7ca4da484b91d0262154065fdc. Imported foreground UI hunks from the original code (see scripts/ui-0131-patches.json). New participant mute controls preserve gain, active voice sidebar participant cards, call timer, display lock with hold START to unlock, individual and batch attachment downloads with original size checks, refreshed authorized metadata, fixed-memory TLS sink and progress/cancel, attachment image/video zoom and download actions, video frame pacing and AAC startup synchronization. No Discord backend or integrated background code. Tests and hardware verification pending. Remaining provider-specific features and other checklist items are not declared complete.

## 01.28 experimental foreground expansion
CangaçoDev BR / independent client credits, startup animation and About panel, QR approval URL on official Fluxer login, bounded media reconnect (starts muted), automatic account relaunch, log tail + rotation, performance samples. Hardware testing required. No claim of complete parity.

Experimental echo reduction lab, actual microphone route API and three-choice routing, bounded reconnect after gateway loss (no automatic microphone unmute). Correlation lab has synthetic host test. Not a full adaptive room AEC, requires physical tests.

Release updater port: checks own GitHub releases, validates exact tag/asset URL, publisher P-256 signature and SHA256, stages unchanged-resource updates with verified backup and explicit restart, or saves a verified VPK for manual install if resources change. No trust key configured by this change; no unsigned installation. Experimental and not validated on hardware.

Before automatic update commit/recovery, re-verify the signed saved VPK and compare its extracted executable/SFO hashes to the staged files. Without a publisher key, update recovery does not modify files. Added message-sound mute preference, self-speaking indicator and low-battery idle throttling. Hardware tests still required.

## 01.29 — voice receive and roster regression
Fix the 01.28 trace in which SRTP was connected but all inbound packets were rejected. Validate RTP header, negotiated payload type, RFC 2198 RED primary block, packet size and Opus duration independently. Decode valid 2.5–120 ms packet durations and drain bounded per-track PCM into 20 ms output; sequence/timestamp aware concealment. RED redundant secondary blocks are skipped, not recovered. Log only numeric diagnostics. Maintain per-connection gateway voice snapshots from READY, GUILD_CREATE/SYNC, PASSIVE_UPDATES, VOICE_STATE_UPDATE and CALL_CREATE/UPDATE/DELETE; merge active LiveKit identity events scoped to call epoch. No video, background calling or E2EE changes. Test on PC+Vita with a separate participant, joining/leaving/moving, audio RX/TX and per-user volume. Hardware verification still required.

Sidebar renders cached occupants for visible voice channels even before joining; no call timer or speaking indicator for other rooms. CI additionally encodes and decodes real Opus packets at 2.5, 5, 10, 20, 40 and 60 ms with libopus on the host.

## 01.30 — experimental live video
Call camera button opens live-video viewer. Select 360p/480p, request 30 fps using LiveKit TrackSettings (server may deliver a different layer). Only one H264 video track at a time; screen share first, X cycles. Native RFC 6184 RTP assembly and SceVideodec hardware playback, capped at 960x544. PC may need to explicitly select H.264 and 480p or 360p; no VP8/VP9/AV1 decoder. Camera opt-in with Square, Triangle changes front/rear; minih264 software H264 at 320x240/15 fps, periodic IDR, publisher WebRTC track and LiveKit metadata. Camera turns off on closing viewer, hangup or transport reset; no automatic camera restoration. No hardware performance or interop claim until physical tests. Regression tests cover single NAL, STAP-A, FU-A and packet loss. Audio unchanged except real self_video gateway flag.

Follow-up: advertise the full H.264 fmtp, wait for publisher video SDP answer before starting camera, explicitly unsubscribe nonselected video tracks, display actual decoded dimensions and measured frame rate separately from requested quality.

## 01.31 — single 360p30 receive mode
Removed 480p selector. Always request 640x360 at 30 fps from LiveKit; an SFU selects existing layers and cannot promise to transcode single-layer input. If the sender still provides a larger compatible 8-bit progressive H.264 source, parse SPS before allocating hardware decode buffers (bounded to 1920x1088 coded pixels, four reference frames), resize locally into a maximum 640x360 texture while preserving aspect ratio, and throttle display updates to 30 fps without intentionally dropping reference frames for the display cap. Unsupported SPS or decoder errors remain experimental; prompt the sender to choose H.264 360p. This is local downscaling after decode, not re-encoding and not a guarantee of 30 fps or reduced network bandwidth when a low layer is unavailable. Camera publisher remains unchanged at validated 320x240/15 fps. Tests cover source bounds, cropping, portrait/aspect ratio, SPS and RGBA scaling.
