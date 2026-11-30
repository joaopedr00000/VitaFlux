# Interface migration 01.03

The full pinned ThePurpleChat browser.c, model/store.c, settings, fonts, UI primitives, keyboard and Phosphor icons are compiled from upstream. Changes are generated in CI; upstream repository remains untouched. Login remains the tested Fluxer handoff flow.

Implemented REST adapters: profile, guilds and channels (background), private channels, history, send/reply/edit/delete, relationship list and open DM. Select refreshes the selected channel manually. Gateway and live presence, media, cache, voice, account vault, advanced administration, uploads, search, invites, reactions, polls and other unported endpoints return unavailable/error or have no side effect. No Discord API or gateway is compiled; image cache deliberately returns NULL. Some inherited UI actions/screens remain visible and may show empty results or errors. No persistence of tokens; login required again. No claims of hardware validation. Logs remain in ux0:data/VitaFlux/log.txt.
