# MountainFlight 0.1.0

Snapshot of main at `71e7a9d`. MountainFlight is a planetary flight prototype with a rescue and survival loop. The latest phase gives players a reason to land in dangerous territory. They can bring scientists aboard while evading enemies, but the ship has no offensive weapon yet.

## What players can do

- Explore a procedurally generated planet from the seabed through cities, mountain ranges and polar regions to orbit. Fly past satellites and a rotating station to a moon with five mining colonies.
- Switch between chase and bridge views, boost, hover, land and take off. Land near scientists and wait for them to board. The HUD counts rescues.
- Evade Reaper aircraft, sea creatures, orbital enemies, tanks and gun emplacements. Plasma and collisions damage the shield. When the ship breaks apart, the camera follows the wreckage until a replacement arrives.

## Engineering state

The C++20 application uses raylib 6.2 and Jolt Physics 5.6.0. [The game loop](src/main.cpp) coordinates flight, fixed 60 Hz physics, encounters and rendering. Double-precision world coordinates and camera-relative rendering support travel across planetary distances.

Terrain and city streaming, background collision preparation, reusable graphics buffers, shader warm-up and dynamic rendering resolution address frame stalls. Their effectiveness still needs runtime measurement. [Project notes](PROJECT_NOTES.md) describe the architecture.

## Verification and next steps

The existing Windows Release build passed an incremental single-worker build. The [CI workflow](.github/workflows/build.yml) builds and packages Windows and Linux releases. macOS has manual build instructions. This review did not verify a clean build, other platforms or live gameplay. No automated gameplay tests were found.

1. Play through a guarded rescue, ship loss and respawn. Check the rescue count and shield state at each step.
2. Measure startup time and frame times during ocean entry, city approaches and lunar travel.
3. For the next gameplay milestone, decide whether rescues should remain evasion-focused or introduce the weapon proposed in the [README](README.md). Other documented ideas include sound, tree collisions, storm effects and a rotating planet.
