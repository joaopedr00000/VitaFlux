# VitaFlux 01.33 — experimental media stability

Base: 01.32 b5d860d8706c. Do not mark stable before hardware testing.

- Existing H.264 hardware receiver and one selected remote video; request 640x360 at 30 fps, downscale displayed frames, no guarantee of server transcoding. Publisher remains 320x240/15 fps.
- Exiting video screen no longer turns off the user's camera. Preview is local-only and suspended while remote tracks exist.
- RTC disconnect grace of 5 seconds; bounded rejoin attempts (2, 4, 8, 16, 30 seconds) including loss of gateway during joining. Rejoin remains muted; explicit leave/auth failure cancels retries. Not seamless gateway resume.
- Numeric media bandwidth, encoded/received/displayed FPS, preview count, memory/CPU diagnostics; no credentials or content.
- Bounded still WebP decoding and reduced decoded-image queue pressure, HTTPS allocation/read/size diagnostics. JPEG/PNG/GIF retain existing bounds.

## Hardware tests
1. Start new session log; call desktop user, unmute both and verify bidirectional audio.
2. Enable front camera, verify remote display and local preview. Switch rear. Leave video screen and confirm camera stays on; reopen and disable.
3. Two remote cameras: static indicators, no self preview. Select one, verify playback; return to list and select another. Observe unsubscribe and memory.
4. Test 720p/1080p H.264 screen share, verify output <=640x360/30 fps. Unsupported codecs/sources must be reported.
5. Disconnect Wi-Fi briefly during call and joining. Restore; verify recovery or bounded muted rejoin. Explicit leave cancels retries.
6. Open large images and repeat camera switches; share unique session log.
