# Local co-op progression — Build 51

The shared final mission score is added to each player's local lifetime total. Every 100 points awards one random still-locked model or comm avatar. Remainders carry forward, large scores can award multiple unlocks, and rewards do not repeat. There are 164 models and 38 comm avatars; Mission default, Arwing, Bill and Fox are available initially. Alternate portraits share existing character voices; the Gorgon and reporter choices are labelled with their borrowed voices.

The ImGui menu shows lifetime score, progress toward the next unlock and owned choices. New rewards produce a small notification and an achievement sound. “Unlock all for testing” temporarily enables choices without changing permanent ownership.

Profiles save outside the game folder at `%LOCALAPPDATA%/Starship/Coop/profile.json`, with a previous-save backup. A fresh ZIP extraction keeps progression. Two instances using the same Windows account share this profile. Solo final scores also count. Local split-screen uses the same local profile.

Online awards use the host's final mission score. Repeated network records cannot grant duplicate rewards. Late joining baselines historical results so missions finished before joining do not award points. Checkpoints, deaths and intermediate scene transitions do not award scores. Unlocks are local, not a cloud account or cheat-resistant service.

Validation: Release build, native asset/animation and render-boundary checks, character dialogue checks, real profile persistence/failure tests and replica/protocol boundary tests passed. Actual GPU appearance, achievement sound and long-distance two-machine sessions need gameplay testing. The earlier Venom 2 title reset remains unresolved.

Build 52: Developer access requires a password before the testing checkbox appears. Authorization and the toggle are held only in memory and reset when the game closes. Old gCoopUnlockAllForTesting config values are ignored. The profile and backup remain plain JSON; the password gates the UI rather than securing saved progression.

Build 53: top-bar Cheats and Developer tools are consolidated under one Developer tab. Enter the existing password there to reveal Cheats, Tools and Unlock all for testing. Multiplayer customization no longer contains developer access. Authorization resets when the game closes; this is menu access control, not save encryption.
