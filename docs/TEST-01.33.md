# VitaFlux 01.33 — experimental test campaign
Status: code candidate; only camera send/switch was reported working on physical Vita in 01.30. Check every item independently. Report build ID, Vita model, firmware, steps, observed behavior, and redacted session log. Never post session tokens or private messages.
## Priority 1 — files and media
- [ ] Download one original PNG/JPEG, GIF, MP4, WAV, Ogg Opus, ZIP, PDF, VPK; compare hash on PC.
- [ ] Download all attachments in one mixed message. Distinct filenames; no overwriting.
- [ ] Cancel during download; verify partial file removed and completed files intact.
- [ ] Download an older attachment with expired URL; verify fresh metadata.
- [ ] Full-screen image, zoom and original save; GIF/WebP animation; rich embed author/title/fields.
- [ ] MP4 H264 AAC at 360p/480p/720p, pause/seek, audio sync, original save, unsupported format handling.
- [ ] WAV and Ogg Opus play/pause/seek; voice recording, microphone playback and send.
- [ ] Send files/photos/video from gallery and ux0:data/VitaFlux/media.
- [ ] GIF trending, keyword search, result send, server sticker list/send and sticker receive.
## Priority 2 — calls
- [ ] Incoming/outgoing/decline/hangup, voice channels and group calls.
- [ ] Both-way audio, mute/deafen, per-user volume/mute, speech indicator, timer, missed call/history.
- [ ] Join/leave roster live, switch calls, Wi-Fi loss, explicit hangup cancels reconnect.
- [ ] Front/rear camera, local preview, three remote cameras shown static, select only one, back releases buffers, 360p30 output.
- [ ] Call continues during downloads; compare RAM and frame pacing.
## Priority 3 — messaging/community
- [ ] DMs, groups, send/reply/edit/delete, forward, history scroll, pins, search, mentions, reactions, unread/typing.
- [ ] Friends, profiles, blocking, invites, roles and moderation where permitted, channel/folder list, forums and threads, discovery.
- [ ] Bot messages, rich embeds, plain-text commands and reactions; native interactive components not supported by adapter.
- [ ] Account switch, vault, settings, notifications, localization, diagnostics, signed update refusal.
## Remaining / not implemented
Native bot buttons/selects/modals/slash command discovery and polls: official inspected message schemas do not expose equivalent supported operations. Do not submit Discord endpoints. GIF/sticker selector currently text-only. Remote VP8/VP9/AV1, sending screen share, background calls, full acoustic AEC, all advanced admin/instance-specific features and exhaustive Fluxer parity remain pending. This release is not a claim of complete compatibility.
