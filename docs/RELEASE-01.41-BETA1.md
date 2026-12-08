# VitaFluxer 01.41 — Public Beta 1

The first public beta of VitaFluxer (formerly VitaFlux), an independent native Fluxer client for PlayStation Vita, by CangaçoDev BR.

This is a beta, not a stable release. The background-call/VitaParty experiment is **not included**. Voice calls run while the client is active.

## Features
- Fluxer communities, channels, direct messages, replies, reactions, typing indicators, presence and custom status.
- Native controller and touchscreen UI, contextual menus, adaptive scrolling, themes, GIFs, emoji and stickers.
- Media attachments, image and video viewers, account switching and optional local app/vault protection.
- Native Opus voice, conventional voice and experimental one-to-one P2P calls; microphone and audio controls, reconnection and queue-latency improvements.
- Experimental webcam video and incoming screen-share viewing; hardware H.264 decoding and guarded software VP8/VP9 paths.
- Local diagnostic logs for troubleshooting.

## Known limitations
- P2P and conventional calls worked in physical tests, including repeated re-entry, but intermittent negotiation and reconnection issues may still occur.
- Some shared streams may require reconnecting; VP8 1080p exceeds the current decoder guard. H.264 is preferred when a compatible format is offered. Frame rate/resolution depend on codec and hardware load.
- GIF preview smoothness and saved-account switching need more device validation. No guaranteed performance target.
- No background calls, native Quick Menu integration or four-person P2P in this beta. The separate VitaParty lab remains experimental.
- This release is a manual-install prerelease. It is intentionally not an automatic signed update; SHA-256 is for integrity checking, not a publisher signature.

## Installation
Download VitaFluxer.vpk, transfer it to a homebrew-enabled Vita and install with VitaShell. Back up existing data before upgrading. Title ID VFLX00001 and existing ux0:data/VitaFlux/ paths remain unchanged; do not uninstall the old client just to rename it. The new name distinguishes this client from the unrelated VitaFlux plugin.

## Feedback
Please report bugs through this repository's Issues, with console model, firmware, build, reproduction steps, and relevant local logs from ux0:data/VitaFlux/logs/ or ux0:data/VitaFlux/log.txt. Review logs before sharing. Never send account vaults, tokens, passwords, or private message contents.

## Thanks
Thank you to Brendon Moncada (Cordless), ThePurpleChat and Cordless contributors, VitaSDK, libvita2d, Fluxer, Phosphor, libdatachannel, Opus, libvpx, Mbed TLS, SpeexDSP, and every tester and contributor who helped improve the app. Special thanks to the community for keeping PS Vita homebrew alive.

VitaFluxer is unofficial and is not endorsed by Fluxer Platform AB or Sony. Third-party credits and licenses are included in the repository/package.
