# SPDX-License-Identifier: GPL-3.0-or-later
# Omni Controls: build file. Mostly the OpenRAC SDK's mod template, plus the tests.
#
#   python3 tools/fetch_sdk.py          fetch the SDK version sdk.lock names, into .sdk/
#   cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build
#   python3 .sdk/openrac-mod-sdk-*/tools/package_mod.py build/package/uya_movement -o dist
#
# (The library target keeps its first name, uya_movement, so packages and the DLL name stay the same.)
cmake_minimum_required(VERSION 3.20)
project(uya_movement LANGUAGES C CXX)

# Where the SDK is: .sdk/ by default; -DOPENRAC_SDK=<unpacked SDK> or -DOpenRACMod_DIR=<dir>/cmake
# point elsewhere.
if(NOT OpenRACMod_DIR)
  if(DEFINED OPENRAC_SDK)
    set(OpenRACMod_DIR "${OPENRAC_SDK}/cmake")
  else()
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/sdk.lock" lock)
    string(JSON sdk_version GET "${lock}" version)
    set(OpenRACMod_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.sdk/openrac-mod-sdk-${sdk_version}/cmake")
    # Not fetched yet: say how, rather than failing later with a confusing error.
    if(NOT EXISTS "${OpenRACMod_DIR}/OpenRACModConfig.cmake")
      message(FATAL_ERROR "No OpenRAC mod SDK ${sdk_version}: run python3 tools/fetch_sdk.py first "
                          "(or pass -DOPENRAC_SDK=<an unpacked SDK>)")
    endif()
  endif()
endif()
# openrac_add_mod and the OpenRAC::mod target come from the SDK.
find_package(OpenRACMod 1.0 REQUIRED)
include(CTest)

# One build for everyone (1.2.528): the launcher shows the manifest's settings (the player's); every other setting is
# in developer-settings.json, at its one value there, and only the Omni Controls Developer program changes it,
# live, until it closes (developer_link.cpp). (1.2.500-1.2.527 had a release build, -DOMNI_RELEASE=ON:
# removed-features/release_build/.)
set(omni_manifest openrac-mod.json)

# The settings tables (settings_menu.cpp, game.cpp's SettingReader), made from both files.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(omni_generated_dir "${CMAKE_BINARY_DIR}/generated")
get_filename_component(omni_manifest_path "${omni_manifest}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(omni_developer_settings "${CMAKE_CURRENT_SOURCE_DIR}/developer-settings.json")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_settings_table.py"
                        "${omni_manifest_path}" "${omni_developer_settings}" "${omni_generated_dir}"
                RESULT_VARIABLE omni_table_result)
if(NOT omni_table_result EQUAL 0)
  message(FATAL_ERROR "tools/make_settings_table.py failed")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${omni_manifest_path}" "${omni_developer_settings}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_settings_table.py")

# The mod: its sources and the manifest packaged beside it.
openrac_add_mod(uya_movement MANIFEST ${omni_manifest}
                SOURCES src/mod.cpp src/rac1/game.cpp src/rac1/extras.cpp src/rac1/enhanced_moves.cpp
                        src/rac1/aim_assist.cpp src/rac1/glide_hold.cpp src/rac1/thruster_flames.cpp src/rac1/throw_swing.cpp src/rac1/sprint_clip.cpp src/rac1/lock_cam.cpp src/rac1/crosshair.cpp
                        src/rac1/debug_view.cpp src/rac1/demo_idle.cpp src/rac1/suck_cannon.cpp src/rac1/projectile.cpp src/rac1/lob.cpp src/rac1/bomb_glove.cpp src/rac1/gloves.cpp src/rac1/suck_cone.cpp src/rac1/tags.cpp src/rac1/game_access.cpp src/rac1/shoot.cpp src/rac1/gold_switch.cpp src/rac1/swingshot.cpp src/rac1/grapple_quiet.cpp src/rac1/key_bindings.cpp src/rac1/activate.cpp src/rac1/prompt_text.cpp src/rac1/camera_tuning.cpp src/rac1/recorder_link.cpp src/rac1/stick_response.cpp src/rac1/mouse_aim.cpp src/rac1/strafe_input.cpp src/rac1/wrench_throw.cpp src/rac1/strafe_throw.cpp src/rac1/stance_throw.cpp src/rac1/ryno.cpp src/rac1/keeps_target.cpp src/rac1/menu_sound.cpp src/rac1/overlay.cpp src/rac1/pack_picture.cpp src/rac1/world_markers.cpp src/rac1/settings_menu.cpp src/rac1/water_jump_fish.cpp src/rac1/connect.cpp src/rac1/developer_link.cpp src/rac1/triggers.cpp src/rac1/dualsense.cpp src/rac1/trigger_tuning.cpp)
# Includes are relative to src/.
target_include_directories(uya_movement PRIVATE src "${omni_generated_dir}")
# Warnings on; no fused multiply-add, so float results match the game's own maths.
if(MSVC)
  target_compile_options(uya_movement PRIVATE /W4 /fp:precise)
else()
  target_compile_options(uya_movement PRIVATE -Wall -Wextra -ffp-contract=off)
endif()

# Tests (on unless -DBUILD_TESTING=OFF).
if(BUILD_TESTING)

  # Small unit tests: the throw pose maths and UYA's jump numbers.
  add_executable(uya_movement_throw_pose_test tests/throw_pose_test.cpp)
  target_include_directories(uya_movement_throw_pose_test PRIVATE src tests)
  add_test(NAME uya_movement_throw_pose COMMAND uya_movement_throw_pose_test)
  # The prompts' words on the keyboard.
  add_executable(omni_prompt_words_test tests/prompt_words_test.cpp)
  target_include_directories(omni_prompt_words_test PRIVATE src)
  add_test(NAME omni_prompt_words COMMAND omni_prompt_words_test)
  # What is sent to a DualSense's triggers, and when a pull counts.
  add_executable(omni_trigger_feel_test tests/trigger_feel_test.cpp)
  target_include_directories(omni_trigger_feel_test PRIVATE src)
  add_test(NAME omni_trigger_feel COMMAND omni_trigger_feel_test)
  add_executable(uya_movement_uya_test tests/uya_test.c)
  target_include_directories(uya_movement_uya_test PRIVATE src tests)
  set_target_properties(uya_movement_uya_test PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
  if(NOT MSVC)
    target_compile_options(uya_movement_uya_test PRIVATE -Wall -Wextra -ffp-contract=off)
  endif()
  if(UNIX)
    target_link_libraries(uya_movement_uya_test PRIVATE m)
  endif()
  add_test(NAME uya_movement_uya COMMAND uya_movement_uya_test)

  # The hook recorder: the built library in a stand-in game, seeded random ticks through every
  # hook, for several setting combinations on both discs; must print exactly tests/sim/baseline.txt.
  if(NOT MSVC)
    add_executable(omni_hook_sim tests/sim/hook_sim.c)
    target_include_directories(omni_hook_sim PRIVATE src)
    set_target_properties(omni_hook_sim PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
    target_compile_options(omni_hook_sim PRIVATE -O2 -ffp-contract=off)
    target_link_libraries(omni_hook_sim PRIVATE OpenRAC::mod ${CMAKE_DL_LIBS} m)
    add_dependencies(omni_hook_sim uya_movement)
    add_test(NAME omni_hooks COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:omni_hook_sim>
             -DARG=$<TARGET_FILE:uya_movement> -DWANT=${CMAKE_CURRENT_SOURCE_DIR}/tests/sim/baseline.txt
             -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/compare.cmake)
  endif()

  # The rewrite's safety net: every movement decision and constant must print exactly what the
  # recording (tests/golden/*.txt) holds.
  foreach(name golden_gen constants_gen)
    add_executable(omni_${name} tests/golden/${name}.c)
    target_include_directories(omni_${name} PRIVATE src tests)
    set_target_properties(omni_${name} PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
    if(MSVC)
      target_compile_options(omni_${name} PRIVATE /fp:precise)
    else()
      target_compile_options(omni_${name} PRIVATE -O0 -ffp-contract=off)
    endif()
    if(UNIX)
      target_link_libraries(omni_${name} PRIVATE m)
    endif()
  endforeach()
  if(NOT MSVC)
    add_test(NAME omni_golden COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:omni_golden_gen>
             -DWANT=${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/baseline.txt -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/compare.cmake)
    add_test(NAME omni_constants COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:omni_constants_gen>
             -DWANT=${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/constants.txt -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/compare.cmake)
  endif()

  # The manifest against the code. Runs only when Python is found.
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_FOUND)
    add_test(NAME omni_manifest
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/manifest_check.py)
  endif()
endif()
