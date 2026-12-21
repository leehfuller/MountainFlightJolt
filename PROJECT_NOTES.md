# Architecture and extension points

## One frame

`Game::frame` in `main.cpp` reads the keys, moves the ship with `FlightController`, advances `PhysicsWorld` in steps of 1/60 s, handles impacts and rescues, and draws. What is drawn lies between the last two physics steps, so motion stays smooth at any frame rate.

Drawing order: `AtmosphereRenderer::begin`, all solid things, `PlanetRenderer::drawWater` (it blends over what is below it and writes depth), `drawSky` (sky, then clouds; under water the deep and the rays of light instead), all see-through things, `finish`, and the HUD.

## Loading animation

On Windows, LoadingDisplay presents the ship, starfield and progress bar in a Direct3D 11 layer over the game window. Its thread owns the graphics resources so OpenGL shader compilation can continue independently. Arrival passes the ship geometry, hull texture and camera path to the loading renderer. DirectComposition fades the layer after the first live orbital frame is presented. The OpenGL path handles other platforms and initialization failures by blending the live scene over the moving foreground. Both use the same chase camera at the approach speed. Camera lag resumes when the pilot takes control.

Progress is a weighted estimate based on completed work. The warm-up camera visits temporary positions without waiting for collision meshes or close-up lunar terrain. Game::goTo prepares the playable start before control passes to the pilot.

## Keeping frames even

Work that comes in bursts is spread out. `TerrainSystem::update` makes a few tiles per frame, `WorldObjects::update` and `PhysicsWorld::streamCity` stop after about a millisecond, and shapes of ground are made on another thread. Textures and buffers for tiles are all made when a world is loaded and used again (`spare`, `spareBuffers`). Heavy collision shapes are made once at size 1 (`JoltSetup::shapes`) and scaled.

A graphics driver first runs a simple version of a new shader, up to fifty times slower, and replaces it some seconds later. `Game::warmUp` therefore draws behind the loading screen until frames are quick, and `warmUpEverywhere` does so under water, in space, at night and behind each large Reaper at the first start. If you add a shader, make sure one of these places uses it.

`SceneView::width` and `height` are the size of the scene, which can be smaller than the window (`windowWidth`, `windowHeight`). The targets in `AtmosphereRenderer` keep the size of the window and are only partly filled, so shaders must divide by `textureSize` and not by `screen` when they read them with `texture`.

## Places and directions

Planet space has its origin in the middle of the planet and uses doubles (`Vec3d`). `LocalFrame` has level axes at one place and is carried along with the ship without turning, so a straight course stays straight, even over a pole. Everything drawn is first made relative to the camera along those axes (`SceneView::relative`), and only then turned into floats.

`FACES` in `geometry.h` defines the six sides of the cube. Equal steps on a face are equal angles, which keeps tile sizes alike.

## Sea

Tile heights below 0 are the sea floor (`TerrainSystem::floorAt`); `heightAt` gives 0 there. Near the viewer, a patch is drawn twice: the ground with its sea floor (`layer` 1) and later the water (`layer` 2). Further away one surface shows both (`layer` 0). From low above, the water turns opaque where it is seen very flat, because the floor behind it can be beyond the horizon and is then not drawn. `finish()` in `FINISH_GLSL` applies the loss of light in water to everything, so a new shader that uses it looks right under water too. The camera keeps 2.2 m away from the surface, so it is never half under water.

Splashes, spray and bubbles keep no state per drop: the vertex shader works out each path from the number of the drop and the age of the burst. Sea animals do the same, so a school costs one draw call.

## Terrain

`TerrainSystem` first makes low-resolution cube maps of climate, special regions and features. `update` then finds missing tiles, the most urgent first, and makes a few per frame on the graphics card: land, erosion, smoothing, surface (normal, sun and sky light) and plants. Heights come back to the processor a few frames later without waiting. `prepare` does all of this at once for a start or a jump.

All noise is sampled in 3D at the place on the planet, so neighbouring tiles and faces agree. `heightAt` uses the finest tile there is, and `roughHeightAt` works everywhere but leaves out small shapes.

Rare landscapes come from two more cube maps: `featureMap` (blossom woods, autumn woods, salt flats, painted hills) and `wildMap` (rice terraces, stone forests, hot springs, fjords). Their shapes are in `world()` in `LAND_SHADER`, and their colours in `land()` in `terrain_shaders.h`.

## Cities

`TerrainSystem::settle` makes the rough heights first, lets `Cities::choose` pick sites from them, makes a 32 m height plan of each site, and lets `Cities::build` fill it on all processor cores. Then the rough heights are made again with the levelled ground.

A city is a grid of 64 x 64 blocks of 128 m on the plane that touches the planet at street level. `City::local` and `City::place` convert. The block map texture says what each block is. `CITY_GLSL_LAYOUT` reads it, so the painted streets, the trees along them and the buildings always agree. If a street width changes there, change it in `cities.cpp` too.

`CityPart` goes to the graphics card as it is. `PART_GLSL` in `city_renderer.cpp` and `makeDistrict` in `physics_world.cpp` must place it alike. Buildings become solid in districts of 512 m, at most three per frame. `TerrainSystem::clearAt` includes the roofs; the Reapers fly by it.

`city_skins.h` puts 48 layers into one texture array, in the order of `CitySkin`: 24 pictures from `assets/city`, whose alpha is low where there is glass or water, and 24 painted ones. `skinSize` in `city_renderer.cpp` says how many metres and windows each picture of a wall shows, and walls always get whole windows. A block has four bytes: kind, height, variation with its options, and road with pavement. `garden`, `houses` and `carPark` in `cities.cpp` must agree with `gardens` and `city` in `terrain_shaders.h`.

Depth is logarithmic and only exact at corners, so a large face close below another can show through it. That is why boxes under a gable have a `taper` of 0.9995, which hides their top.

The sun does not move, so the shadows of a city are drawn once, when it becomes the nearest one. `CityRenderer::clear` must be called before a world is deleted.

## Weather

`WeatherSystem` keeps the storms as directions that turn with the wind. `AtmosphereRenderer::setWeather` draws them, together with slowly changing noise, into a cube map: cover, height, storm and base of the clouds. One face is renewed per frame. The map itself is not moved; places are turned against the wind by `drifted` before they are looked up.

Clouds are drawn in two passes: `CLOUD_SHADER` traces one pixel of each block of four into a picture of half the size, and `CLOUD_HISTORY_SHADER` adds that to a full picture which follows the clouds from frame to frame (`cloudFull`). After a jump `keepClouds` is 0 and the history starts again. The scene has 10 bits per colour, and a little noise on the way to the screen hides bands.

Visual Studio 2022 allows 16 kB in one piece of text, so long shaders are split with `)" R"(`.

`cloudDensity` in `sky_shaders.h` gives the shape of clouds from that map, for the picture and for shadows on the ground. `underClouds` darkens `sunTint` and `skyTint` below storms, so every shader that calls `lightAt` should call it too. The weather stops while the game is paused in a test with a time step of 0.

## Physics

Each ground tile becomes a height field on the plane that touches the planet in the middle of the tile, bent down with the planet. Each sample is the highest of the ground around it, so the ship can rest a few metres above steep ground. When the ship is more than 4 km from Jolt's origin, all bodies are shifted back by whole metres.

The controls set the ship's velocity on every step, so it keeps pushing into the ground on contact. `mLinearCastThreshold` is lowered so that Jolt sweeps the ship at all flight speeds, and `mMaxLinearVelocity` is raised from Jolt's 500 m/s. A safety net puts the ship back on top if it still ends up below the ground.

Jolt reports contacts on several threads. They are collected and handed over by `takeImpacts`.

Jolt is compiled with `/fp:precise` on Windows. With its own `/fp:fast`, MSVC 19.52 turns `-0.0f` into `0.0f` and multiplying two rotations goes wrong. Debug builds report failed Jolt checks in the log as `JOLT:`.

## Things and Reapers

What stands on a tile follows from the tile's place and the seed, so it is the same on every visit. Things appear only where the ground is already solid. `props.h` holds the shapes for both the physics and the pictures.

`ReaperPack::step` flies the Reapers with the same yaw, pitch and roll as the ship. They only have bodies in the physics while the ship is near: the balls listed in `KINDS` in `reaper.cpp`, which also holds the size, the picture and the range of sight of each `Breed`.

`BioBuilder` has the shapes: curved surfaces, strands, horns, fins, blades, engines and the head. `ReaperBuilder`, `LeviathanBuilder` and `EclipseBuilder` put them together, in units that `Reaper::size` turns into metres. Vertex colours carry the edge, a random value of the plate, whether the part belongs to the turning ring, and the material: armour, sinew, eye, engine, gill or energy. No normal or glow maps are stored. `reliefOf` works them out from each armour picture while loading, so a new picture only has to replace the old file.

`Reaper::swimmer` tells `WaterEffects::follow` where a Leviathan touches the water. That makes spray, and `wake` in `SEA_GLSL` draws the foam trails from its place, direction and turn alone. Its numbers fit the hulls in `leviathan_builder.h`, so change both together.

`ReaperModel::bendLight` puts the ring of the nearest Eclipse into the `SceneView`, and the last shader (`bent` in `sky_shaders.h`) shifts what is behind it. It never takes pixels from things in front, so the cruiser does not show twice.

## Scientists, ground forces and losing the ship

`Ground` in `ground.h` answers the same questions for the planet and for the moon: where the ground is, how steep, how dry, and whether one place sees another. Everything that walks, drives or lands uses it, and nothing of that is in Jolt, except a ball around each tank while the ship is near.

`Expedition::update` runs once per frame. It gets the `Ramp` from `Lander::update` and returns how many people have come on board. Each new camp is in `takeNewCamps`, and `GroundForces::guard` sends somebody there. A scientist is one mesh: every corner belongs to two bones, and `bend` in `scientists.cpp` sets all joints from what the person does.

`GroundUnit::hull`, `turret` and `weapon` give the axes of its three parts. The places where they join are in `KINDS` in `ground_forces.cpp` and have to fit the models in `ground_builder.h`. `ReaperModel::drawPart` draws them with the skin of the interceptor (breed 3 in the shader).

Reapers and tanks may only start to gather plasma while `PlasmaFire::mayCharge` says so. This shared pause, not the reload times, decides how dangerous a crowd is. All they know about the ship is in `Prey`. `Game` collects `takeStrikes` and crashes in `damage`, and `Shield::hit` says whether the ship survives.

`ShipBuilder::cut` marks which triangles belong together, and `sortPieces` puts them next to each other, so a piece of the wreck is a range of the same mesh. While the ship is destroyed, `PhysicsWorld::ghost` takes its body out of all collisions, and it follows the largest piece, because the ground, the camera and the sky all follow the ship. `keepAbove` holds debris over the moon, which has no shapes in Jolt.

To try any of this without flying there: `people.people()[0].place` is the first camp, 1 to 5 km ahead of the start, guarded by a single Stalker.

## Satellites and the station

`IndustrialBuilder` has the basic shapes of the ship and of everything in orbit, and works out how much open sky each corner sees. `INDUSTRIAL_GLSL` in `ship_shaders.h` holds the materials that they share: steel plates, pipes, rust, yellow paint and lamps. The fragment shader in `satellites.cpp` adds solar cells, gold foil, the woven dish, the lens, lit windows, screens and polished steel. `spaceAround` gives it the planet, its clouds and the sun to mirror, without drawing the scene twice.

`OrbitalBuilder` makes one mesh for each `Part`, with the origin where the part turns. `Satellite::pieces` says where each part is now. All motions follow from `Satellite::clock`, so they can be worked out for any moment; only the dish of Atlas remembers where it points. The pictures, the shadow, the lights and the balls for the physics (`Satellite::balls`) all use `pieces`, so a new joint has to be added in one place only.

Horizon has four separate parts: the spindle stands still, the ring and the spokes turn together, and the collars turn at half their speed. Only the nearest craft has a shadow map, and only those within 1.5 km have bodies in the physics. `Satellites::meet` puts the first of each kind in front of a ship that has jumped to orbit.

## The moon

The moon does not turn or move: `MOON_PLACE` and `MOON_RADIUS` in `geometry.h` say where it is. `upFrom(place)` points away from whichever is below, the planet or the moon, and `nearMoon` tells which. `altitudeOf` is always the height over the planet, so the sea, the weather and the cities see a ship that is very high and do nothing.

`MoonShape::heightAt` is the one true height, for the pictures, the physics and the camera. Craters come from cells of ten sizes; only cells that the surface runs through hold one. `heightsOver` gives the same heights for a whole tile at once, by letting each crater add itself where it reaches, so change both together. `MoonTerrain` keeps quadtrees like `TerrainSystem`, but works on spare processor cores, and a tile blends into the next coarser one by its distance and its age.

`FlightController::level` keeps the axes level over the planet or the moon. In between it turns them slowly after the nose, so the ship is never stuck straight up. `cruise` multiplies the speed far from both, and is 1 near them. On the moon there are no ground shapes in Jolt: `landOnMoon` in `physics_world.cpp` checks the way of each step against the exact height and lifts the ship out. The buildings of the nearest colony are one static body made of boxes (`LunarBuilder::solids`).

`Colony` joins modules port to port. Every port is a circle at height `LunarBuilder::MID`; `portsOf` says where they are and `areaOf` how much ground a module needs. To add a module, build it in `LunarBuilder`, give it both, and use it in `plan` or `invent`. Modules turn by quarter turns only. `Colony::pieces` adds everything that moves, from the time alone.

`machine_shaders.h` turns a material number into colour, shine and glow for machines in orbit and on the moon. Each of the two shaders adds its own light, and its own `spaceAround`, which says what a mirror shows. The moon has no air, so its light is the sun, a little light from the planet, the lamps of the colony near the camera, and the ship's searchlight at night.

## New worlds

`World` in `main.cpp` owns everything that belongs to one world. `Game::newWorld` makes one with a random seed, at the start of the game and again for Tab, which first deletes the old one. The log shows the seed (`LOADING: World ...`). `findStart` prefers a place some 8 km from a large city by daylight, flying towards it, and otherwise looks for a sunny place with a clear way ahead, high ground in view, and both land and sea.
