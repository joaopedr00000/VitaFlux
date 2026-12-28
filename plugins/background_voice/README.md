# VitaFluxerBackgroundVoice (experimental)

Adapted from **BackgroundVoice by rodi (rodingley)**, MIT:
- https://github.com/rodingley/ThePurpleChat/commit/31f8dc236cd4ca2d6eee329690bf9960beb9369d
- https://github.com/rodingley/ThePurpleChat/commit/49b8a6be83fced24edbd3d53b73ef10872e015cd

This experimental plugin is optional; test ordinary calls in the experimental VPK without it first. The upstream test was a notification sound, not a real phone call. VitaFluxer real WebRTC calls and process coexistence remain unverified.

After powering the Vita completely off and booting, install the VPK. If normal calls and background calls while the app is open work, back up ur0:tai/config.txt, copy VitaFluxerBackgroundVoice.suprx to ur0:tai/ and append the line **ur0:tai/VitaFluxerBackgroundVoice.suprx** under the existing *main section. Reboot and wait at least 30 seconds. Do not run another background app or old experimental VPK concurrently. To disable, remove only that line and reboot.

Open a friend's DM while they are already in conventional voice; hold L+R+START, release, X for listening or Triangle to explicitly permit mic and restoration of the same call. Wait for Ready; try PS/LiveArea and then a light game. Square stops, including pending recovery. Never enable the plugin for a call you do not want restored. Stop testing if system crashes or audio fails; remove plugin from taiHEN config and reboot.

The watchdog requires the exact original authenticated request and nonce, an earlier stage-3 secure-media state, an absent secondary process confirmed by AppMgr, and an active 5-minute lease with no stop marker. It waits ~10s after detecting death and retries at most six launches, never refreshing the signed timestamp. The service revalidates the HMAC, account, expected DM recipient and permitted LiveKit session, and does not unmute before secure media plus expected peer. Clean exits revoke restoration. On boot the watchdog discards old intent before monitoring. Recovery is not guaranteed if a game leaves too little memory or AppMgr rejects its launch. No hook, vault access, token or media data in the plugin.

Logs: ur0:data/VitaFluxerBackgroundVoice.txt and ux0:data/VitaFlux-bg-v3/logs/ (do not send request.bin, keep or account files).
