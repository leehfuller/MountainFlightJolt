# MountainFlight — raylib + Jolt Physics (C++20)

A third-person planetary flight prototype. You fly a salvage ship, seen from behind, around a whole round planet, and on to its moon: seas, coral islands, volcanoes, canyons, limestone towers, lakes, swamps, savanna, deserts, salt flats, fjords, rice terraces, stone forests, hot springs, crater lakes, glaciers, autumn and blossom woods, farmland, cities, mountains and polar ice. You can fly from the bottom of the sea to orbit without a break. Scientists wait to be rescued: you land beside them, and they climb aboard. The Reapers, biomechanical aliens, hunt your ship with plasma: interceptors in the air, Leviathans at sea, Eclipses in orbit, and gun emplacements and tanks on the ground. A shield takes the hits and the crashes, and when it fails, the ship blows up and its pieces fall to the ground. Four kinds of satellites and a space station with a turning ring circle the planet. The moon has craters, mountains and five mining colonies, different in every world. The only picture files are the platings of these ships and the pictures of the cities, in `assets/`.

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

Each new world opens with a flight through a rotating starfield. The teal bar at the bottom right tracks renderer setup, terrain generation and shader warm-up. Once the world is ready, the ship turns toward the planet from 65 km up. Take control when the HUD appears.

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
| L | Land, and take off again. The left mouse button, W and Space also take off. While the ship stands, the mouse looks around it |
| Left Shift | Boost for the keyboard thrusters (245 to 1,500 m/s) |
| V | Switch between the view from behind and the view from the bridge |
| Tab | Re-create the world: a new, random one to explore (every start of the game gives one too) |
| T | Go to orbit, 80 km up, where the station and the satellites are |
| M | Go to the moon. Each further press goes to the next colony there. T or R brings you back |
| R | Return to the low-altitude starting point |
| F1 | Toggle help |
| F11 | Switch between borderless full screen (default) and a window |
| Esc | Quit |

Rescue a scientist: follow the green mark to the beam of light, and press **L** when you are near and less than 450 m up. The ship brakes, levels itself, puts out its legs and lowers a ramp. It also lands by itself when it is slow and low beside somebody. Land within 220 m, and the scientist runs to the ship and climbs the ramp. It needs dry ground that is not too steep. There are eight on the planet, and geologists near the colonies of the moon.

Stay alive: the shield stops about eight hits of plasma, and a crash costs more the faster it is. After five seconds without a hit it fills up again. A hit without a shield destroys the ship. Eight seconds later you get another one near the wreck, and the people whom you have rescued stay rescued. Speed helps: above some 500 m/s hardly anything hits you.

To fly to the moon yourself, climb to some 40 km, follow the mark that says MOON, and give full speed. Far from everything the ship goes up to nine times as fast as its speed control says, so the way takes about a minute, and it slows down by itself before it arrives. Near the moon the maps show the moon.

The top map shows the whole planet with north at the top, and the dark half is where it is night. The map below it shows 12 km around the ship, with the nose pointing up. Yellow squares and circles are cities, red dots are Reapers of all kinds, in the air and on the ground, and green dots are people to rescue.

## Technical notes

- **Planet** (`TerrainSystem`): a cube-sphere with a radius of 166.9 km, so one trip around it is 1,048 km. Six quadtrees of tiles are generated on the graphics card when you come near them, from noise in 3D, so there are no seams and no edges. The finest tiles have a height every 4 m. At most 900 tiles are kept.
- **Precision**: positions are doubles with their origin in the middle of the planet. The scene is drawn relative to the camera, with a logarithmic depth buffer that covers a blade of grass and the whole globe at once. Jolt's origin follows the ship.
- **Drawing the ground** (`PlanetRenderer`): CDLOD with 2 m triangles near the ship, blended so that they do not pop. Trees are real 3D shapes near the ship and a painted canopy beyond. Grass is drawn blade by blade.
- **Air** (`AtmosphereRenderer`): scattering of sunlight in air with Rayleigh, dust and ozone, worked out on the graphics card every frame. The sun stands still, so the planet has a day side, sunsets and a night side.
- **Physics** (`PhysicsWorld`): Jolt at 60 Hz. The ground near the ship is made of `HeightFieldShape` tiles, built on another thread and removed behind the ship. Gravity points to the middle of the planet. The ship is a ball of 12 m radius without gravity, so its nose can poke into a cliff. The sea is not solid: the ship dives in and is slowed down to 420 m/s there, and things float or sink in it.
- **Things** (`WorldObjects`): boulders, crates and barrels roll and tumble. Rock spires and radio masts stand in the way. Impacts make dust and sparks, shake the view and cost speed. Fire and smoke are in there too.
- **Scientists** (`Expedition`, `ScientistModel`): a field scientist in a yellow suit and a lunar geologist in a white and orange one, each a single mesh with 15 bones that the shader bends. They look around, wander near their camp, wave when you come near, crouch when a Reaper does, run to a ship that has landed, and climb its ramp. Whoever is rescued is replaced by somebody else, further away.
- **Landing** (`Lander` in `src/landing.h`): the ship goes down by itself and leans with the ground. Each of its four legs reaches for the ground below it, and the ramp hangs down as far as it has to.
- **Ground forces** (`GroundForces`): the Sentinel is a gun that stands still, with a turning base and jaws that rise. The Stalker is a fast, low tank with one lance, and the Behemoth a heavy one on four tracks with two cannons. One or more of them guard most camps, and others patrol. Tanks follow the ground, look for a way around water, cliffs and towns, and circle around the ship. Their turrets turn on their own, the tracks run as fast as they drive, plasma gathers before a shot, and cracks in their armour glow.
- **Plasma** (`PlasmaFire`): everybody who shoots aims ahead of the ship, less exactly the further away and the faster it is, and they take turns to start. Hills stop it.
- **Shield and wreckage** (`Shield`, `Wreckage`): the shield shows as a honeycomb where it is hit, blue when it is full and red when it is nearly gone. When the ship is destroyed, its own hull breaks into 16 pieces, and 26 scraps fly further. All of them are bodies in Jolt that tumble, bounce and burn, also on the moon with its weak gravity, and in orbit they drift apart.
- **Reaper interceptors** (`ReaperPack`, `ReaperModel`): three of them wander around, climb over mountains and come after a ship within 9 km that is less than 9 km up. They fire three times, break off for some twenty seconds and come back. When you leave them behind, they turn up again later. The shader has Fresnel iridescence, pulsing veins, an eye that brightens before a shot, breathing armour, and plasma that gathers between the blades.
- **Reaper Leviathans**: two sea hunters with twin hulls, 120 m long, live in the deep seas nearest to the start. They come after a ship that is less than 4.5 km away and low over the sea or in it, circle around it, follow it down and shoot from up to 2.2 km. Their armour is wet and mirrors the sky, the gills glow, and they leave spray, foam and a turquoise light in the water. Parts on the other side of the waves look bent, and sunlight plays on them below.
- **Reaper Eclipses**: two cruisers, 430 m long, some 80 km up. One keeps watch above the ship, is there when you press T, and shoots at a ship within 14 km; the other goes around the planet. Their ring turns and bends the light of what is behind it, electric pulses run from the engines to the claws, and lightning jumps from the ring to the spine.
- **Satellites and station** (`Satellites`, `SatelliteModel`): they look as old as the ship, and share its steel, rust and yellow paint. Three of each satellite and two stations circle the planet some 80 km up. Atlas has a dish that follows your ship when it is near, and panels that turn to the sun. Argus is a telescope with glass that mirrors the planet, and instruments that move. Vulcan works with two arms and keeps its place with thrusters. Pioneer turns slowly and slides its four booms in and out. Horizon is 340 m across: its ring, where people live, turns with the spokes around a spindle that stands still, with a collar of rollers in between. All of them are solid.
- **Sea** (`PlanetRenderer::drawWater`, `SeaLife`, `WaterEffects`): the same tiles hold the sea floor, down to 1.3 km: shelves, reefs, canyons, seamounts, trenches and hot vents. Corals, sponges, sea grass and kelp grow where depth, warmth and light suit them. Schools of fish, sharks, mantas, whales and jellyfish live in fixed places, and wrecks, drowned temples and arches of rock lie on the bottom. The ship throws up a splash when it goes in or out, leaves foam when it skims the waves, and switches on its searchlight in the dark.
- **Weather** (`WeatherSystem`): 48 storms at a time grow, drift east with the wind and fade again in random places, and there is always one some 17 km from the start. Clouds are raymarched through a map of the whole sky that says how cloudy, tall and stormy each place is. They reach from 2.6 km, just above the highest mountains, up to 11 km, where storms spread out into an anvil, with thin ice clouds at 12.5 km. Each frame traces a quarter of the pixels, and the rest comes from the frames before, moved along with the clouds. Below a storm it gets dark, with rain (snow in the cold), lightning, and a rainbow opposite the sun. Pale discs on the maps are storms.
- **Cities** (`Cities`, `CityRenderer`): up to 96 per world, from villages to cities 7 km across, in four styles. The ground is levelled for them and gets streets, squares and parks. Buildings are made of five simple shapes that the graphics card repeats, with windows painted by a shader that light up at night. The sun casts exact shadows in the nearest city. Near the ship, all buildings are solid. Traffic is only a picture.
- **Space** (`src/sky_shaders.h`): from orbit there are cyclones, northern and southern lights, a thin glow of air at night, city lights, the moon and the Milky Way.
- **Moon** (`MoonShape`, `MoonTerrain`): a real ball with a radius of 45 km, 880 km away. Craters of ten sizes lie over dark seas and bright highlands, from 25 km across to holes of a few metres, with rays of fresh dust, rocks, long shadows and no air. Its tiles have a height every metre near the ship and are worked out on spare processor cores. Gravity points to the moon there, and the ground is solid at its exact height.
- **Colonies** (`Colony`, `LunarBuilder`): a command centre, twin habitats, landing platforms with a crane, refineries, and corridors, curves, junctions and airlocks that all share one round port. The plan joins port to port and checks that nothing overlaps. Selene Base follows the reference sheet, and the other four are made up for each world, one of them at night. Dust settles on roofs, paint flakes, windows and lamps shine, solar panels mirror the sky and follow the sun, and radar, dishes, cranes, conveyor belts and rovers move. The lights of a landing platform turn green and run faster when you come near. All buildings are solid.
- **Screens** (`SceneView`, `Hud`, `ChaseCamera::fitted`): any size and shape works, from 4:3 to 32:9 and upright. Wider screens see more at the sides. On ultra-wide ones the panels stay near the middle.
- **Sharpness** (`Sharpness` in `src/frame_timer.h`): if the graphics card needs more than 17.5 ms for a frame, the scene is drawn with fewer pixels, down to half the width and height, and stretched. It gets sharper again when there is time. The instruments are always sharp.
- **Stutters** (`FrameTimer`): every frame that takes longer than 45 ms is written to the log as `FRAME:`, with the parts that took long. The very first start takes some seconds longer, because the graphics driver prepares the shaders behind the loading screen.
- **Tuning**: for slower graphics cards, lower the 160 steps in `drawClouds` in `src/sky_shaders.h`, `LEVEL_REACH` in `src/terrain_system.h` and the ranges at the top of `src/planet_renderer.cpp`. `PEAK_HEIGHT` in `src/world_shaders.h` sets the mountain height.
- **Difficulty**: the damage, range and reload time of each enemy are in `GUNS` in `src/reaper.cpp` and `KINDS` in `src/ground_forces.cpp`. How they take turns and how well they aim is in `src/plasma.h`, and the shield is in `src/shield.h`.
- **Limits**: trees, grass, corals, sea animals and cars have no collision. From above, the sea is see-through only within 4.8 km. Only the ship and the buildings of the nearest city cast exact shadows; other things have a round one.

## Source layout

- `src/main.cpp`: the game loop, the keys, starting places and new worlds.
- `src/hud.h`: instruments, maps and marks.
- `src/flight_controller.h`: mouse flight controls, the chase camera and their tuning values.
- `src/geometry.h`: the shape of the planet, double-precision vectors and local axes.
- `src/terrain_system.*`, `src/world_shaders.h`: generate the planet tile by tile.
- `src/planet_renderer.*`, `src/terrain_shaders.h`, `src/plants.h`: draw the ground, the sea and its floor, plants and corals.
- `src/cities.*`: where cities are, their streets and their buildings.
- `src/city_renderer.*`: draws buildings, traffic and city lights.
- `src/city_skins.h`: the pictures that cover the cities, from `assets/city` and painted.
- `src/sea_life.*`: fish and other sea animals.
- `src/water_effects.*`: splashes, spray, foam, bubbles and water on the window.
- `src/atmosphere_renderer.*`, `src/sky_shaders.h`: air, sky, clouds and the final picture.
- `src/weather.*`: storms, lightning and falling rain or snow.
- `src/physics_world.*`: everything solid.
- `src/world_objects.*`, `src/props.h`: loose things, obstacles, dust, fire and smoke.
- `src/scientists.*`, `src/scientist_builder.h`: the people to rescue, and their models.
- `src/landing.h`: landing, the legs and the ramp. `src/ground.h` knows the ground of the planet and of the moon.
- `src/ground_forces.*`, `src/ground_builder.h`: the Sentinel, the Stalker and the Behemoth.
- `src/plasma.h`: who may shoot, where they aim, and what they hit.
- `src/shield.*`, `src/wreckage.*`: the shield, and what is left when it fails.
- `src/reaper.*`: how the Reapers look and move. `src/bio_builder.h` has the shapes they are made of, and `src/reaper_builder.h`, `src/leviathan_builder.h` and `src/eclipse_builder.h` put each one together.
- `src/moon.*`: the shape of the moon and its tiles.
- `src/colony.*`, `src/lunar_builder.h`: the plans of the colonies, and the parts they are made of.
- `src/moon_renderer.*`, `src/moon_shaders.h`: draw the moon and its colonies.
- `src/ship.*`, `src/ship_builder.h`, `src/ship_shaders.h`: the ship.
- `src/satellites.*`, `src/orbital_builder.h`: the satellites and the space station.
- `src/industrial_builder.h`: plates, girders, pipes and lamps for the ship, everything in orbit and the colonies. `src/machine_builder.h`, `src/machine_shaders.h` and `src/placing.h` add what the last two share.
- `src/frame_timer.h`: finds slow frames and chooses the sharpness.
- `src/scene_view.h`, `src/gpu.h`, `src/parallel.h`: helpers.
- `assets/`: pictures, copied next to the program by the build.
- `CMakeLists.txt`: version-pinned source dependency management.
- `scripts/`: build launchers.
- `.github/workflows/build.yml`: CI builds for Windows and Linux.

## Suggested next experiments

1. Give the ship a weapon, so that the Reapers can be destroyed too.
2. Add sound: engines, wind, impacts and the Reaper's charge.
3. Give tree trunks near the ship collision.
4. Let storms shake the ship and lightning strike it.
5. Let the planet turn, for a changing time of day.
