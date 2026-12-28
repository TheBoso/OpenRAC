# Annihilation Creator, a mod for OpenRAC's Up Your Arsenal. This folder is the whole mod: it builds in
# an OpenRAC checkout as it is, and anywhere else with an SDK.
#
#   cmake -S mods/annihilation-creator -B build/annihilation-creator -G Ninja
#   cmake --build build/annihilation-creator
#   python sdk/tools/package_mod.py build/annihilation-creator/package/annihilation-creator
#
# Elsewhere: -DOPENRAC_SDK=<an unpacked SDK, or a checkout's sdk>. The host tests, which need no game:
# -DANNIHILATION_BUILD_TESTS=ON, then ctest.
cmake_minimum_required(VERSION 3.20)
project(annihilation_creator LANGUAGES C CXX)

if(NOT OpenRACMod_DIR)
  if(NOT DEFINED OPENRAC_SDK)
    set(OPENRAC_SDK "${CMAKE_CURRENT_LIST_DIR}/../../sdk")
  endif()
  set(OpenRACMod_DIR "${OPENRAC_SDK}/cmake")
endif()
find_package(OpenRACMod 1.43 REQUIRED)

# What needs neither the game nor the SDK.
set(model src/area.cpp src/catalogue.cpp src/challenge.cpp src/builder.cpp src/course.cpp src/disc.cpp src/editor.cpp src/editor_course.cpp src/finder.cpp src/grid.cpp src/json.cpp src/library.cpp src/marks.cpp src/missions.cpp src/model.cpp src/music.cpp src/pixels.cpp src/residents.cpp src/scenery.cpp src/studio.cpp src/studio_panels.cpp)

openrac_add_mod(annihilation_creator MANIFEST openrac-mod.json
  SOURCES src/mod.cpp src/arena.cpp src/arena_build.cpp src/arena_course.cpp src/arena_orders.cpp src/arena_ships.cpp src/blows.cpp src/bosses.cpp src/clipboard.cpp src/jukebox.cpp src/menu.cpp src/originals.cpp src/painter.cpp src/part.cpp src/screen.cpp src/shared.cpp src/spectator.cpp src/track.cpp src/turncoats.cpp src/wake.cpp src/workshop.cpp src/world.cpp ${model})
if(WIN32)
  target_link_libraries(annihilation_creator PRIVATE user32 gdi32)
endif()

option(ANNIHILATION_BUILD_TESTS "Build the host tests" OFF)
if(ANNIHILATION_BUILD_TESTS)
  enable_testing()
  foreach(name builder_test challenge_test editor_test missions_test scenery_test studio_test)
    add_executable(${name} tests/${name}.cpp ${model})
    target_include_directories(${name} PRIVATE src)
    target_compile_features(${name} PRIVATE cxx_std_17)
    add_test(NAME ${name} COMMAND ${name})
  endforeach()
endif()
