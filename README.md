# VitaFluxer

**Um projeto do CangaçoDev BR — an independent client for Fluxer on PS Vita.**

Fluxer and its logo are trademarks of Fluxer Platform AB (Sweden). Fluxer source is AGPL-3.0; its artwork is CC BY-SA 4.0. This project is not an official Fluxer application, endorsed or sponsored by Fluxer Platform AB. See [credits](assets/CREDITS.txt) and [trademark policy](https://fluxer.com/trademark).

Native Fluxer client for PlayStation Vita, derived from ThePurpleChat and Cordless. Credits: Brendon Moncada (Cordless), all Cordless and ThePurpleChat contributors, VitaSDK and libvita2d contributors. MIT license for the reused components; third-party licenses remain applicable.

The upstream snapshot is pinned to ThePurpleChat revision 139b944e8c1fb3dc4858e7a259fa11a06a8ff845. The project is independent and never imports Discord sessions or uses Discord APIs. See docs/PORT.md for migration status.
The native-voice branch adds the full shared UI snapshot, local lock, optional password-protected vault, restart-based account selection, CPU/FPS monitor and experimental call audio settings. See docs/UI_PARITY.md for remaining provider-specific work.

Development priorities: [VitaFluxer roadmap](docs/ROADMAP.md) and [Video Lab 1.0](docs/VIDEO_LAB.md).

## Rename and compatibility
The project is now **VitaFluxer**, formerly VitaFlux, to distinguish it from the unrelated VitaFlux plugin. Title ID `VFLX00001`, existing `ux0:data/VitaFlux/` and `ux0:Downloads/VitaFlux/` folders, vault derivation labels and legacy signed updater asset names are unchanged. Beta builds use `VitaFluxer.vpk`; future stable signed release publishing must still provide the legacy `VitaFlux.vpk` asset and its matching manifest/signature/checksum for older clients. No migration or uninstall required for the existing client. GitHub repository URL remains unchanged until its owner renames it in Settings. VitaParty remains a separate lab. Existing supplied artwork is unchanged.

## Public beta 1
See [release notes](docs/RELEASE-01.41-BETA1.md). Manual installation only; background voice is excluded. The source for this beta is tagged on publication.
