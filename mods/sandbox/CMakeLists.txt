# Sandbox, a mod for OpenRAC's Up Your Arsenal. It shares Annihilation Creator's work of bringing other levels'
# mobys and scenery into one, whose folder is beside this one: it builds in an OpenRAC checkout as it is, and
# anywhere else with both folders and an SDK.
#
#   cmake -S mods/sandbox -B build/sandbox -G Ninja
#   cmake --build build/sandbox
#   python sdk/tools/package_mod.py build/sandbox/package/sandbox
#
# Elsewhere: -DOPENRAC_SDK=<an unpacked SDK, or a checkout's sdk>. The host tests, which need no game:
# -DSANDBOX_BUILD_TESTS=ON, then ctest.
cmake_minimum_required(VERSION 3.20)
project(sandbox LANGUAGES C CXX)

if(NOT OpenRACMod_DIR)
  if(NOT DEFINED OPENRAC_SDK)
    set(OPENRAC_SDK "${CMAKE_CURRENT_LIST_DIR}/../../sdk")
  endif()
  set(OpenRACMod_DIR "${OPENRAC_SDK}/cmake")
endif()
find_package(OpenRACMod 1.43 REQUIRED)

set(shared "${CMAKE_CURRENT_LIST_DIR}/../annihilation-creator/src")

# What needs neither the game nor the SDK.
set(model src/figure.cpp src/folder.cpp src/letters.cpp src/rogue.cpp src/roguepage.cpp src/rogueview.cpp src/shelf.cpp src/spawnmenu.cpp src/survey.cpp src/toy.cpp src/walk.cpp src/war.cpp)
foreach(name area builder catalogue challenge course disc json marks missions model music pixels residents scenery)
  list(APPEND model ${shared}/${name}.cpp)
endforeach()
set(game src/mod.cpp src/armoury.cpp src/brush.cpp src/chaos.cpp src/follow.cpp src/guise.cpp src/gunners.cpp src/hand.cpp src/loadout.cpp src/portraits.cpp src/roguerun.cpp src/spawner.cpp src/squad.cpp src/summon.cpp src/toybox.cpp src/warfare.cpp)
foreach(name blows bosses clipboard online part shared track turncoats wake)
  list(APPEND game ${shared}/${name}.cpp)
endforeach()

openrac_add_mod(sandbox MANIFEST openrac-mod.json SOURCES ${game} ${model})
target_include_directories(sandbox PRIVATE src ${shared})
find_package(Threads REQUIRED)
target_link_libraries(sandbox PRIVATE Threads::Threads)
if(WIN32)
  target_link_libraries(sandbox PRIVATE user32)
endif()

option(SANDBOX_BUILD_TESTS "Build the host tests" OFF)
if(SANDBOX_BUILD_TESTS)
  enable_testing()
  foreach(name toy_test menu_test rogue_test)
    add_executable(${name} tests/${name}.cpp ${model})
    target_include_directories(${name} PRIVATE src ${shared} ${shared}/../tests)
    target_compile_features(${name} PRIVATE cxx_std_17)
    target_link_libraries(${name} PRIVATE Threads::Threads)
    add_test(NAME ${name} COMMAND ${name})
  endforeach()
endif()
