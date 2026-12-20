# Architecture and extension points

## One frame

`Game::frame` in `main.cpp` reads the keys, moves the ship with `FlightController`, advances `PhysicsWorld` in steps of 1/60 s, handles impacts and rescues, and draws. What is drawn lies between the last two physics steps, so motion stays smooth at any frame rate.

Drawing order: `AtmosphereRenderer::begin`, all solid things, `PlanetRenderer::drawWater` (it blends over what is below it and writes depth), `drawSky` (sky, then clouds; under water the deep and the rays of light instead), all see-through things, `finish`, and the HUD.

## Keeping frames even

Work that comes in bursts is spread out. `TerrainSystem::update` makes a few tiles per frame, `WorldObjects::update` and `PhysicsWorld::streamCity` stop after about a millisecond, and shapes of ground are made on another thread. Textures and buffers for tiles are all made when a world is loaded and used again (`spare`, `spareBuffers`). Heavy collision shapes are made once at size 1 (`JoltSetup::shapes`) and scaled.

A graphics driver first runs a simple version of a new shader, up to fifty times slower, and replaces it some seconds later. `Game::warmUp` therefore draws behind the loading screen until frames are quick, and `warmUpEverywhere` does so under water, in space and at night at the first start. If you add a shader, make sure one of these places uses it.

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

`ReaperPack::step` flies the Reapers with the same yaw, pitch and roll as the ship. They only have a body in the physics while the ship is near. `ReaperBuilder` makes the model from curved surfaces; materials are armour, sinew, eye and engine.

## New worlds

`World` in `main.cpp` owns everything that belongs to one world. `Game::newWorld` makes one with a random seed, at the start of the game and again for Tab, which first deletes the old one. The log shows the seed (`LOADING: World ...`). `findStart` prefers a place some 8 km from a large city by daylight, flying towards it, and otherwise looks for a sunny place with a clear way ahead, high ground in view, and both land and sea.
