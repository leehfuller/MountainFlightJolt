# Prototype architecture and extension points

## Update loop

The application captures input at the rendered frame rate, derives a world-space desired linear velocity, and advances the Jolt simulation at a fixed 60 Hz via an accumulator. Jolt's simulated dynamic sphere is authoritative for the ship position, and the camera is derived from it. Yaw and pitch are currently purely kinematic view controls, deliberately separate from rigid-body angular dynamics for simpler experimentation.

## Terrain and collision

At startup `Terrain` runs the shaders in `src/world_shaders.h` in order: climate, region and feature maps (special landscapes), land, erosion, a light blur, a surface map (normal, sun shadow, ambient occlusion), the plant map, the mini map and the close-up textures. Everything repeats every 65,536 m. Heights are read back to the CPU for culling and physics, and the plant map to skip empty tree tiles.

Trees and grass are instanced. The vertex shader looks up its own cell in the plant map, so there are no per-plant buffers. The ground shader uses the same lookup to draw tree shadows. `plantPosition()` is shared by both, so keep it in one place.

`Terrain::draw` walks a quadtree and draws every node with the same 64x64 grid. The vertex shader places the grid on the height map and morphs it towards the next coarser level, so there are no cracks or pops. The renderer draws whichever repeats of the map are in range. After each physics step the ship is wrapped back into the first copy, which is invisible because the world, clouds included, has the same period.

Heights are stored as 16-bit values between `TERRAIN_LOW` and `TERRAIN_LOW + TERRAIN_SPAN` (5 cm steps). raylib has no such texture format, so `terrain.cpp` creates it with OpenGL directly. Noise cell counts in the shaders are given per `REGION` (32,768 m), and the world is a whole number of regions wide.

Collision is 64 Jolt `HeightFieldShapeSettings` tiles, prepared in parallel and repeated one tile past the edge of the map. They have one sample every 8 m, each the highest of the heights around it, so the ship can rest a few metres above steep ground. Trees, grass and small rocks have no collision.

Jolt limits every body to 500 m/s by default, so the ship sets `mMaxLinearVelocity` from `FlightControls::MAX_SPEED`. The controls set the ship velocity on every step, so it keeps pushing into the ground on contact. `mLinearCastThreshold` is lowered so that Jolt sweeps the ship at all flight speeds; with the default value it could be forced through the terrain at normal speed.

## Planet and atmosphere

The render planet is a sphere centered `(0,-6000,0)` with radius `6000`, giving a ground tangent at local `y=0`. That visual representation is displayed above about 2,800 m. It is covered with the mini map and turned so that the ship is above its real position. Cloud puffs are drawn in a layer near `y=1500`. The sky background gradually shifts from daylight blue to deep space. The planet is visual-only: these are not world-space spherical collision coordinates. The cloud geometry is illustrative, not volumetric scattering.

## Ship and camera

`ShipBuilder` makes one mesh. Vertex colours hold the baked sky visibility, a random value, the paint marking and the material number, and the fragment shader in `ship_shaders.h` draws each material. `ShipModel::castShadow` draws the ship from the sun into a small depth map, which the ship shader and the ground shader both read. `ChaseCamera` smooths directions, not positions, so the ship stays in view at any speed. `drawScene` in `main.cpp` draws everything except the instruments.

## New worlds

`World` in `main.cpp` owns everything that belongs to one world: terrain, planet, starting place and physics. Tab deletes it and makes another with a random seed, which reaches the shaders as `worldSeed`. Seed 0 is the first world, with a hand-picked start. `findStart` picks the others by looking for a clear way ahead, high ground in view, and both land and sea.

## Flight controller

`src/flight.h` holds the mouse flight model. The mouse sets bank and pitch directly and the bank turns the ship. The mouse buttons change a persistent speed. The keyboard (`W/S/Q/E`, Space/C, Shift boost) adds thrust on top, `A/D` yaws and the up/down arrows pitch. Total speed is capped at 3,000 m/s. The ship has zero gravity, and movement is arcade-style rather than inertial. `T` moves to orbital altitude with a downward-looking camera; `R` returns to the initial local terrain.

## Production roadmap

1. Add sunlight and GPU atmosphere/scattering shader (physically plausible optical depth).
2. Stream unique terrain tiles into the existing quadtree instead of repeating one map.
3. For seamless approach from space, switch to a cube-sphere LOD quadtree and a planet-centered double-precision position with floating origin.
4. Upgrade clouds to raymarched volume noise or billboard impostors with terrain shadowing.
5. Add configurable flight model (velocity, damping, acceleration, inertia, banking) and cameras (cockpit/chase/free-look).
6. Add Jolt raycasts, landing pads, solid obstacles and contact events.
7. Separate systems into modules and add unit tests for coordinate transforms, terrain sampling and controller integration.
