# Port status

Pinned full source snapshot is checked out at upstream/ by CI (not duplicated in this repository). Build selectively links audited reusable source files: network, TLS and CA handling, UI primitives, glyph/emoji rendering, theme, inline keyboard, translation engine. Source and license are preserved at https://github.com/joaopedr00000/ThePurpleChat/tree/ec245cc9aff5d80ec12885f40f5ad53a2ffc6769. No Discord login, gateway, updater, token store, API, voice, CDN image loader or old application main is linked. Image lookup is intentionally a no-network placeholder; settings are in RAM.

New Fluxer provider uses instance discovery, desktop handoff, current user, guilds, visible channels, private channels, message listing/sending and manual refresh. No token/password persisted. Requests are synchronous; 429 backoff is honored, no retries on send. No real account tests yet. Official host restriction for first build; self-hosted instances are deferred. The old client UI browser is not yet ported in full. Gateway event handling, secure persistence, local notifications, media, automatic updates, audio/voice, touch, and remaining UI are planned but not implemented. Reuse original components only after isolating provider endpoints and storage paths.

Docs: https://docs.fluxer.com/ and https://docs.fluxer.com/http-api/authentication/

## Console test
Enable Wi-Fi, X to start handoff; approve displayed code on an already signed-in Fluxer device, X to check. Never share code or tokens. L/R focus communities/channels/messages; X selects; Triangle DMs; SELECT refresh; Square opens composer and explicitly sending commits the message; Start theme; O exit. Use a test account and test channel. Report HTTP status only, never credentials. No Gateway yet.
