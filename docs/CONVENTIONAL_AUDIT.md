# Conventional Fluxer feature audit (source review)
As of next-0141 build 152, implementation evidence is source/API wiring, not exhaustive physical verification. Earlier docs are historical, not current parity claims.
## Implemented / present, verify on hardware
- Login handoff QR/manual, saved account vault, multi-account selection (relaunch), DMs/group DMs, guild/channel browsing, message history, read acknowledgements, send/reply/edit/delete, reactions, pins, forwarding, text search, mentions, friends/requests/block/remove, profiles/notes, invite links, community discovery, folders sync, threads/forums and basic moderation (kick/ban/timeout/roles).
- Attachments upload/download, images/GIF/WebP, supported audio/video playback, recording, stickers and GIF search (text results), notifications and sounds, touch/controller, foreground standard and one-to-one P2P calls, individual gain/mute, camera, receive screen share, stream volume/mute.
## Missing / partial or needs confirmation
- Saved messages/bookmarks: official web has SavedMessagesPage, SavedMessageCommands and SavedMessageCreate/Delete; no corresponding implementation identified in VitaFlux port. Add exact API/permissions and state sync.
- Typing indicator/send typing: official ChannelTyping and TypingStart; verify current inherited UI/provider wiring both directions; not established by port audit.
- Notification settings: server mute endpoint present, full per-channel/server notification levels, push/mentions behavior and persistent cross-device settings need parity check.
- Reporting content/user/community: official report flow; no equivalent end-to-end native flow established. Link official reporting or implement verified workflow, never fabricate endpoints.
- Advanced community/channel settings, role permission editing, richer search filters, GIF thumbnails, full emoji/sticker/attachment rendering, call history rejoin: partial or unverified. Polls and interactions only if official Fluxer API supports them (not assumed from Discord).
- Voice: four-person P2P remains protocol-only; VitaParty background and same-call restoration release blockers; no Vita display broadcast implemented; full adaptive echo/noise physical verification and stable standard-call video pending; E2EE migration requires real provider support. Signed updater has no configured trust key; do not release.
- Owner excluded full Markdown bio editor, animated banners, username change, per-community profiles; do not re-add without request.
No new public release. Validate ordinary workflows with physical account/console and cross-device tests before final launch.
