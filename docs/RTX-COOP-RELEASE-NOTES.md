# Imported RTX and co-op working copy

The initial GitHub import starts from Starship commit `3322643f0bbf80d2f8f7e1c0d2c4c578515f6c90`. The fork's `main` and HarbourMasters upstream `main` both pointed to that commit when checked on 2026-12-28. The local working copy supplies the additional changes below.

## Included behavior

- Shared co-op campaign, player customization, progression and synchronization.
- Optional Windows RTX full-window and separate-preview rendering, with the native HUD and reticle.
- Procedural water, skies, clouds, nebulae, planets, shader explosions, emissive effects and dynamic lighting.
- Macbeth ending camera ownership and route handoff, including the eight switch lamps and lever pull on clients.
- Optional independent Arwing mouse aim: left-click fires, hold charges, release fires a charged shot. Disabled by default.
- Meteo's procedural planet is suppressed through every warp-entry cinematic state and throughout the warp level.
- Sector Y robot and boss eye masks, warm ship headlights with dynamic light spill, and faint moving thruster volumes.

RTX remains disabled on startup. Credits changes remain deferred.

## Prior local verification

The original working folder passed a Windows Release build and extracted-package startup checks. Three co-op processes using a local test transport completed Macbeth's ending against an independent single-player reference: recorded camera coordinates matched at the same cinematic frames, all eight switch indicators were green, and the lever was pulled. This did not verify internet/P2P transport. One earlier test encountered an audio crash; subsequent complete ending tests passed.

Corneria gameplay checks exercised mouse movement and charge/release. Sector Y runtime checks observed emissive surfaces, dynamic headlights and moving boss thrust without renderer errors. Texture-mask checks isolated light pixels from hull pixels. A focused visibility check exercised Meteo's normal and warp planet states.

Temporary autostart, transport and telemetry drivers used in those checks are not part of the production source. The GitHub synchronization passed a clean Windows Release build with RTX support enabled, startup with RTX disabled, startup with the compatible local RTX runtime, and fresh/repeated engine-patch checks. Internet/P2P and a new full campaign run were not part of the synchronization checks.
