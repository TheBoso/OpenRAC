# Sandbox, a mod for OpenRAC's Deadlocked.
#
#   cmake -S mods/deadlocked-sandbox -B build/deadlocked-sandbox -G Ninja
#   cmake --build build/deadlocked-sandbox
#   python sdk/tools/package_mod.py build/deadlocked-sandbox/package/deadlocked_sandbox
#
# Outside an OpenRAC checkout: -DOPENRAC_SDK=<an unpacked SDK, or a checkout's sdk>. The host tests, which need no
# game: -DSANDBOX_BUILD_TESTS=ON, then ctest.
cmake_minimum_required(VERSION 3.20)
project(deadlocked_sandbox LANGUAGES C CXX)

if(NOT OpenRACMod_DIR)
  if(NOT DEFINED OPENRAC_SDK)
    set(OPENRAC_SDK "${CMAKE_CURRENT_LIST_DIR}/../../sdk")
  endif()
  set(OpenRACMod_DIR "${OPENRAC_SDK}/cmake")
endif()
find_package(OpenRACMod 1.44 REQUIRED)

# What needs neither the game nor the SDK.
set(model src/area.cpp src/catalogue.cpp src/field.cpp src/figure.cpp src/folder.cpp src/grid.cpp src/json.cpp src/letters.cpp
  src/look.cpp src/model.cpp
  src/pixels.cpp src/scenery.cpp src/shelf.cpp src/spawnmenu.cpp src/toy.cpp src/walk.cpp src/war.cpp)
set(game src/mod.cpp src/armoury.cpp src/brush.cpp src/chaos.cpp src/clipboard.cpp src/flat.cpp src/follow.cpp src/guise.cpp src/hand.cpp
  src/portraits.cpp src/rac4.cpp src/roam.cpp src/spawner.cpp src/stage.cpp src/toybox.cpp src/warfare.cpp)

openrac_add_mod(deadlocked_sandbox MANIFEST openrac-mod.json SOURCES ${game} ${model})
target_include_directories(deadlocked_sandbox PRIVATE src)
find_package(Threads REQUIRED)
target_link_libraries(deadlocked_sandbox PRIVATE Threads::Threads)
if(WIN32)
  target_link_libraries(deadlocked_sandbox PRIVATE user32)
  target_compile_definitions(deadlocked_sandbox PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

option(SANDBOX_BUILD_TESTS "Build the host tests" OFF)
if(SANDBOX_BUILD_TESTS)
  enable_testing()
  foreach(name toy_test menu_test)
    add_executable(${name} tests/${name}.cpp ${model})
    target_include_directories(${name} PRIVATE src tests)
    target_compile_features(${name} PRIVATE cxx_std_17)
    target_link_libraries(${name} PRIVATE Threads::Threads)
    add_test(NAME ${name} COMMAND ${name})
  endforeach()
endif()
