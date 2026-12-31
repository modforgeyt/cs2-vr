cmake_minimum_required(VERSION 3.16)
project(cs2-vr-spectator-tests C CXX)

# Deliberately standalone. It does not know about advancedfx, CS2, Windows or OpenXR,
# because the code it tests does not either -- that is the only reason these tests can run
# on a Linux runner in a couple of seconds while the hook itself needs a Windows toolchain
# and half an hour.

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

enable_testing()

add_executable(test-mirv-vr-math test-mirv-vr-math.cpp)

if(MSVC)
    target_compile_options(test-mirv-vr-math PRIVATE /W4)
else()
    target_compile_options(test-mirv-vr-math PRIVATE -Wall -Wextra)
endif()

add_test(NAME mirv-vr-math COMMAND test-mirv-vr-math)

# The launcher's decisions - where CS2 is, which runtime, what the command line is, whether
# it may start at all - kept free of Windows for the same reason, and tested the same way.
add_executable(test-launcher-logic test-launcher-logic.cpp)

if(MSVC)
    target_compile_options(test-launcher-logic PRIVATE /W4)
else()
    target_compile_options(test-launcher-logic PRIVATE -Wall -Wextra)
endif()

add_test(NAME launcher-logic COMMAND test-launcher-logic)

# What the updater makes of GitHub's answers and of a downloaded zip.
add_executable(test-update-logic test-update-logic.cpp)

if(MSVC)
    target_compile_options(test-update-logic PRIVATE /W4)
else()
    target_compile_options(test-update-logic PRIVATE -Wall -Wextra)
endif()

add_test(NAME update-logic COMMAND test-update-logic)

# The settings file, the presets and the menu inside the headset.
add_executable(test-settings test-settings.cpp)

if(MSVC)
    target_compile_options(test-settings PRIVATE /W4)
else()
    target_compile_options(test-settings PRIVATE -Wall -Wextra)
endif()

add_test(NAME settings COMMAND test-settings)

# Steady aiming, the gun in the hand, throwing and the Index's buttons.
add_executable(test-play test-play.cpp)

if(MSVC)
    target_compile_options(test-play PRIVATE /W4)
else()
    target_compile_options(test-play PRIVATE -Wall -Wextra)
endif()

add_test(NAME play COMMAND test-play)

# The belt, and reloading by hand.
add_executable(test-body test-body.cpp)

if(MSVC)
    target_compile_options(test-body PRIVATE /W4)
else()
    target_compile_options(test-body PRIVATE -Wall -Wextra)
endif()

add_test(NAME body COMMAND test-body)

# Shots that start at the barrel: what is told to the server, and what the player sees of them.
add_executable(test-barrel test-barrel.cpp)

if(MSVC)
    target_compile_options(test-barrel PRIVATE /W4)
else()
    target_compile_options(test-barrel PRIVATE -Wall -Wextra)
endif()

add_test(NAME barrel COMMAND test-barrel)

# The bomb's keypad, and the line to a server's add-on.
add_executable(test-bomb test-bomb.cpp)

if(MSVC)
    target_compile_options(test-bomb PRIVATE /W4)
else()
    target_compile_options(test-bomb PRIVATE -Wall -Wextra)
endif()

add_test(NAME bomb COMMAND test-bomb)

# The practice range: what a shot hits, the plates, the score and the round.
add_executable(test-range test-range.cpp)

if(MSVC)
    target_compile_options(test-range PRIVATE /W4)
else()
    target_compile_options(test-range PRIVATE -Wall -Wextra)
endif()

add_test(NAME range COMMAND test-range)

# Which way the headset comes in, and when it is looked for again.
add_executable(test-link test-link.cpp)

if(MSVC)
    target_compile_options(test-link PRIVATE /W4)
else()
    target_compile_options(test-link PRIVATE -Wall -Wextra)
endif()

add_test(NAME link COMMAND test-link)

# The rounds in the gun, on a server in the player's own CS2.
add_executable(test-own-server test-own-server.cpp)

if(MSVC)
    target_compile_options(test-own-server PRIVATE /W4)
else()
    target_compile_options(test-own-server PRIVATE -Wall -Wextra)
endif()

add_test(NAME own-server COMMAND test-own-server)

# The walkie-talkie.
add_executable(test-radio test-radio.cpp)

if(MSVC)
    target_compile_options(test-radio PRIVATE /W4)
else()
    target_compile_options(test-radio PRIVATE -Wall -Wextra)
endif()

add_test(NAME radio COMMAND test-radio)

# One hand on the gun or two.
add_executable(test-hold test-hold.cpp)

if(MSVC)
    target_compile_options(test-hold PRIVATE /W4)
else()
    target_compile_options(test-hold PRIVATE -Wall -Wextra)
endif()

add_test(NAME hold COMMAND test-hold)

# Every controller there is a layout for.
add_executable(test-controls test-controls.cpp)

if(MSVC)
    target_compile_options(test-controls PRIVATE /W4)
else()
    target_compile_options(test-controls PRIVATE -Wall -Wextra)
endif()

add_test(NAME controls COMMAND test-controls)

# The order of the layers in a frame, on Linux.
add_executable(test-layers test-layers.cpp)

if(MSVC)
    target_compile_options(test-layers PRIVATE /W4)
else()
    target_compile_options(test-layers PRIVATE -Wall -Wextra)
endif()

add_test(NAME layers COMMAND test-layers)

# The Dual Berettas: two guns on one count, one aim and one button.
add_executable(test-pair test-pair.cpp)

if(MSVC)
    target_compile_options(test-pair PRIVATE /W4)
else()
    target_compile_options(test-pair PRIVATE -Wall -Wextra)
endif()

add_test(NAME pair COMMAND test-pair)

# What is said about the speed, and the sounds of the menus.
add_executable(test-speed test-speed.cpp)

if(MSVC)
    target_compile_options(test-speed PRIVATE /W4)
else()
    target_compile_options(test-speed PRIVATE -Wall -Wextra)
endif()

add_test(NAME speed COMMAND test-speed)

# Standing in CS2's main menu.
add_executable(test-scene test-scene.cpp)

if(MSVC)
    target_compile_options(test-scene PRIVATE /W4)
else()
    target_compile_options(test-scene PRIVATE -Wall -Wextra)
endif()

add_test(NAME scene COMMAND test-scene)

# Standing in CS2's scenes with characters.
add_executable(test-stage test-stage.cpp)

if(MSVC)
    target_compile_options(test-stage PRIVATE /W4)
else()
    target_compile_options(test-stage PRIVATE -Wall -Wextra)
endif()

add_test(NAME stage COMMAND test-stage)

# Reading CS2's own models, with files made here. The libraries come with their own warnings.
add_library(unpack STATIC ../src/third-party/zstddeclib.c ../src/third-party/indexcodec.cpp ../src/third-party/vertexcodec.cpp)
add_executable(test-models test-models.cpp ../src/AfxHookSource2/MirvVrModels.cpp)
target_include_directories(test-models PRIVATE ../src/third-party)
target_link_libraries(test-models PRIVATE unpack)

if(MSVC)
    target_compile_options(test-models PRIVATE /W4)
else()
    target_compile_options(test-models PRIVATE -Wall -Wextra)
endif()

add_test(NAME models COMMAND test-models)

# CS2's own icons for the display, with drawings made here. In a folder of its own, because its
# package has CS2's name.
add_executable(test-icons test-icons.cpp ../src/AfxHookSource2/MirvVrModels.cpp)
target_include_directories(test-icons PRIVATE ../src/third-party)
target_link_libraries(test-icons PRIVATE unpack)

if(MSVC)
    target_compile_options(test-icons PRIVATE /W4)
else()
    target_compile_options(test-icons PRIVATE -Wall -Wextra)
endif()

add_test(NAME icons COMMAND test-icons)

# The belts and what hangs on them.
add_executable(test-gear test-gear.cpp ../src/AfxHookSource2/MirvVrGear.cpp)

if(MSVC)
    target_compile_options(test-gear PRIVATE /W4)
else()
    target_compile_options(test-gear PRIVATE -Wall -Wextra)
endif()

add_test(NAME gear COMMAND test-gear)

# The player's own body.
add_executable(test-figure test-figure.cpp ../src/AfxHookSource2/MirvVrGear.cpp)

if(MSVC)
    target_compile_options(test-figure PRIVATE /W4)
else()
    target_compile_options(test-figure PRIVATE -Wall -Wextra)
endif()

add_test(NAME figure COMMAND test-figure)

# How a controller lies in the hand.
add_executable(test-pose test-pose.cpp)

if(MSVC)
    target_compile_options(test-pose PRIVATE /W4)
else()
    target_compile_options(test-pose PRIVATE -Wall -Wextra)
endif()

add_test(NAME pose COMMAND test-pose)

# The display in a match.
add_executable(test-hud test-hud.cpp)

if(MSVC)
    target_compile_options(test-hud PRIVATE /W4)
else()
    target_compile_options(test-hud PRIVATE -Wall -Wextra)
endif()

add_test(NAME hud COMMAND test-hud)

# The body calibration.
add_executable(test-measure test-measure.cpp)

if(MSVC)
    target_compile_options(test-measure PRIVATE /W4)
else()
    target_compile_options(test-measure PRIVATE -Wall -Wextra)
endif()

add_test(NAME measure COMMAND test-measure)

# The starter's window: what its page may ask, and that the page offers what the mod has.
add_executable(test-window-logic test-window-logic.cpp)
target_compile_definitions(test-window-logic PRIVATE "STARTER_HTML=\"${CMAKE_CURRENT_SOURCE_DIR}/../window/starter.html\"")

if(MSVC)
    target_compile_options(test-window-logic PRIVATE /W4)
else()
    target_compile_options(test-window-logic PRIVATE -Wall -Wextra)
endif()

add_test(NAME window-logic COMMAND test-window-logic)

# The belt's shaders, through Windows' own compiler: a player's PC should not be the first to try them.
if(WIN32)
    add_executable(test-shaders test-shaders.cpp)
    target_link_libraries(test-shaders PRIVATE d3d11)
    add_test(NAME shaders COMMAND test-shaders)
endif()

# Catching CS2's function for a shot, with the real Detours, against six made-up ones. Needs
# Windows, and the folder of advancedfx for Detours: -DAFX_DIR=...
if(WIN32 AND AFX_DIR)
    file(TO_CMAKE_PATH "${AFX_DIR}" AFX_DIR)       # CMake reads a backslash as something else
    set(DETOURS ${AFX_DIR}/deps/release/Detours/src)
    add_executable(test-shots test-shots.cpp ../src/AfxHookSource2/MirvVrShots.cpp ${DETOURS}/detours.cpp ${DETOURS}/disasm.cpp ${DETOURS}/modules.cpp)
    target_include_directories(test-shots PRIVATE stand-in/shots ${AFX_DIR}/AfxHookSource2 ${AFX_DIR})
    target_compile_definitions(test-shots PRIVATE DETOUR_DEBUG=0 WIN32_LEAN_AND_MEAN)
    target_compile_features(test-shots PRIVATE cxx_std_17)
    foreach(kind RANGE 1 6)
        add_library(client-${kind} SHARED stand-in/shots/client.cpp)
        target_compile_definitions(client-${kind} PRIVATE SHOT_KIND=${kind})
        set_target_properties(client-${kind} PROPERTIES OUTPUT_NAME client PREFIX "" RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/k${kind}> ARCHIVE_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/k${kind}>)
    endforeach()
    add_test(NAME shots-two-values COMMAND test-shots ${CMAKE_BINARY_DIR}/k1 moved)
    add_test(NAME shots-on-the-stack COMMAND test-shots ${CMAKE_BINARY_DIR}/k2 moved)
    add_test(NAME shots-in-one-block COMMAND test-shots ${CMAKE_BINARY_DIR}/k3 left)
    add_test(NAME shots-place-twice COMMAND test-shots ${CMAKE_BINARY_DIR}/k4 left)
    add_test(NAME shots-no-texts COMMAND test-shots ${CMAKE_BINARY_DIR}/k5 left)
    add_test(NAME shots-as-a-direction COMMAND test-shots ${CMAKE_BINARY_DIR}/k6 moved direction)
endif()
