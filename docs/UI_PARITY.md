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

## 01.32 — on-demand single-camera viewing
LiveKit unmuted video tracks populate static named camera/stream cards with no remote thumbnails or subscriptions until explicitly selected. Stable track SID selection (not changing list index), one selected H264 stream at 360p30, unsubscribe on Back or track removal; no second subscription if unsubscribe signaling fails. Receive assembly, pending AU and UI decode scratch allocated only on explicit selection and freed on return to list; hardware decoder and texture released on return. Camera publisher retains validated 320x240/15 fps encoding and front/rear switching. Own preview uses a 160x120 YUV snapshot at up to 10 Hz and a single RGBA texture, mirrored only for front local preview, automatically freed/suppressed whenever a remote active video exists. Outbound camera stays on when viewing or returning to the list; exiting the video modal still disables the camera for privacy. Expanded call cards display static CAM badges and allow tap/X to watch an advertised video; gain/mute controls remain. Host tests cover selection stability, track disappearance and preview policy. Actual memory/performance and camera interop require hardware test.

## 01.33 — media / expression parity experiment
Port exact-length streaming downloads from TPC beta2 b405eaef89074818a00b50ce7b119c927b0c05a9: Content-Length, chunked framing and clean EOF; retain authorized Fluxer metadata, credential allowlist, bounded buffers, cancellation, temporary file and atomic rename. Import TPC MP4 player with DMA/native viewport/pacing, keeping 16 MiB compressed playback cap and Fluxer URL policy. Rich embed author/title/description/fields and first Fluxer sticker rendering; forwarded snapshots must never masquerade as downloadable attachments of the containing message. GIF trending/search and server sticker selector use actual Fluxer APIs, bounded to 24 text results (no thumbnails). GIF selection sends the provider page URL as a normal message; stickers use sticker_ids. No automatic URL opening. No Discord /interactions or poll request: official Fluxer message response/request schemas currently have no component execution or native poll schema. Existing calls/preview and clock unchanged. Test physical behavior before release.

## 01.34 — visual experimental
Two-card create/join community modal, no Discord import; default Fluxer avatar artwork, corrected group icon route and 128px requests; presence rings, voice locks based on explicit everyone deny CONNECT/VIEW_CHANNEL, channel limit, live label from gateway self_stream, bot profile flag from observed author/profile metadata, human-readable call duration. Existing emoji atlas remains the renderer; full emoji coverage and visual hardware validation pending. Community creation currently accepts a name, with no new image upload UI. Folder editing actions are no longer in the add-community modal. Release gated on host tests, Vita build, archive and checksum verification; prerelease only.

Follow-up: mixed-font clipping measures the same emoji-aware renderer and truncates at UTF-8/emoji cluster boundaries; private DM/group calls explicitly display a lock (not an encryption claim). Call records use compact system rows. Static avatar fallback strips animated hash prefix for PNG requests. Full visual parity still requires device testing.

## 01.35 visual hotfix
Circular alpha-masked avatars; consistent static WebP URLs and normalized hash, refreshed group/DM icon metadata, optional channel icons, display-only mention resolution with neutral fallback, compact read control and bold call author/missed call color. P2P transport is not implemented: upstream requires explicit consent, voice grant, peer signaling, ICE/DTLS/SRTP, mesh lifecycle, and admission handling. Keep existing LiveKit SFU path until native P2P is tested. Active-call join action in history remains pending.

## 01.36 — profile and account loading experiment
Add real PATCH /v1/users/@me accent_color integer support, explicit save, HEX input and a bounded preset palette with a local colour swatch. Add profile banner upload with the existing 2 MiB JPEG/PNG path and server-enforced entitlement; no bypass of Plutonium. Profile shows a saved-bio UTF-8 code-point count (inherited keyboard and bio buffer limits remain). During authenticated community loading, display available account name, ID and cached avatar or placeholder. No avatar or user information shown before account unlock. The initial branded splash remains. Build and physical tests required; no release requested.

Still pending: native P2P peer connections and consent (current SFU only); active-call history join; full Markdown bio rendering/editing; animated banner and full picker; background calls; adaptive AEC; Vita screen sharing and non-H264 codecs; native polls and interactions only when the provider exposes supported APIs; instance discovery and self-hosted support; advanced administration and all physical voice/video regression tests.

## 01.37 — LiveArea and introduction lifecycle correction
Bump content revision to 6, use versioned LiveArea asset names, preserve original PNG aliases and the existing title ID. Package a dedicated runtime splash asset. Show the new loading screen during saved-session authentication without account identity until verified; render real account identity for at least 1.6 seconds after it becomes available, pump avatar cache during loading, and log intro transitions without identifiers. Physical test and possible system cache refresh still required. No automatic system database changes or data deletion.

## 01.38 — settings workspace
Native two-pane, clipped scrolling settings with search and focus. Separate global profile, account, blocked users, privacy, connections, billing, themes, notifications, chat, audio, accessibility, language and local advanced preferences. The user settings REST adapter reads authoritative values and PATCHes individual fields with server confirmation; silent calls also affect local ringing. Sensitive media filters are account settings only, not a local classifier. The profile has real pronouns, timezone and visibility, palette, UTF-8 bio and avatar/banner removal. Connection list, visibility and removal, gift inventory counts, premium status and data-export request/status use documented API. Credentials, passkeys, payments, OAuth linking, gift redemption, data/account deletion and voice activity protobuf are not implemented. Physical regression test required. No official release published.

01.38 adds expanded Account/Privacy anchor navigation, front/rear camera selection, persistent local front-camera mirror preference and the existing local-only camera lab. It preserves the legacy settings file layout and tests bitmask/scroll rules on host.

Additional settings integration: list and hide/show owned badges; view active devices (no session hashes or IP in UI state); list and explicitly revoke OAuth application permissions; update voice activity sharing through dedicated API with server cooldown. Device termination and credential/lifecycle changes remain official-client-only.


## Development scope — owner decision, 2026-12-02

The following features are intentionally **out of scope for future VitaFlux builds**, not unfinished requirements or release blockers. This decision supersedes earlier parity checklists and historical notes:

- Changing the Fluxer account email or password.
- Managing two-factor authentication (authenticators and recovery codes) and passkeys. Existing login and authentication compatibility must not be weakened.
- Deactivating or deleting the Fluxer account.
- Local sensitive-media classification and blurring. Preserve existing server-side preference synchronization and access restrictions.
- Purchasing Plutonium or gifts, payment processing and gift redemption. Preserve existing read-only subscription and gift inventory information.
- Publishing the PS Vita screen through screen sharing (capture and encoding). Preserve receiving remote screen shares, existing camera/video functionality and media playback.
- Arbitrary application zoom. Preserve existing font sizes, density and accessibility controls.
- Streamer/privacy mode for screen sharing.

Do not schedule these features in subsequent builds unless the project owner explicitly revises this decision. Keep already implemented functionality, account safety and local security intact. Prioritize stability, performance, usability and tests of supported functions. This documentation-only decision does not change the executable, version or existing releases.

## 01.40 — contextual R and server member list
R, notification shortcut and member header open the contextual guild panel in a guild, or the original friends/personal inbox in DMs. The new guild view consumes Fluxer Gateway Lazy Request (op 14) GUILD_MEMBER_LIST_UPDATE SYNC windows 0–99 and 100–199: server group IDs/counts/order, member presence and bot identity; resolves role names/colors and owner from guild REST endpoints. No invented staff/BOT group. Bounded list, explicit refresh. Mention tab uses the recent mentions endpoint with role/everyone mentions enabled, filters to accessible channels in the selected guild, and opens the specific message using existing around-message navigation. Up to four pages / 64 entries; no claim of exhaustive history. Existing call modal controls unchanged. Experimental build; hardware/API integration tests pending.

## 01.41 — VP8 reception lab
Negotiate H.264 and VP8 receive payload types, parse RFC 7741 RTP payload descriptor and assemble bounded frames. VP8 keyframes are checked before allocating decoder state; source limit 640x360 or 360x640, libvpx one decode thread, single selected stream, no change to H.264 camera publication. Show actual received codec and FPS. Software decode is experimental; real sender must supply a compatible layer, no server transcode assumption. VP9/AV1 not implemented. Native compile and hardware tests pending.

## Owner scope update (2026-12-02)
Discard proposed complete Markdown bio editor, animated banners, username change and per-community profiles. Keep the existing global profile features. Prioritize VP8 360p, future DAVE/MLS voice migration preparation, self-hosted instance isolation and official-client-inspired visual parity.

### DAVE/MLS preparation
The admission policy now separates legacy LiveKit permission from unsupported mandatory E2EE, P2P and unknown transport. Current grant e2ee_key is checked including non-string unexpected forms. No new wire fields are invented. Future adapter must implement QUIC, authenticated MLS membership, DAVE frame protection, key epochs, replay protection and fail-closed admission before opening microphone/camera. Never silently fall back when a call requires DAVE. This does not implement or advertise actual end-to-end encryption.

### First isolated self-hosted package mode
Manual CI workflow_dispatch input instance_origin accepts a canonical lowercase DNS HTTPS origin. A disposable source tree is namespaced by SHA-256 of the origin, with separate title ID, vault/cache/settings/download paths and no official updater. Discovery accepts only same-origin HTTPS public API (/ or /api), WSS Gateway, /media media proxy, root webapp; TLS hostname and certificate verification unchanged, credential-bearing redirects denied. QR opens the chosen server. Voice grant accepts same-origin WSS only. This is a restrictive initial single-origin reverse-proxy build, not yet a runtime instance picker or general support for separate domains, arbitrary ports, private CAs or federation. No instance tested yet; requires a real instance with handoff support. Do not install official VPK over instance VPK. Origin changes require a fresh build.

### Visual parity
Refine contextual member/mention tab bar with theme-consistent selected underline, semantic icons, muted inactive labels and compact bot badge. Keep official role names and colors unchanged. More screens, animation and pixel comparison on hardware remain ongoing.

VP8 host tests also encode a real 640×360 keyframe, fragment/reassemble it and decode with libvpx, and cover missing whole frames. These tests establish format compatibility on the host only. Bundled libvpx license and patent grant.

### 01.41 — contextual R drawer correction
The server member/mention drawer is no longer full-screen. It uses the existing private-message notification panel's ND_X / ND_W (344 px) bounds, header/tab dimensions, background, and dismissal behavior. Normal server chat remains visible behind the drawer; touch outside, R or Circle closes it. Role colors, server group names, presence, bot/owner marks, mention count and direct message jumps remain intact. Native hardware visual verification pending.

### Persistent state cache (01.41)
Encrypted per-account cache using existing vault-derived AES-GCM privatefile and atomic writes; 32 channel slots (50 most recent REST messages each), 16 member-list slots scoped by guild and channel (200 rows), 1 relationship slot. 768 KiB maximum payload per slot; exact scope verified, collisions miss; no cache in temporary locked-vault sessions. Restore chat on the fetch worker before network; never cache around/older pages. Authoritative fetch replaces stale chat; permission failures clear cached chat. Friend list restored after authenticated identity, then READY/60s REST revalidation; guild icon hashes revalidated every 120s and GUILD_UPDATE, user avatars on USER_UPDATE and refreshed list. Member drawer retains same-scope rows, restores on gateway worker and revalidates every 60s; cached presence unknown until sync. Identical snapshots skip writes. Existing encrypted image cache retained: changed avatar/icon hashes request new URLs. No offline login or claim of exhaustive incremental synchronization; REST still fetches full bounded windows. Physical tests pending.

### Locked voice channels and cache consistency
Shared open_channel UI and voice_join adapter now reject channels marked locked by the same visual metadata predicate before queueing a connection. An existing connected call may still open its own card. No change to the current lock inference (everyone deny CONNECT/VIEW_CHANNEL); full effective role-overwrite evaluation remains a separate improvement. Member snapshots are only persisted once both authoritative SYNC windows have arrived; cached presence remains unknown until then. Role metadata is discarded across guild switches, explicit forbidden/not found invalidates the selected member snapshot, channel deletion invalidates its chat cache. Full validation on console pending.

### Discovery and compact call entry
Public Explore uses POST /v1/discovery/guilds/{guild_id}/join (official API, 204), not an invitation code. Confirm a selection by tapping again, reject parallel joins, display HTTP-based errors, merge authenticated guild/channel data via GUILD_CREATE and a REST fallback without duplicate channels. Calls entered or accepted via touch/controller stay minimized; global bottom-left voice bar remains the explicit expand control, redundant in-chat compact card disabled. Hardware validation pending.

### Private call layout correction
Override the previous global-only compact call decision: preserve ThePurpleChat's embedded desktop-style call card above the active DM/group DM conversation, with avatars and original controls; server calls remain in the bottom-left global voice bar. Starting/accepting calls does not automatically expand a full-screen panel. Explicit expand controls remain available. Hardware layout verification pending.

### Effective voice permission correction
Replaces visual lock admission. On a separate join worker, query the authenticated channel, guild and current member, validate matching identifiers, resolve owner/administrator and 64-bit role permissions, then apply everyone, aggregate role and member overwrites in documented order. Require VIEW_CHANNEL and CONNECT. Refuse before queueing or switching calls on denied or incomplete data; show distinct messages. The server remains authoritative for final admission. Visual lock continues to indicate general restriction. The original ThePurpleChat embedded private call layout from the previous commit is retained, with server calls minimized. Host tests cover owner, administrator, role allow/deny precedence, member overwrite and malformed masks. Real server and console tests pending.

### Post-build 109 UI polish
UTC listbox with fixed offset IANA zones and representative fractional/region choices (standard offset labels; regional DST can change). Existing privacy visibility unchanged. Suppress permission-check progress toast, preserve actual permission validation and errors. Private calls start compact. Double-tap same server icon within 550 ms opens native-style context menu: create multi-select folder, rename/remove, mute/unmute via existing API, mark read, server info/invite/leave, copy server ID. Folder display/persistence reuse ThePurpleChat local per-account overrides, not server-side sync. Paste button in message composer and controller formatting toolbar inserts app-copied text at caret within UTF-16 limit, excludes passwords; no undocumented system clipboard read. Host tests cover UTC labels and surrogate-safe paste. Physical UI verification pending.

### Folder synchronization experiment
GET/PATCH /v1/users/@me/settings guild_folders, READY/USER_SETTINGS_UPDATE and 120s refresh. Edit fresh full JSON, retain unknown guild IDs and metadata, publish remote order/membership atomically. Create/rename/remove no longer silently write local only. Explicit import local groups only when at least two members can be moved without replacing a remote named folder. Existing legacy local overrides remain on disk and are ignored after authoritative sync. Open/collapsed state stays local. No server CAS for guild_folders; observed concurrent layout updates cause an abort, but simultaneous cross-device edits may still race. Host tests and console interop pending.
