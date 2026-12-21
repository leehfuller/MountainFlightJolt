cmake_minimum_required(VERSION 3.24)
project(MountainFlightJolt VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Do not update downloaded dependencies")
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(JPH_BUILD_SAMPLES OFF CACHE BOOL "" FORCE)
set(JPH_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(JPH_BUILD_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(JPH_BUILD_VIEWER OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(CPP_EXCEPTIONS_ENABLED ON CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
# Jolt defaults to the static MSVC runtime (/MT); raylib and this app use /MD, and mixing them fails to link.
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)

FetchContent_Declare(raylib
  GIT_REPOSITORY https://github.com/raysan5/raylib.git
  GIT_TAG 6.2
  GIT_SHALLOW TRUE)
FetchContent_Declare(JoltPhysics
  GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
  GIT_TAG v5.6.0
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR Build)
if(MSVC)
  # Optimize the libraries in Debug builds too, because unoptimized physics makes starting with F5 very slow.
  # /RTC1 has to go since it cannot be combined with optimization.
  set(APP_DEBUG_FLAGS "/Zi /Ob0 /Od")
  set(CMAKE_C_FLAGS_DEBUG "/Zi /O2 /Ob1")
  set(CMAKE_CXX_FLAGS_DEBUG "/Zi /O2 /Ob1")
endif()
FetchContent_MakeAvailable(raylib JoltPhysics)
if(MSVC)
  # Jolt asks for /fp:fast, but with that MSVC 19.52 turns -0.0f into 0.0f, and then multiplying two rotations gives a
  # wrong result. Precise mode is correct.
  target_compile_options(Jolt PRIVATE /fp:precise)
endif()
if(MSVC)
  set(CMAKE_C_FLAGS_DEBUG "${APP_DEBUG_FLAGS}")
  set(CMAKE_CXX_FLAGS_DEBUG "${APP_DEBUG_FLAGS}")
  # The same for the parts of the game that work through whole tiles of ground or build models.
  set_source_files_properties(src/terrain_system.cpp src/planet_renderer.cpp src/physics_world.cpp src/ship.cpp src/reaper.cpp src/ground_forces.cpp src/scientists.cpp src/satellites.cpp src/moon.cpp src/moon_renderer.cpp src/world_objects.cpp
    PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Debug>:/O2>")
endif()

add_executable(MountainFlight
  src/main.cpp src/arrival.h src/arrival_shader.h src/loading_display.cpp src/loading_display.h src/hud.h src/flight_controller.h src/geometry.h src/gpu.h src/scene_view.h
  src/terrain_system.cpp src/terrain_system.h src/terrain_shaders.h src/world_shaders.h
  src/planet_renderer.cpp src/planet_renderer.h src/plants.h
  src/cities.cpp src/cities.h
  src/city_renderer.cpp src/city_renderer.h
  src/atmosphere_renderer.cpp src/atmosphere_renderer.h src/sky_shaders.h
  src/weather.cpp src/weather.h
  src/ground.h src/plasma.h src/landing.h
  src/scientists.cpp src/scientists.h src/scientist_builder.h
  src/ground_forces.cpp src/ground_forces.h src/ground_builder.h
  src/shield.cpp src/shield.h
  src/wreckage.cpp src/wreckage.h
  src/water_effects.cpp src/water_effects.h
  src/sea_life.cpp src/sea_life.h
  src/physics_world.cpp src/physics_world.h
  src/world_objects.cpp src/world_objects.h src/props.h
  src/ship.cpp src/ship.h src/ship_builder.h src/ship_shaders.h
  src/reaper.cpp src/reaper.h src/bio_builder.h src/reaper_builder.h src/leviathan_builder.h src/eclipse_builder.h src/satellites.cpp src/satellites.h src/orbital_builder.h src/industrial_builder.h src/parallel.h
  src/moon.cpp src/moon.h src/moon_renderer.cpp src/moon_renderer.h src/moon_shaders.h src/colony.cpp src/colony.h src/lunar_builder.h
  src/machine_builder.h src/machine_shaders.h src/placing.h)
target_link_libraries(MountainFlight PRIVATE raylib Jolt)
if(WIN32)
  target_link_libraries(MountainFlight PRIVATE d3d11 d3dcompiler dcomp)
endif()
target_include_directories(MountainFlight PRIVATE ${joltphysics_SOURCE_DIR} ${raylib_SOURCE_DIR}/src)
# The ship and the Reapers load their pictures from an assets folder next to the program.
add_custom_command(TARGET MountainFlight POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:MountainFlight>/assets")
if(MSVC)
  target_compile_options(MountainFlight PRIVATE /W4 /permissive- /EHsc)
else()
  target_compile_options(MountainFlight PRIVATE -Wall -Wextra -Wpedantic)
endif()
set_target_properties(MountainFlight PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:MountainFlight>")
if(APPLE)
  target_link_libraries(MountainFlight PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
endif()
