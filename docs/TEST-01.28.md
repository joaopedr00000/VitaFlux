# Experimental 01.28 test checklist
- CangaçoDev BR splash, login credits, About, touch/controller menu.
- QR approval: scan from a trusted device, compare code, sign in and complete MFA on official Fluxer page. No poll secret or session token in QR.
- Reconnect during media and gateway loss, maximum three attempts. Explicit hangup cancels. New mic muted.
- Microphone routes, echo lab and speech quality.
- Account selection relaunches process; check no cross-account data.
- Log viewer, session rollover, performance sampling.
- Updater: no unsigned install. Configure the repository variable VF_UPDATE_PUBKEY_HEX with a P-256 public key in DER hex; private key offline. Publish signed VitaFlux.vpk + .sha256 + .manifest + .sig from scripts/sign-release.py as release assets, not Actions artifacts. Verify unchanged resources and restore path on test device before use.
- Still pending: native polls if supported by Fluxer, full acoustic echo cancellation, full live video and screenshare, direct password login with supported captcha flow, complete translation review and provider operations audits. Background explicitly deferred.
