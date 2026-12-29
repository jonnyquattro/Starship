# Two-player co-op test mode

This optional prototype enables a second locally controlled ship on every
non-versus level, using the mission's vehicle. During active gameplay,
player 1 has the upper view and player 2
has the lower view. Each view follows its own ship and displays its own reticle
and lock-on indicator where that vehicle supports them. The primary mission
role owns scripts and shared scrolling. All levels are enabled for testing;
vehicle-specific mechanics and scripted events still need in-game coverage.

## Try it

1. Build this checkout using [BUILDING.md](BUILDING.md) and provide the supported
   game assets described in the repository README.
2. Open the menubar with F1. Under **Settings > Controller > Controller Mapping**,
   assign separate inputs to controller slots 1 and 2.
3. Enable **Enhancements > Gameplay > Two-player co-op test mode (all levels)**.
   The existing saved option remains compatible.
4. Start a new mission. The option is applied when the level initializes;
   enabling it during gameplay requires restarting the mission.
5. After the intro ends, the display splits into two full-width views and player 2
   appears beside Fox. The second ship uses slot 2,
   or slot 1 if the main controller already uses slot 2. Move each controller
   separately and try firing from each ship. Hold the fire button to search for a
   target, then release and press it again to fire the charged shot. Each player's
   search and acquired lock are independent.

The original main controller continues to operate pause and menus. Only the
primary mission role advances the shared path. The companion is hidden during
scripted cutscenes and mission transitions. After the all-range entry cutscene it rejoins beside the leader,
keeping its shields, wings, weapons, bombs and gold rings. Either player can
perform an independent arena U-turn. Either player's death gives the surviving
player the full screen. If player 1 dies first, player 2 takes the primary mission
role while keeping controller identity, equipment, active shots and acquired
locks. The campaign death/retry sequence runs after both ships are down.
There is no mid-mission respawn; a mission retry recreates both ships.
Each view has a player number, shields, boost gauge, bomb counter, gold-ring count
and laser level (1 single, 2 twin, 3 hyper), using a compact row at the top of
each view. The shield gauge has also been raised. Equipment pickups go to the first
ship that collects them; gold-ring shield upgrades and wing repairs belong to
that ship. Checkpoints and route triggers remain controlled by the primary
mission role. Cutscenes use its full-screen view.
Networking, respawning, mission balancing and full campaign support are outside
this prototype. An online client can later use its own full-screen camera; the
player count and displayed camera count are separate in this prototype.

## Validation

The complete Windows x64 Release application was built with MSVC, including the
new menu option. A local source-level smoke
harness checked player count, initialization bounds, companion spawn, audio
pointer ownership, shared rail progression, controller selection, split viewport
geometry, transition layouts and independent lock searches. Audio/rendering boundaries were
stubbed in that harness. These checks do not establish live gameplay behavior;
The user confirmed two-controller flight and the interpolation crash correction.
A further native harness checks first-collector ownership, independent pickup
effects, shield upgrades, all-range rejoining without equipment loss, cutscene
suspension, U-turn camera layouts, and companion death remaining suspended.
Its audio, rendering and hitbox boundaries are stubbed. The updated pickup and
all-range behavior still requires an in-game retest.

The all-level/survivor harness checks level eligibility, either death order,
controller and equipment identity through primary-role transfer, shot and lock
ownership, audio pointer rebinding, rail continuity, both-down death gating,
turret controller selection/shared-path ownership, and HUD row coordinates and
survivor labels. Boundary services are stubbed; these checks do not establish
live behavior for every level.

Laser rendering uses the firing player's upgrade level, and each player's ship
uses its own animation table and wing flash timers. A native regression harness
also checks player 2's actual pickup, gun deployment, emitted shot type, rendered
beam count and hyper texture selection, and actor damage, while player 1 has a
different upgrade level. Rendering, audio and shot-placement boundaries are
stubbed; this extends the pickup test beyond inventory values alone.

## Crash correction

Solar heat drain now uses each active player's own altitude and shields, with
the original drain rates and invincibility setting. Macbeth keeps player 1 in
the Landmaster and spawns player 2 as Arwing air support (Bill's fighter model),
with flight controls, weapons, engine audio and an elevated camera. Mission
progress remains shared. Native checks cover independent heat drain, inactive
ships, shield depletion, invincibility, Macbeth vehicle setup and survivor
identity. Macbeth's train, boss, checkpoints and ending still need live testing
with the mixed vehicles.

Co-op rendering no longer deletes smoke, explosion effects, debris or pickups
just because one camera cannot see them. Updates retain ownership of their
lifetime, allowing the other player's camera to render them. Bomb remote
detonation reads the firing human's controller, including after survivor role
transfer. Player 2 uses Bill's existing fighter model on Arwing missions;
equipment, controls and vehicle selection still follow that human. The model
does not animate detachable Arwing wings. Native checks cover bomb owner input,
the arming delay, survivor controller mapping and existing co-op behavior;
effects and Bill's appearance still need a live gameplay check.

The recorded Corneria crash occurred in the interpolation recorder while opening
an object child. Rendering skips now nest, so an inner building/effect resume
cannot resume recording inside a skipped checkpoint/death camera jump. Both
split-screen cameras are also recorded in the same simulation frame instead of
replacing the first view's recording with the second.

A native regression harness using the actual recorder functions checks nested
skips, 200 two-camera frames, recording resets, and interpolation disabled at
native frame rate. It passes; checkpoint and Corneria gameplay still require a
live retest with the updated executable.

## Online co-op prototype (CoopNet)

Open F1 > Multiplayer > Online co-op (CoopNet). Enter your name, then Host.
The other player can refresh the lobby list or enter the shared lobby code;
passwords are optional. Once both players connect, the host selects a mission
and starts it. Both machines must use the same executable and game archives.
CoopNet provides lobby discovery and peer connection without an IP/port menu.

Each machine displays its player's full-screen view. Input Editor remains the
existing Settings > Controller Mapping menu: bind your local first controller,
regardless of whether you joined as player 1 or 2. Y inversion, rapid fire,
charge preference, bindings, graphics and audio remain local. Mission gameplay
options use the host's session snapshot without overwriting saved client settings.
Equipment and survivor identity retain the local co-op ownership rules. The
client does not write campaign saves; the host owns campaign progress.

This first implementation uses host-ordered input frames, latency-sized input
buffering, retries and simulation checksums. Both engines pause for missing input;
there is no prediction, rollback, late joining or reconnection. Divergence ends
the session with a message. Shared pause and campaign choices still belong to
the host's primary game flow. Full campaign determinism, WAN latency and
mission/death transitions need gameplay testing; the transport test does not
establish those behaviors.

Validation: a native integration harness using the actual CoopNet client and
Starship network module created/joined a private lobby on the live service,
exchanged 100 ordered frames with matching checksums, and checked independent
inputs/preferences through a simulated survivor identity swap. The game boundary
in that harness is simulated. Existing native local co-op checks also pass.

CoopNet source and its AGPL-3.0 license are in third_party/coopnet. libjuice is
pinned by CMake; its license is included in the online test package. This
integration does not import Mario-specific menus or gameplay synchronization.

### Buffered online update

The first network prototype waited every two frames on WAN connections. The
host now measures a peer round trip before automatic start, negotiates an input
buffer (8-24 frames automatically; manual 4-24), and retries pending packets every
25 ms at available receive polls. Automatic sizing uses the 20 Hz rail mission
rate with extra polling/jitter headroom. Higher-rate modes or changing network
conditions may need a larger manual buffer. Configure it in the existing online
lobby panel before starting; both peers use the host's selected buffer. ImGui
shows measured latency, current simulation rate and the negotiated buffer.
Brief waits no longer flash a warning; waits over 150 ms remain visible.

Audio command/reset processing now continues on waiting frames, alongside the
existing audio synthesis loop. A short input tap recorded while waiting gets
one held simulation frame as well as its press edge. Gameplay remains ordered
and waits for actual input; there is still no prediction or rollback, so this
improves throughput at the cost of input latency.

Validation: two clients using the live CoopNet transport plus a delayed receive
boundary exchanged 200 matching frames with 250 ms added each way and 2% dropped
packets. The host ran at 20.1 Hz and the client at 18.8 Hz including startup wait;
each player had one quick tap delivered with a held frame, preserved preferences,
and survivor identity. The game boundary was simulated. A native test of the
actual graphics-thread frame-loop function covered 100 network waits: local audio
and physical input polling continued, while simulation and frame counters stayed
paused. Packet malformed-input checks passed. Sound output and actual mission
performance still require a two-machine gameplay retest.
