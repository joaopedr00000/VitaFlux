# VitaFlux 01.41 — stability and UI acceptance roadmap (2026-12-05)

Scope: owner requests fluidity, polished native UI and bug fixes; the only new feature is four-person P2P. Preserve all working features, app ID, accounts, vault, caches, updater and input semantics. No official release, merge, updater distribution or cancellation of ongoing CI. Existing release gates in ROADMAP.md remain in force until explicitly changed by owner. Background voice is deferred for this workstream, not silently removed as a release gate.

## Evidence and baseline
- Build 185 (CI 47583001705) success, tested merge 402c3ca31619; prior physical log: Gateway drain up to 10149 ms, HTTP 200 media incomplete at 16384 bytes, HTTP 403, ~17.5 s start, successful call membership and secure media but no audio packets, 484–498 ms long press. These are observations, not proof of root cause or of persistence on build 188.
- Current development head 6c58d60522543739a713fa8a3cff0ae25a940469 / run 47590127018 (#188): member REST worker, same-guild role cache 5 min, native menu rounding, actual touch-release momentum, dim fade, GIF controls. Pending build and physical validation at audit time.
- Rust lab #179 (47541579712) CI success only; keep C fallback. Do not merge on compile success alone.
- Four-person protocol lab 82c9c6b86e0e51da518f1cd53a85863b0772e138 (run 47277447642 success): bounded signaling queues, identity, consent, generation and slot replacement tests. No real RTC media or VPK in that lab.
- Main is old 01.15; develop from the verified experimental baseline, not main. Reconcile branches only after explicit approval.

## P0 — responsiveness and reliability
- [ ] Repeat cold/warm launch and chat navigation on #188 versus #185 with identical account, network, clock and cache state; capture input-to-presentation, frame time p50/p95/p99, gateway heartbeat/drain, REST endpoint class, startup phases, RAM/VRAM floor, queue depth and battery. No secrets, URLs with credentials, SDP, addresses or message bodies.
- [ ] src/port.c: legacy member fetch now has worker, but gp_subscribe still does synchronous role/guild GETs on gateway path on cache miss, and worker failure falls back to synchronous legacy fetch. Move all such REST to bounded worker queue; preserve gateway-only socket ownership. Use account/channel generation on result delivery, coalesce requests, honor 429, cancel/discard stale replies on switches and stop; validate lock order and safe worker shutdown. No retries of non-idempotent writes without confirmed semantics.
- [ ] src/https_get.c and media path: distinguish Content-Length, chunked framing, TLS read fragmentation, cap, CDN errors and signed URL expiration; 16384-byte symptom is not proven root cause. Reject truncated response without caching; retry only safe GET with limits; do not bypass permissions, TLS, or media-origin checks. Test exact 16 KiB boundaries, large/partial images, chunked, premature EOF, 403 and 429. Deduplicate in-flight requests and preserve chat responsiveness.
- [ ] Voice: distinguish signaling/ICE/DTLS success from media readiness; instrument sent/received RTP, selected track, decode/playout counters and reason classes; check mute, deafen, PTT, subscription, permissions, rejoin and network change; real bidirectional voice before group integration.
- [ ] Startup: show cached content when valid, lazy-load avatars/metadata, avoid serial unrelated requests, retain account isolation and authenticated state. No synthetic ready status.

## P1 — native UI and existing behavior
- [ ] Verify current rounded controls (server menus, context sheet, GIF picker), 960x544 hit targets, touch and controller parity, pressed/selected/disabled states, contrast and icon consistency. Keep existing colors/theme identity; no desktop mouse title bar. Reference Discord reduced motion and official Fluxer UI; do not transplant desktop CSS or heavy effects.
- [ ] Expand consistent radius/spacing tokens across composer, DMs, calls, settings, profile and dialogs; lightweight fade/slide (proposed 100–180 ms) with no full-screen blur/offscreen allocation; no animation delaying actual action. Respect low battery and reduced motion behavior; stop redraw when idle. Confirm tap = normal action, double tap = like, long press = contextual actions, no accidental action during drag, no inertia across channel/modal changes. Preserve R contextual and reply navigation.
- [ ] Regression tests: save/remove bookmark including later pages and remote state; delete own media-only/text/mixed messages and moderation permissions; profiles, roles and mentions; QR handoff Android/iOS, expired code, accounts, self-host; reply exact source, GIF preview/picker and audio/video attachments; voice channel chat without join; UI locales per previous ledger; no external translation.
- [ ] GIF/media budgets: only animate visible/focused content; release textures safely, cache bounds; test repeated full-screen open/close, network error and suspend/resume without leaks.

## P2 — four-person P2P (only new feature)
- [ ] Confirm authenticated service grant and participant cap via official protocol and real calls; reject unknown or unconsented peer, no silent downgrade, explicit IP visibility notice as existing policy.
- [ ] Integrate isolated per-peer state with three remote sessions, each ICE/DTLS/SRTP/SDP and bounded queues; common microphone capture and Opus encode where negotiation permits; per-peer jitter/decode, saturating mix, independent mute/gain and teardown, one selected video only; generation-aware routing, independent restart, no global RTC cleanup while remaining peers active. Preserve 1:1 and standard LiveKit.
- [ ] Matrix: 2/3/4 total participants, Vita + desktop/web, incoming/outgoing, concurrent join, leave/rejoin, fifth rejected, refused consent, stale signal, offer glare, Wi-Fi/NAT/relay if officially supported, muted/deafened, video source switch, 30/60 minute stress; no credentials/peer IP logs. Prove actual audio in every direction before enabling. No guarantee all hosted calls allow direct group mesh.

## P3 — video and final hardware acceptance
- [ ] Real remote webcam and screen-share, independent share audio, H264/VP8/VP9 negotiated codec and resolution, recovery from packet loss; keep 360p fallback and 540p24 as experimental until sustained real-call evidence. Offline lab is not live proof. Test speaker echo, simultaneous speech, headphones and mute/deafen.
- [ ] Repeat suspend/resume, Wi-Fi loss/reconnect, sleep, account switch, repeated call exit/entry, long chat scroll and video close/open, updater/local storage migration without deleting data. Compare stock Vita clocks vs optional CapUnlocker without requiring plugin. Preserve background voice release gate and shared VitaParty; no new work on it in this scope.
- [ ] Proposed performance goals (not measurements): aim at 60 Hz UI (16.7 ms frame budget when drawing), p95 frame <=33.3 ms during typical chat, input feedback <=100 ms, no multi-second Gateway stalls, startup <=10 s warm under same network, no monotonic memory growth in 30-minute stress; record actual numbers and revise based on stock hardware. No artificial FPS claims.

## References
- https://github.com/joaopedr00000/VitaFlux/actions/runs/47590127018
- https://github.com/joaopedr00000/VitaFlux/actions/runs/47583001705
- https://github.com/joaopedr00000/VitaFlux/actions/runs/47541579712
- https://docs.fluxer.com/voice/
- https://docs.fluxer.com/gateway/limits-and-rate-limits/
- https://fluxer.com/roadmap (official future Rust voice system; not current protocol)
- https://support.discord.com/hc/en-us/articles/360040613412-Reduced-Motion-Setting
- Existing ROADMAP.md and BUILD-162-RECOVERY.md are not superseded except by explicit owner decisions. No task checked off solely by code or CI success.


### Adaptive scrolling — owner requirement
- Preserve direct 1:1 finger tracking. On release, derive inertia from the last physical movement velocity, not a constant distance. Slow drags settle quickly; strong flicks travel progressively farther and decelerate more slowly. Bound velocity to 4 native pixels/ms, cap momentum at 850ms, attenuate after a pause, reset on reversal, new touch, controller input, channel/modal change and edges. Low battery retains direct dragging with inertia disabled.
- Initial experimental implementation: chat history only. Host tests cover velocity-dependent distance, symmetry, reverse direction, pause, saturation and frame step stability. Verify on real Vita with 30/60fps rendering, short/long history, media-heavy channels, incoming messages, history pagination, opening menus and switching channels. Compare actual travel, frame pacing and RAM with #188. Tune after owner feedback, not synthetic metrics alone.
- Extend the same tested model to server rail, channels/DMs, member lists, favorites, GIF/media lists and long contextual menus where appropriate; each list has independent bounds and state. No inertial movement across panes or accidental long-press/like. Preserve D-pad precision. Keep visual theme work in its independent PR until both builds pass; no release or merge authorization.
