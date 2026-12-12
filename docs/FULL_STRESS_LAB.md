# Full Stress Lab 0.1 — offline ablation prototype

Separate VPK `VitaFluxer-Stress-Lab.vpk`, title ID `VFSTRSL01`, based on the 01.41 Beta 1 video lab. Never replaces the client or accesses its accounts, tokens, saved messages or network. No release or updater publication. This branch is experimental; device and build validation are required.

## What the first increment measures

- Existing Video Lab decoder and presentation paths, with paced 1080p30 H.264 -> 540p30 NV12 output or heavier 540p30 VP9 software decode (two VPx threads).
- Concurrent synthetic I420 moving frames encoded with the same minih264 encoder and 320x240/15fps configuration as the camera publisher. No physical camera or RTP transmission yet.
- Concurrent 16kHz Opus encoding, three independent decode states, mixed far-end samples and the existing SpeexDSP echo/noise processing helper. No microphone, speaker, actual remote tracks or network transport.
- 50 synthetic MESSAGE_CREATE-shaped events per second (about one-third direct messages). Real Jansson parsing, bounded 256-entry test history and a lightweight independent notification-formatting model. This is not the production Gateway, store, media cache, notification renderer or sound playback.
- Per-phase three visible user-core system-wide CPU busy percentage, minimum free system user memory and CDRAM, completed worker operations, mean/max worker service times, service deadline misses and existing decoder/presentation latency metrics. Free system memory is not live heap allocation. GPU timing is not GPU utilization. No fourth-core or clock changes requested.

## Matrix

Mask 15 full; 11 without message parsing/history model; 7 without notification model; 14 without synthetic camera encode; 13 without voice/DSP; 3 without both background-event work models; 0 video only (event source generator remains active in every mask). Two rounds in opposite order for comparable phases. Each clip is reopened/repeated; this is not continuous transport. Compare within the same codec, clocks, fixture and round. Neither an invalid run nor a partial report establishes savings.

START: short AVC ablation (two clip repetitions per phase). X: extended AVC ablation (five). Triangle: extended VP9 ablation. Square: 30 minutes of repeated all-on VP9 phases. Circle: stop and save. Reports in `ux0:data/VFSTRESS-01/run-NNNN/stress-01-NNNN.txt`. Use `python3 tools/analyze_stress_lab.py REPORT` for paired FPS, CPU percentage-point and free-memory differences.

## Required integrated follow-up (not implemented in 0.1)

- Add compile-time offline replay hooks to the real `src/port.c` Gateway MESSAGE_CREATE/UPDATE, presence, typing, unread, notification and store path, with synthetic accounts, guilds, DMs and channels. Exercise exact dispatch, queue wait and lock timings, not a mock cache. No production account, real traffic, external server or real credentials.
- Run native camera capture or deterministic camera-frame injection through the actual camera worker, RTP assembly, receive/decode path, Opus RX/TX, real mixer, notifications and native call screen concurrently. Add controlled local transport/jitter/loss replay. Keep microphone/physical camera opt-in and no upload.
- Test equal input traces, seeded burst profiles (1/5/10/25/50/100 events/s) including DM, guild mentions, reactions, typing, presence, rich embeds, animated avatars, image attachments and cached/uncached assets; bounded queues and rate limits.
- Compare full workload versus disabling only background message hydration, only previews/media, only sound/banner, only presence/typing, batching store changes and coalescing UI redraws. Do NOT stop Gateway heartbeats, call/voice state, security events or session handling. Preserve unread/mentions and durable cursors; after call rehydrate from authoritative history with bounded backfill and deduplication. Test loss/reconnect and account isolation.
- Measure allocation/free high-water and retained bytes by subsystem, queue depth and dwell time, p50/p95/p99 render/decode/audio service, underruns, missing messages, input latency, clock/temperature/battery, per-thread CPU time if supported, and actual presented unique frames. Report total CPU percentage points and relative reduction separately. GPU utilization only if measured by a verified counter.
- Use warmup, stable-clock baseline, identical runs, reverse/randomized order and repeat trials; compare medians/variation. Add long uninterrupted 30 min / 2 h phases, watchdog and crash recovery. Validate on physical Vita with stock clocks first, then optional CapUnlocker. No public release until owner approval.

Do not infer real app savings from the synthetic prototype. It isolates codec/processing contention and verifies the method before production-path instrumentation.
