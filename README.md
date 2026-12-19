# MountainFlight — raylib + Jolt Physics (C++20)

A third-person planetary flight prototype. You fly a salvage ship, seen from behind, over a procedurally generated world: seas, coral islands, volcanoes, canyons, limestone towers, lakes, swamps, savanna, deserts, salt flats, autumn woods, mountains and polar ice. It has Jolt collision, clouds, an atmospheric transition and a curved planet seen from high up. The only picture file is `assets/hull.png`, the ship's plating.

## Windows (VS Code + Visual Studio 2026 compiler)

Needs **Visual Studio 2026** with **Desktop development with C++** (this includes CMake), **Git**, and the VS Code **C/C++** and **CMake Tools** extensions.

1. Open this folder (the one containing `CMakeLists.txt`, not `src`) in VS Code.
2. If prompted, pick the configure preset **Visual Studio 2026 (MSVC x64)**.
3. **Ctrl+Shift+B** builds Debug. **F5** builds and starts the debugger.

Without VS Code, run `scripts/build-windows.bat` to build and launch Release. For Visual Studio 2022, change the generator in `CMakePresets.json` to `Visual Studio 17 2022`.

**Windows binaries after compilation:** `build/Debug/MountainFlight.exe` and `build/Release/MountainFlight.exe`.

## Linux

Install CMake >=3.24, a C++20 compiler, Git, and the raylib platform dependencies (on Debian/Ubuntu: `libasound2-dev libx11-dev libxrandr-dev libxi-dev libgl1-mesa-dev libglu1-mesa-dev libxcursor-dev libxinerama-dev libwayland-dev libxkbcommon-dev`). Then run `./scripts/build-linux.sh`.

## macOS

Install Xcode command line tools, Homebrew Git/CMake. Run:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/MountainFlight
```

**First build needs internet** to fetch raylib 6.2 and Jolt 5.6.0 via CMake FetchContent. Later builds use the cached sources. This ZIP is **source-complete but does not contain a precompiled Windows EXE**.

## Controls

| Control | Action |
|---|---|
| Mouse left / right | Bank like a plane, which also turns it |
| Mouse forward / back | Dive / climb |
| Left / right mouse button | Speed up / slow down (hold), up to 6,000 m/s |
| W / S | Extra forward / reverse thrust |
| A / D or Left / Right | Yaw |
| Up / Down | Pitch (nose up / nose down) |
| Q / E | Strafe left / right |
| Space / C | Vertical thrusters up / down |
| Left Shift | Boost for the keyboard thrusters (245 to 1,500 m/s) |
| V | Switch between the view from behind and the view from the bridge |
| Tab | Re-create the world: a new, random one to explore |
| T | Jump to upper atmosphere (demo shortcut) |
| R | Return to the start of this world |
| F1 | Toggle help |
| F11 | Switch between borderless full screen (default) and a window |
| Esc | Quit |

## Technical notes

- **raylib**: window, input, terrain mesh, planet mesh, mini map, cloud rendering, HUD.
- **Jolt**: `HeightFieldShape` fixed terrain, dynamic sphere ship collider (12 m radius, so the nose can poke into a cliff), zero-gravity 60 Hz physics step, collision response. Controls set desired velocity (arcade flight model).
- **Ship** (`src/ship_builder.h`): built in code from a reference picture, about 52,000 triangles. It casts a shadow on itself and on the ground, its engines glow with speed, and mountains can shade it.
- **Camera** (`ChaseCamera` in `src/flight.h`): turns slightly later than the ship, moves back and widens with speed, and rises when the ground would hide the ship.
- **Procedural world** (`src/world_shaders.h`): the graphics card generates everything at startup, and again from a new random seed when you press Tab. The first world is always the same one. A climate map sets heat, moisture, mountains and continents, with the equator in the middle and poles at the north and south edges. Land heights, rivers, dunes and mesas follow from it, and an erosion filter carves gullies. The region and feature maps then add the special landscapes: volcanoes with lava, canyons, limestone towers, wetlands and lakes, autumn woods, salt flats and painted hills. Icebergs and coral islands appear in cold and warm seas. The map has `16384x16384` heights at 4 m spacing (65.5 km) and repeats seamlessly.
- **Plants** (`src/plants.h`): one possible tree per 8 m cell, chosen by climate: conifers, broadleaf trees, palms, bushes, acacias and cacti. They are real 3D shapes up to 1.7 km away and a painted canopy beyond. Grass is drawn blade by blade up to 170 m away.
- **Sea**: flat at height 0, with waves, surf, sun glitter and polar ice. It is solid, so the ship skims along it.
- **Level of detail**: the ground is a quadtree (CDLOD) with 2 m triangles near the ship and coarser ones further away, blended so that they do not pop.
- **Tuning**: for slower graphics cards, lower `TREE_RANGE`, `LEAF_RANGE`, `GRASS_RANGE` and `FINEST_RANGE` in `src/terrain.cpp`. `PEAK_HEIGHT` in `src/world_shaders.h` sets the mountain height. The textures use about 1.5 GB of graphics memory, and up to about 2 GB while the world is being created.
- **Mini map**: the whole world with north at the top. The same picture covers the planet seen from high up.
- **Atmosphere**: sky gradient locked to the horizon, soft billboard clouds around 1500 m, and a fade from terrain to the spherical planet between about 2800 and 4800 m.
- **Seam caveat**: This is a **visual prototype** with local flat collision geometry and a distant curved-planet representation, not a globally continuous spherical heightfield. On an eventual production implementation, use cube-sphere terrain patches, origin rebasing, and physics terrain streaming.
- **Rendering limits**: no raymarched or volumetric clouds, only the ship casts a moving shadow, no physically based scattering.

## Source layout

- `src/main.cpp`: window, input, physics, planet, clouds, sky and HUD.
- `src/flight.h`: mouse flight controls, the chase camera and their tuning values.
- `src/ship.cpp`, `src/ship.h`: draws the ship and its shadow.
- `src/ship_builder.h`, `src/ship_shaders.h`: the ship's shape and materials.
- `src/parallel.h`: spreads startup work over all processor cores.
- `assets/`: pictures, copied next to the program by the build.
- `src/terrain.cpp`, `src/terrain.h`: runs the world generation, picks the level of detail and draws.
- `src/world_shaders.h`: shaders that generate a world from a seed.
- `src/terrain_shaders.h`: shaders that draw the ground, sea, trees and grass.
- `src/plants.h`: tree and grass shapes.
- `CMakeLists.txt`: version-pinned source dependency management.
- `scripts/`: build launchers.
- `.github/workflows/build.yml`: CI builds for Windows and Linux.

## Suggested next experiments

1. Introduce `TerrainSystem`, `FlightController`, `PhysicsWorld`, `PlanetRenderer`, `AtmosphereRenderer` classes.
2. Add a GPU-based atmospheric-scattering shader and depth-aware cloud layer.
3. Replace coarse planet texture with a cube-sphere terrain LOD system.
4. Add rolling/rotating rigid bodies, obstacles, terrain collision events and rescue targets.
5. Add floating origin, double-precision orbital positioning and patch streaming.
