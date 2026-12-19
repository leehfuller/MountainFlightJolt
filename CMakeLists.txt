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
  set(CMAKE_C_FLAGS_DEBUG "${APP_DEBUG_FLAGS}")
  set(CMAKE_CXX_FLAGS_DEBUG "${APP_DEBUG_FLAGS}")
  set_source_files_properties(src/terrain.cpp src/ship.cpp PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Debug>:/O2>")
endif()

add_executable(MountainFlight src/main.cpp src/terrain.cpp src/terrain.h src/terrain_shaders.h src/flight.h src/world_shaders.h src/plants.h
  src/ship.cpp src/ship.h src/ship_builder.h src/ship_shaders.h src/parallel.h)
target_link_libraries(MountainFlight PRIVATE raylib Jolt)
target_include_directories(MountainFlight PRIVATE ${joltphysics_SOURCE_DIR} ${raylib_SOURCE_DIR}/src)
# The ship loads its hull picture from an assets folder next to the program.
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
