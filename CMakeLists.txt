cmake_minimum_required(VERSION 3.21)

project(MiniCarRacingDecomp VERSION 0.1.0 LANGUAGES CXX)

option(MCR_BUILD_TESTS "Build verification tests" ON)
option(MCR_BUILD_VIEWER "Build the SDL3/OpenGL native vehicle viewer" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mcr_core STATIC
  src/app/frontend_navigation.cpp
  src/app/frontend_garage.cpp
  src/app/frontend_profile.cpp
  src/audio/audio_clip.cpp
  src/audio/audio_mixer.cpp
  src/audio/combat_cues.cpp
  src/audio/race_audio_controls.cpp
  src/audio/race_voice.cpp
  src/core/version.cpp
  src/formats/asphalt_duell_record_chain.cpp
  src/formats/asphalt_duell_resource139.cpp
  src/formats/asphalt_duell_mesh_payload.cpp
  src/formats/asphalt_duell_course.cpp
  src/formats/asphalt_duell_frontend_image.cpp
  src/formats/asphalt_duell_bm15_sprite_bank.cpp
  src/formats/asphalt_duell_destruction_mesh.cpp
  src/formats/asphalt_duell_minimap.cpp
  src/formats/asphalt_duell_msd.cpp
  src/formats/asphalt_duell_msd_decoder.cpp
  src/formats/asphalt_duell_profile.cpp
  src/formats/asphalt_duell_tile_pattern.cpp
  src/formats/asphalt_duell_vehicle_resource_map.cpp
  src/formats/datfile_catalog.cpp
  src/formats/datfile_index.cpp
)
target_include_directories(mcr_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(mcr_core PUBLIC cxx_std_20)

add_library(mcr_vehicle_simulation STATIC
  src/simulation/original_physics.cpp
  src/simulation/original_object_contact.cpp
  src/simulation/time_trial_session.cpp
  src/simulation/fun_mode_score.cpp
  src/simulation/fun_mode_limit.cpp
  src/simulation/fun_mode_session.cpp
  src/simulation/fun_flag_world.cpp
  src/simulation/fun_objective_candidates.cpp
  src/simulation/combat_scenario.cpp
  src/simulation/combat_cues.cpp
  src/simulation/fun_participant_combat.cpp
  src/simulation/fun_vehicle_collision_pass.cpp
  src/simulation/race_driver.cpp
  src/simulation/versus_results.cpp
  src/simulation/versus_roster.cpp
  src/simulation/cpu_driver.cpp
  src/simulation/cpu_parameters.cpp
  src/simulation/opponent_course_navigation.cpp
  src/simulation/course_segment_crossing.cpp
  src/simulation/ghost_track.cpp
  src/simulation/original_vehicle_replay.cpp
  src/simulation/vehicle_attributes.cpp
  src/simulation/vehicle_simulation.cpp
  src/simulation/vehicle_collision.cpp
  src/simulation/vehicle_replay.cpp
  src/simulation/vehicle_replay_codec.cpp
)
target_include_directories(mcr_vehicle_simulation
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(mcr_vehicle_simulation PUBLIC mcr_core)
target_compile_features(mcr_vehicle_simulation PUBLIC cxx_std_20)

# Portable software composition of the frontend screens (no SDL or files).
add_library(mcr_frontend_compose STATIC src/app/frontend_compose.cpp)
target_link_libraries(mcr_frontend_compose PUBLIC mcr_vehicle_simulation)

add_library(mcr_vehicle_render_data STATIC
  src/render/catalog_selection.cpp
  src/render/asphalt_duell_course_tile_map_renderer.cpp
  src/render/asphalt_duell_tile_renderer.cpp
  src/render/material_diagnostic.cpp
  src/render/native_scanline.cpp
  src/render/native_projection.cpp
  src/render/native_drive_scene.cpp
  src/render/fun_projectile_visual.cpp
  src/render/fun_tracer_line.cpp
  src/render/native_visibility_runs.cpp
  src/render/free_camera.cpp
  src/render/course_map_projection.cpp
  src/render/track_world_mesh.cpp
  src/render/scene_state.cpp
  src/render/orbit_camera.cpp
  src/render/pinned_wheel_texture.cpp
  src/render/vehicle_mesh.cpp
)
target_include_directories(mcr_vehicle_render_data
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(mcr_vehicle_render_data PUBLIC mcr_core)
target_compile_features(mcr_vehicle_render_data PUBLIC cxx_std_20)

if(MCR_BUILD_VIEWER)
  find_package(SDL3 3.2 CONFIG REQUIRED)
  find_package(OpenGL REQUIRED)

  add_library(mcr_native_renderer STATIC src/render/native_renderer.cpp)
  target_include_directories(mcr_native_renderer
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(mcr_native_renderer
    PUBLIC mcr_vehicle_render_data SDL3::SDL3
    PRIVATE OpenGL::GL)
  target_compile_features(mcr_native_renderer PUBLIC cxx_std_20)

  add_executable(mcr_vehicle_viewer src/app/native_vehicle_viewer.cpp)
  target_link_libraries(mcr_vehicle_viewer PRIVATE mcr_native_renderer)

  add_library(mcr_native_race_app STATIC
    src/app/native_race_viewer.cpp
    src/platform/sdl_audio_backend.cpp
    src/app/native_drive_loop.cpp
    src/app/native_original_drive_loop.cpp)
  target_link_libraries(mcr_native_race_app
    PUBLIC mcr_native_renderer mcr_vehicle_simulation)
  target_compile_features(mcr_native_race_app PUBLIC cxx_std_20)

  add_executable(mcr_race_viewer src/app/native_race_viewer_entry.cpp)
  target_link_libraries(mcr_race_viewer PRIVATE mcr_native_race_app)

  if(MCR_BUILD_TESTS)
    add_executable(mcr_sdl_audio_backend_tests tests/sdl_audio_backend_test.cpp
      src/platform/sdl_audio_backend.cpp)
    target_link_libraries(mcr_sdl_audio_backend_tests PRIVATE mcr_core SDL3::SDL3)
    add_test(NAME sdl-audio-dummy COMMAND "${CMAKE_COMMAND}" -E env
      SDL_AUDIO_DRIVER=dummy "$<TARGET_FILE:mcr_sdl_audio_backend_tests>")
    add_test(NAME sdl-audio-unavailable COMMAND "${CMAKE_COMMAND}" -E env
      SDL_AUDIO_DRIVER=mcr-invalid-driver "$<TARGET_FILE:mcr_sdl_audio_backend_tests>" fail)
  endif()

  add_library(mcr_native_track_renderer STATIC src/render/native_track_renderer.cpp)
  target_include_directories(mcr_native_track_renderer
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(mcr_native_track_renderer
    PUBLIC mcr_vehicle_render_data SDL3::SDL3
    PRIVATE OpenGL::GL)
  target_compile_features(mcr_native_track_renderer PUBLIC cxx_std_20)

  add_executable(mcr_track_viewer src/app/native_track_viewer.cpp)
  target_link_libraries(mcr_track_viewer PRIVATE mcr_native_track_renderer)
endif()

if(MSVC)
  target_compile_options(mcr_core PRIVATE /W4)
  target_compile_options(mcr_vehicle_simulation PRIVATE /W4)
  target_compile_options(mcr_vehicle_render_data PRIVATE /W4)
else()
  target_compile_options(mcr_core PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_options(mcr_vehicle_simulation PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_options(mcr_vehicle_render_data PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MCR_BUILD_VIEWER)
  if(MSVC)
    target_compile_options(mcr_native_renderer PRIVATE /W4)
    target_compile_options(mcr_native_track_renderer PRIVATE /W4)
    target_compile_options(mcr_vehicle_viewer PRIVATE /W4)
    target_compile_options(mcr_race_viewer PRIVATE /W4)
    target_compile_options(mcr_track_viewer PRIVATE /W4)
    target_compile_options(mcr_native_race_app PRIVATE /W4)
  else()
    target_compile_options(mcr_native_renderer PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(mcr_native_track_renderer PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(mcr_vehicle_viewer PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(mcr_race_viewer PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(mcr_track_viewer PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(mcr_native_race_app PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()

add_executable(mcr_vehicle_replay src/app/vehicle_replay_cli.cpp)
target_link_libraries(mcr_vehicle_replay PRIVATE mcr_vehicle_simulation)
if(MSVC)
  target_compile_options(mcr_vehicle_replay PRIVATE /W4)
else()
  target_compile_options(mcr_vehicle_replay PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(mini-car-racing src/app/main.cpp)
target_link_libraries(mini-car-racing PRIVATE mcr_core)
if(MCR_BUILD_VIEWER)
  target_sources(mini-car-racing PRIVATE src/app/native_frontend.cpp src/app/native_vehicle_preview.cpp)
  target_link_libraries(mini-car-racing
    PRIVATE mcr_frontend_compose mcr_native_race_app SDL3::SDL3)
  target_compile_definitions(mini-car-racing PRIVATE MCR_HAS_NATIVE_FRONTEND=1)
  add_executable(mcr_frontend_preview_states
    tools/frontend_preview_states.cpp src/app/native_vehicle_preview.cpp)
  target_link_libraries(mcr_frontend_preview_states
    PRIVATE mcr_frontend_compose mcr_native_race_app SDL3::SDL3)
else()
  target_compile_definitions(mini-car-racing PRIVATE MCR_HAS_NATIVE_FRONTEND=0)
endif()

add_executable(mcr_hazard_planner tools/hazard_planner.cpp)
target_link_libraries(mcr_hazard_planner PRIVATE mcr_vehicle_simulation)
add_executable(mcr_datfile_catalog tools/datfile_catalog.cpp)
target_link_libraries(mcr_datfile_catalog PRIVATE mcr_core)
if(MSVC)
  target_compile_options(mcr_datfile_catalog PRIVATE /W4)
else()
  target_compile_options(mcr_datfile_catalog PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(mcr_vehicle_mesh_inspect tools/vehicle_mesh_inspect.cpp)
add_library(mcr_vehicle_mesh_obj_export STATIC tools/vehicle_mesh_obj_export.cpp)
target_include_directories(mcr_vehicle_mesh_obj_export
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(mcr_vehicle_mesh_obj_export PUBLIC mcr_core)
target_link_libraries(mcr_vehicle_mesh_inspect PRIVATE mcr_vehicle_mesh_obj_export)
if(MSVC)
  target_compile_options(mcr_vehicle_mesh_inspect PRIVATE /W4)
  target_compile_options(mcr_vehicle_mesh_obj_export PRIVATE /W4)
else()
  target_compile_options(mcr_vehicle_mesh_inspect PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_options(mcr_vehicle_mesh_obj_export PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MCR_BUILD_TESTS)
  include(CTest)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(BUILD_TESTING)
    find_package(Threads REQUIRED)

    add_executable(mcr_vehicle_simulation_tests
      tests/vehicle_simulation_test.cpp)
    target_link_libraries(mcr_vehicle_simulation_tests
      PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_vehicle_simulation_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_vehicle_simulation_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME vehicle-simulation
      COMMAND mcr_vehicle_simulation_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mcr09-drive-coherence.mcrtrace)
    add_test(NAME mcr09-drive-replay-fixture
      COMMAND mcr_vehicle_replay
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mcr09-drive-60s.mcrtrace)
    add_test(NAME mcr09-drive-coherence-replay-fixture
      COMMAND mcr_vehicle_replay
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mcr09-drive-coherence.mcrtrace)

    add_executable(mcr_vehicle_attributes_tests
      tests/vehicle_attributes_test.cpp)
    target_link_libraries(mcr_vehicle_attributes_tests
      PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_vehicle_attributes_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_vehicle_attributes_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME vehicle-attributes
      COMMAND mcr_vehicle_attributes_tests)

    add_executable(mcr_original_physics_tests
      tests/original_physics_test.cpp)
    target_link_libraries(mcr_original_physics_tests
      PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_original_physics_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_original_physics_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME original-physics
      COMMAND mcr_original_physics_tests)

    add_executable(mcr_original_upgrade_formula_tests
      tests/original_upgrade_formula_test.cpp)
    target_link_libraries(mcr_original_upgrade_formula_tests
      PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_original_upgrade_formula_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_original_upgrade_formula_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME original-upgrade-formula
      COMMAND mcr_original_upgrade_formula_tests)

    add_executable(mcr_course_minimap_tests tests/course_minimap_test.cpp)
    target_link_libraries(mcr_course_minimap_tests PRIVATE mcr_core)
    if(MSVC)
      target_compile_options(mcr_course_minimap_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_course_minimap_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME course-minimap COMMAND mcr_course_minimap_tests)

    add_executable(mcr_system_font_tests tests/system_font_test.cpp)
    target_link_libraries(mcr_system_font_tests PRIVATE mcr_core)
    if(MSVC)
      target_compile_options(mcr_system_font_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_system_font_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME system-font COMMAND mcr_system_font_tests
      WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

    add_executable(mcr_hud_sprite_tests tests/hud_sprite_test.cpp)
    target_link_libraries(mcr_hud_sprite_tests PRIVATE mcr_core)
    if(MSVC)
      target_compile_options(mcr_hud_sprite_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_hud_sprite_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME hud-sprite COMMAND mcr_hud_sprite_tests
      WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

    add_executable(mcr_texture_bank_tests tests/texture_bank_test.cpp)
    target_link_libraries(mcr_texture_bank_tests PRIVATE mcr_core)
    if(MSVC)
      target_compile_options(mcr_texture_bank_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_texture_bank_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME texture-bank COMMAND mcr_texture_bank_tests
      WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

    add_executable(mcr_time_trial_hud_tests tests/time_trial_hud_test.cpp)
    target_link_libraries(mcr_time_trial_hud_tests PRIVATE mcr_core)
    if(MSVC)
      target_compile_options(mcr_time_trial_hud_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_time_trial_hud_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME time-trial-hud COMMAND mcr_time_trial_hud_tests)

    add_executable(mcr_destruction_effect_tests
      tests/destruction_effect_test.cpp)
    target_link_libraries(mcr_destruction_effect_tests
      PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_destruction_effect_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_destruction_effect_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME destruction-effect COMMAND mcr_destruction_effect_tests)

    add_executable(mcr_time_trial_session_tests
      tests/time_trial_session_test.cpp)
    target_link_libraries(mcr_time_trial_session_tests
      PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_time_trial_session_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_time_trial_session_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME time-trial-session
      COMMAND mcr_time_trial_session_tests)

    add_executable(mcr_course_segment_crossing_tests tests/course_segment_crossing_test.cpp)
    target_link_libraries(mcr_course_segment_crossing_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_course_segment_crossing_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_course_segment_crossing_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME course-segment-crossing COMMAND mcr_course_segment_crossing_tests)

    add_executable(mcr_fun_mode_limit_tests tests/fun_mode_limit_test.cpp)
    target_link_libraries(mcr_fun_mode_limit_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_mode_limit_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_mode_limit_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-mode-limit COMMAND mcr_fun_mode_limit_tests)

    add_executable(mcr_fun_objective_candidates_tests tests/fun_objective_candidates_test.cpp)
    target_link_libraries(mcr_fun_objective_candidates_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_objective_candidates_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_objective_candidates_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-objective-candidates COMMAND mcr_fun_objective_candidates_tests)

    add_executable(mcr_fun_mode_session_tests tests/fun_mode_session_test.cpp)
    target_link_libraries(mcr_fun_mode_session_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_mode_session_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_mode_session_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-mode-session COMMAND mcr_fun_mode_session_tests)

    add_executable(mcr_fun_projectile_owner_tests tests/fun_projectile_owner_test.cpp)
    target_link_libraries(mcr_fun_projectile_owner_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_projectile_owner_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_projectile_owner_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-projectile-owner COMMAND mcr_fun_projectile_owner_tests)

    add_executable(mcr_fun_projectile_impact_tests tests/fun_projectile_impact_test.cpp)
    target_link_libraries(mcr_fun_projectile_impact_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_projectile_impact_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_projectile_impact_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-projectile-impact COMMAND mcr_fun_projectile_impact_tests)

    add_executable(mcr_fun_destruction_effects_tests tests/fun_destruction_effects_test.cpp)
    target_link_libraries(mcr_fun_destruction_effects_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_destruction_effects_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_destruction_effects_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-destruction-effects COMMAND mcr_fun_destruction_effects_tests)

    add_executable(mcr_original_point_containment_tests tests/original_point_containment_test.cpp)
    target_link_libraries(mcr_original_point_containment_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_original_point_containment_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_original_point_containment_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME original-point-containment COMMAND mcr_original_point_containment_tests)

    add_executable(mcr_fun_projectile_expiry_tests tests/fun_projectile_expiry_test.cpp)
    target_link_libraries(mcr_fun_projectile_expiry_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_projectile_expiry_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_projectile_expiry_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-projectile-expiry COMMAND mcr_fun_projectile_expiry_tests)

    add_executable(mcr_fun_tracer_line_tests tests/fun_tracer_line_test.cpp)
    target_link_libraries(mcr_fun_tracer_line_tests PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_fun_tracer_line_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_tracer_line_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-tracer-line COMMAND mcr_fun_tracer_line_tests)

    # Replays the ignored local Original capture; skips (exit 77) when it is absent.
    add_executable(mcr_fun_line_pixels_verify analysis/qa_harness/fun_line_pixels_verify.cpp)
    target_link_libraries(mcr_fun_line_pixels_verify PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_fun_line_pixels_verify PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_line_pixels_verify PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set(mcr_line_capture "${CMAKE_CURRENT_SOURCE_DIR}/analysis/raw/qa-harness/mcr13-v4-mg-line-c/qa-io")
    add_test(NAME fun-tracer-line-capture
      COMMAND mcr_fun_line_pixels_verify "${mcr_line_capture}/fun_line_pixels.bin"
              "${mcr_line_capture}/fun_line_dda.bin")
    set_tests_properties(fun-tracer-line-capture PROPERTIES SKIP_RETURN_CODE 77)

    # MCR-13 pass V6: original rear-object blits against the native sprite compositor. Each
    # test reads an ignored local Original capture and a local DAT 357 copy; it skips (77) when
    # either is absent.
    add_executable(mcr_fun_rear_sprite_verify analysis/qa_harness/fun_rear_sprite_verify.cpp)
    target_link_libraries(mcr_fun_rear_sprite_verify PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_fun_rear_sprite_verify PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_rear_sprite_verify PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    set(mcr_rear_sprite_dat357 "${CMAKE_CURRENT_SOURCE_DIR}/analysis/raw/qa-harness/mcr13-r201-plasma-draw/dat357.bin")
    foreach(mcr_rear_run IN ITEMS mcr13-v1-mine-m4-a mcr13-v1-oil-m4-a mcr13-v1-glue-m4-a mcr13-v1-emp-m4-a mcr13-v1-cluster-m6-a)
      set(mcr_rear_dir "${CMAKE_CURRENT_SOURCE_DIR}/analysis/raw/qa-harness/${mcr_rear_run}/qa-io")
      add_test(NAME fun-rear-sprite-${mcr_rear_run}
        COMMAND mcr_fun_rear_sprite_verify "${mcr_rear_dir}/fun_rear_sprite_pixels.bin"
                "${mcr_rear_sprite_dat357}" "${mcr_rear_dir}/fun_rear_sprite_visibility.bin")
      set_tests_properties(fun-rear-sprite-${mcr_rear_run} PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()

    add_executable(mcr_fun_qa_stationary_participant_tests tests/fun_qa_stationary_participant_test.cpp)
    target_link_libraries(mcr_fun_qa_stationary_participant_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_qa_stationary_participant_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_qa_stationary_participant_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-qa-stationary-participant COMMAND mcr_fun_qa_stationary_participant_tests)

    add_executable(mcr_combat_scenario_tests tests/combat_scenario_test.cpp)
    target_link_libraries(mcr_combat_scenario_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_combat_scenario_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_combat_scenario_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME combat-scenario COMMAND mcr_combat_scenario_tests)

    add_executable(mcr_combat_three_car_disruptor_tests tests/combat_three_car_disruptor_test.cpp)
    target_link_libraries(mcr_combat_three_car_disruptor_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_combat_three_car_disruptor_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_combat_three_car_disruptor_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME combat-three-car-disruptor COMMAND mcr_combat_three_car_disruptor_tests)

    add_executable(mcr_combat_emp_latched_special_tests tests/combat_emp_latched_special_test.cpp)
    target_link_libraries(mcr_combat_emp_latched_special_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_combat_emp_latched_special_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_combat_emp_latched_special_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME combat-emp-latched-special COMMAND mcr_combat_emp_latched_special_tests)

    add_executable(mcr_combat_cues_tests tests/combat_cues_test.cpp)
    target_link_libraries(mcr_combat_cues_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_combat_cues_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_combat_cues_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME combat-cues COMMAND mcr_combat_cues_tests)

    add_executable(mcr_combat_audio_playback_tests tests/combat_audio_playback_test.cpp)
    target_link_libraries(mcr_combat_audio_playback_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_combat_audio_playback_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_combat_audio_playback_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME combat-audio-playback COMMAND mcr_combat_audio_playback_tests)

    add_executable(mcr_fun_participant_combat_tests tests/fun_participant_combat_test.cpp)
    target_link_libraries(mcr_fun_participant_combat_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_participant_combat_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_participant_combat_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-participant-combat COMMAND mcr_fun_participant_combat_tests)

    add_executable(mcr_fun_vehicle_collision_pass_tests tests/fun_vehicle_collision_pass_test.cpp)
    target_link_libraries(mcr_fun_vehicle_collision_pass_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_vehicle_collision_pass_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_vehicle_collision_pass_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-vehicle-collision-pass COMMAND mcr_fun_vehicle_collision_pass_tests)

    add_executable(mcr_original_object_contact_tests tests/original_object_contact_test.cpp)
    target_link_libraries(mcr_original_object_contact_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_original_object_contact_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_original_object_contact_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME original-object-contact COMMAND mcr_original_object_contact_tests)

    add_executable(mcr_fun_flag_world_tests tests/fun_flag_world_test.cpp)
    target_link_libraries(mcr_fun_flag_world_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_flag_world_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_flag_world_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-flag-world COMMAND mcr_fun_flag_world_tests)

    add_executable(mcr_vehicle_collision_tests tests/vehicle_collision_test.cpp)
    target_link_libraries(mcr_vehicle_collision_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_vehicle_collision_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_vehicle_collision_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME vehicle-collision COMMAND mcr_vehicle_collision_tests)

    add_executable(mcr_vehicle_collision_extents_tests tests/vehicle_collision_extents_test.cpp)
    target_link_libraries(mcr_vehicle_collision_extents_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_vehicle_collision_extents_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_vehicle_collision_extents_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME vehicle-collision-extents COMMAND mcr_vehicle_collision_extents_tests)

    add_executable(mcr_fun_rear_contact_tests tests/fun_rear_contact_test.cpp)
    target_link_libraries(mcr_fun_rear_contact_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_rear_contact_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_rear_contact_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-rear-contact COMMAND mcr_fun_rear_contact_tests)

    add_executable(mcr_fun_damage_effects_tests tests/fun_damage_effects_test.cpp)
    target_link_libraries(mcr_fun_damage_effects_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_damage_effects_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_damage_effects_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-damage-effects COMMAND mcr_fun_damage_effects_tests)

    add_executable(mcr_combat_vehicle_collision_tests tests/combat_vehicle_collision_test.cpp)
    target_link_libraries(mcr_combat_vehicle_collision_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_combat_vehicle_collision_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_combat_vehicle_collision_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME combat-vehicle-collision COMMAND mcr_combat_vehicle_collision_tests)

    add_executable(mcr_fun_garage_transfer_tests tests/fun_garage_transfer_test.cpp)
    target_link_libraries(mcr_fun_garage_transfer_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_garage_transfer_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_garage_transfer_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-garage-transfer COMMAND mcr_fun_garage_transfer_tests)

    add_executable(mcr_fun_session_lifecycle_tests tests/fun_session_lifecycle_test.cpp)
    target_link_libraries(mcr_fun_session_lifecycle_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_session_lifecycle_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_session_lifecycle_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-session-lifecycle COMMAND mcr_fun_session_lifecycle_tests)

    add_executable(mcr_fun_rear_pool_tests tests/fun_rear_pool_test.cpp)
    target_link_libraries(mcr_fun_rear_pool_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_rear_pool_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_rear_pool_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-rear-pool COMMAND mcr_fun_rear_pool_tests)

    add_executable(mcr_fun_low_health_latch_tests tests/fun_low_health_latch_test.cpp)
    target_link_libraries(mcr_fun_low_health_latch_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_low_health_latch_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_low_health_latch_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-low-health-latch COMMAND mcr_fun_low_health_latch_tests)

    add_executable(mcr_fun_nitro_flame_emitter_tests tests/fun_nitro_flame_emitter_test.cpp)
    target_link_libraries(mcr_fun_nitro_flame_emitter_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_nitro_flame_emitter_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_nitro_flame_emitter_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-nitro-flame-emitter COMMAND mcr_fun_nitro_flame_emitter_tests)

    add_executable(mcr_fun_mode_score_tests tests/fun_mode_score_test.cpp)
    target_link_libraries(mcr_fun_mode_score_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_mode_score_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_mode_score_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-mode-score COMMAND mcr_fun_mode_score_tests)

    add_executable(mcr_fun_flag_rule_order_tests tests/fun_flag_rule_order_test.cpp)
    target_link_libraries(mcr_fun_flag_rule_order_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_flag_rule_order_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_flag_rule_order_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-flag-rule-order COMMAND mcr_fun_flag_rule_order_tests)

    add_executable(mcr_fun_course_objects_tests tests/fun_course_objects_test.cpp)
    target_link_libraries(mcr_fun_course_objects_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_course_objects_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_course_objects_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-course-objects COMMAND mcr_fun_course_objects_tests)

    add_executable(mcr_fun_object_pass_tests tests/fun_object_pass_test.cpp)
    target_link_libraries(mcr_fun_object_pass_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_object_pass_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_object_pass_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME fun-object-pass COMMAND mcr_fun_object_pass_tests)

    add_executable(mcr_ghost_track_tests tests/ghost_track_test.cpp)
    target_link_libraries(mcr_ghost_track_tests PRIVATE mcr_vehicle_simulation)
    add_test(NAME ghost-track COMMAND mcr_ghost_track_tests)

    add_executable(mcr_original_vehicle_replay_tests
      tests/original_vehicle_replay_test.cpp)
    target_link_libraries(mcr_original_vehicle_replay_tests
      PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_original_vehicle_replay_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_original_vehicle_replay_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME original-vehicle-replay
      COMMAND mcr_original_vehicle_replay_tests)

    add_executable(mcr_native_drive_loop_diagnostics_tests
      tests/native_drive_loop_diagnostics_test.cpp)
    target_link_libraries(mcr_native_drive_loop_diagnostics_tests
      PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_native_drive_loop_diagnostics_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_native_drive_loop_diagnostics_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME native-drive-loop-diagnostics
      COMMAND mcr_native_drive_loop_diagnostics_tests)

    add_executable(mcr_core_tests tests/version_test.cpp)
    target_link_libraries(mcr_core_tests PRIVATE mcr_core)
    add_test(NAME core-version COMMAND mcr_core_tests)

    add_executable(mcr_frontend_navigation_tests
      tests/frontend_navigation_test.cpp)
    target_link_libraries(mcr_frontend_navigation_tests PRIVATE mcr_core)
    add_test(NAME frontend-navigation COMMAND mcr_frontend_navigation_tests)

    # Behaviour-edge enumeration; compiles the navigation test into the tool.
    add_executable(mcr_frontend_edge_dump tools/frontend_edge_dump.cpp)
    target_link_libraries(mcr_frontend_edge_dump PRIVATE mcr_core)
    if(NOT MSVC)
      target_compile_options(mcr_frontend_edge_dump PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(Python3_Interpreter_FOUND)
      add_test(NAME frontend-transition-coverage
        COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/mcr_frontend_transition_coverage.py"
          --check --dumper "$<TARGET_FILE:mcr_frontend_edge_dump>")
    endif()

    add_executable(mcr_frontend_garage_tests tests/frontend_garage_test.cpp)
    target_link_libraries(mcr_frontend_garage_tests PRIVATE mcr_core)
    add_test(NAME frontend-garage COMMAND mcr_frontend_garage_tests)

    add_executable(mcr_frontend_skin_tests tests/frontend_skin_test.cpp)
    target_link_libraries(mcr_frontend_skin_tests PRIVATE mcr_core)
    add_test(NAME frontend-skin COMMAND mcr_frontend_skin_tests)

    add_executable(mcr_frontend_compose_tests tests/frontend_compose_test.cpp)
    target_link_libraries(mcr_frontend_compose_tests PRIVATE mcr_frontend_compose)
    add_test(NAME frontend-compose COMMAND mcr_frontend_compose_tests)

    add_executable(mcr_datfile_index_tests tests/datfile_index_test.cpp)
    target_link_libraries(mcr_datfile_index_tests PRIVATE mcr_core)
    add_test(NAME datfile-index COMMAND mcr_datfile_index_tests)

    add_executable(mcr_intro_playback_tests tests/intro_playback_test.cpp)
    target_link_libraries(mcr_intro_playback_tests PRIVATE mcr_core)
    add_test(NAME intro-playback COMMAND mcr_intro_playback_tests)

    add_executable(mcr_msd_tests tests/asphalt_duell_msd_test.cpp)
    target_link_libraries(mcr_msd_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-msd COMMAND mcr_msd_tests)

    add_executable(mcr_msd_decoder_tests tests/asphalt_duell_msd_decoder_test.cpp)
    target_link_libraries(mcr_msd_decoder_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-msd-decoder COMMAND mcr_msd_decoder_tests)

    add_executable(mcr_frontend_image_tests
      tests/asphalt_duell_frontend_image_test.cpp)
    target_link_libraries(mcr_frontend_image_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-frontend-image COMMAND mcr_frontend_image_tests)

    add_executable(mcr_frontend_image_asset_tests
      tests/asphalt_duell_frontend_image_asset_test.cpp)
    target_link_libraries(mcr_frontend_image_asset_tests PRIVATE mcr_core)

    add_executable(mcr_frontend_profile_tests tests/frontend_profile_test.cpp)
    target_link_libraries(mcr_frontend_profile_tests PRIVATE mcr_core)
    add_test(NAME frontend-profile COMMAND mcr_frontend_profile_tests)
    add_executable(mcr_profile_tests tests/asphalt_duell_profile_test.cpp)
    target_link_libraries(mcr_profile_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-profile COMMAND mcr_profile_tests)

    add_executable(mcr_destruction_mesh_tests
      tests/asphalt_duell_destruction_mesh_test.cpp)
    target_link_libraries(mcr_destruction_mesh_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-destruction-mesh
      COMMAND mcr_destruction_mesh_tests)

    add_executable(mcr_bm15_tests tests/asphalt_duell_bm15_test.cpp)
    target_link_libraries(mcr_bm15_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-bm15 COMMAND mcr_bm15_tests)

    add_executable(mcr_audio_clip_tests tests/audio_clip_test.cpp)
    target_link_libraries(mcr_audio_clip_tests PRIVATE mcr_core)
    add_test(NAME audio-clip COMMAND mcr_audio_clip_tests)

    add_executable(mcr_datfile_catalog_tests tests/datfile_catalog_test.cpp)
    target_link_libraries(mcr_datfile_catalog_tests PRIVATE mcr_core)
    add_test(NAME datfile-catalog-analysis COMMAND mcr_datfile_catalog_tests)

    add_executable(mcr_resource139_tests tests/resource139_test.cpp)
    target_link_libraries(mcr_resource139_tests PRIVATE mcr_core)
    add_test(NAME resource139-decoder COMMAND mcr_resource139_tests)

    add_executable(mcr_mesh_payload_tests tests/mesh_payload_test.cpp)
    target_link_libraries(mcr_mesh_payload_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-mesh-payload COMMAND mcr_mesh_payload_tests)

    add_executable(mcr_course_payload_tests tests/course_payload_test.cpp)
    target_link_libraries(mcr_course_payload_tests
      PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_course_payload_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_course_payload_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME asphalt-duell-course-payload COMMAND mcr_course_payload_tests)

    add_executable(mcr_course_tile_pattern_tests
      tests/course_tile_pattern_test.cpp)
    target_link_libraries(mcr_course_tile_pattern_tests PRIVATE mcr_core)
    if(MSVC)
      target_compile_options(mcr_course_tile_pattern_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_course_tile_pattern_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME asphalt-duell-course-tile-pattern
      COMMAND mcr_course_tile_pattern_tests)

    add_executable(mcr_course_tile_renderer_tests
      tests/course_tile_renderer_test.cpp)
    target_link_libraries(mcr_course_tile_renderer_tests
      PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_course_tile_renderer_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_course_tile_renderer_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME asphalt-duell-course-tile-renderer
      COMMAND mcr_course_tile_renderer_tests)

    add_executable(mcr_course_tile_map_renderer_tests
      tests/course_tile_map_renderer_test.cpp)
    target_link_libraries(mcr_course_tile_map_renderer_tests
      PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_course_tile_map_renderer_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_course_tile_map_renderer_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME asphalt-duell-course-tile-map-renderer
      COMMAND mcr_course_tile_map_renderer_tests)

    add_executable(mcr_course_viewer_navigation_tests
      tests/course_viewer_navigation_test.cpp)
    target_link_libraries(mcr_course_viewer_navigation_tests PRIVATE mcr_core)
    if(MSVC)
      target_compile_options(mcr_course_viewer_navigation_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_course_viewer_navigation_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME course-viewer-navigation
      COMMAND mcr_course_viewer_navigation_tests)

    add_executable(mcr_fun_course_objects_asset_tests tests/fun_course_objects_asset_test.cpp)
    target_link_libraries(mcr_fun_course_objects_asset_tests PRIVATE mcr_vehicle_simulation)
    add_executable(mcr_fun_objective_candidates_asset_tests tests/fun_objective_candidates_asset_test.cpp)
    target_link_libraries(mcr_fun_objective_candidates_asset_tests PRIVATE mcr_vehicle_simulation)
    add_executable(mcr_fun_pickup_replacement_asset_tests tests/fun_pickup_replacement_asset_test.cpp)
    target_link_libraries(mcr_fun_pickup_replacement_asset_tests PRIVATE mcr_vehicle_simulation)

    add_executable(mcr_fun_projectile_original_trace_tests tests/fun_projectile_original_trace_test.cpp)
    target_link_libraries(mcr_fun_projectile_original_trace_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_projectile_original_trace_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_projectile_original_trace_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_terrain_edge_asset_tests tests/fun_terrain_edge_asset_test.cpp)
    target_link_libraries(mcr_fun_terrain_edge_asset_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_terrain_edge_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_terrain_edge_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_layered_terrain_asset_tests tests/fun_layered_terrain_asset_test.cpp)
    target_link_libraries(mcr_fun_layered_terrain_asset_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_layered_terrain_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_layered_terrain_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_slope_firing_asset_tests tests/fun_slope_firing_asset_test.cpp)
    target_link_libraries(mcr_fun_slope_firing_asset_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_slope_firing_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_slope_firing_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_model_centre_asset_tests tests/fun_model_centre_asset_test.cpp)
    target_link_libraries(mcr_fun_model_centre_asset_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_model_centre_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_model_centre_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_emp_missile_pair_asset_tests tests/fun_emp_missile_pair_asset_test.cpp)
    target_link_libraries(mcr_fun_emp_missile_pair_asset_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_emp_missile_pair_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_emp_missile_pair_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_quantum_return_asset_tests tests/fun_quantum_return_asset_test.cpp)
    target_link_libraries(mcr_fun_quantum_return_asset_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_quantum_return_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_quantum_return_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_rear_pair_asset_tests tests/fun_rear_pair_asset_test.cpp)
    target_link_libraries(mcr_fun_rear_pair_asset_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_rear_pair_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_rear_pair_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_upgrade_drive_asset_tests tests/fun_upgrade_drive_asset_test.cpp)
    target_link_libraries(mcr_fun_upgrade_drive_asset_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_fun_upgrade_drive_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_fun_upgrade_drive_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_fun_capture_zone_asset_tests tests/fun_capture_zone_asset_test.cpp)
    target_link_libraries(mcr_fun_capture_zone_asset_tests PRIVATE mcr_vehicle_simulation)

    add_executable(mcr_course_payload_asset_tests
      tests/course_payload_asset_test.cpp)
    target_link_libraries(mcr_course_payload_asset_tests
      PRIVATE mcr_vehicle_render_data mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_course_payload_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_course_payload_asset_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    add_executable(mcr_vehicle_resource_map_tests tests/vehicle_resource_map_test.cpp)
    target_link_libraries(mcr_vehicle_resource_map_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-vehicle-resource-map
      COMMAND mcr_vehicle_resource_map_tests)

    add_executable(mcr_vehicle_mesh_obj_export_tests
      tests/vehicle_mesh_obj_export_test.cpp)
    target_link_libraries(mcr_vehicle_mesh_obj_export_tests
      PRIVATE mcr_vehicle_mesh_obj_export Threads::Threads)
    if(MSVC)
      target_compile_options(mcr_vehicle_mesh_obj_export_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_vehicle_mesh_obj_export_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME vehicle-mesh-obj-export
      COMMAND mcr_vehicle_mesh_obj_export_tests)

    add_executable(mcr_vehicle_render_data_tests
      tests/vehicle_render_data_test.cpp)
    target_link_libraries(mcr_vehicle_render_data_tests
      PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_vehicle_render_data_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_vehicle_render_data_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME vehicle-render-data
      COMMAND mcr_vehicle_render_data_tests)

    add_executable(mcr_native_race_projection_asset_tests
      tests/native_race_projection_asset_test.cpp)
    target_link_libraries(mcr_native_race_projection_asset_tests
      PRIVATE mcr_vehicle_render_data mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_native_race_projection_asset_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_native_race_projection_asset_tests
        PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_executable(mcr_scene_state_tests tests/scene_state_test.cpp)
    target_link_libraries(mcr_scene_state_tests PRIVATE mcr_vehicle_render_data)
    if(MSVC)
      target_compile_options(mcr_scene_state_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_scene_state_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME scene-state COMMAND mcr_scene_state_tests)

    if(MCR_BUILD_VIEWER)
      add_executable(mcr_native_renderer_smoke_tests
        tests/native_renderer_smoke_test.cpp)
      target_link_libraries(mcr_native_renderer_smoke_tests
        PRIVATE mcr_native_renderer)
      add_executable(mcr_native_renderer_ghosting_tests
        tests/native_renderer_ghosting_test.cpp)
      target_link_libraries(mcr_native_renderer_ghosting_tests
        PRIVATE mcr_native_renderer)
      add_executable(mcr_native_track_renderer_smoke_tests
        tests/native_track_renderer_smoke_test.cpp)
      target_link_libraries(mcr_native_track_renderer_smoke_tests
        PRIVATE mcr_native_track_renderer)
      if(MSVC)
        target_compile_options(mcr_native_track_renderer_smoke_tests PRIVATE /W4)
      else()
        target_compile_options(mcr_native_track_renderer_smoke_tests
          PRIVATE -Wall -Wextra -Wpedantic)
      endif()
      find_program(MCR_XVFB_RUN xvfb-run)
      if(MCR_XVFB_RUN)
        add_test(NAME native-renderer-smoke
          COMMAND "${CMAKE_COMMAND}" -E env
                  --unset=WAYLAND_DISPLAY SDL_VIDEODRIVER=x11 SDL_VIDEO_DRIVER=x11
                  LIBGL_ALWAYS_SOFTWARE=1
                  SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip
                  "${MCR_XVFB_RUN}" -a
                  -s "-screen 0 800x600x24 +extension GLX +render -noreset"
                  "$<TARGET_FILE:mcr_native_renderer_smoke_tests>")
        add_test(NAME native-renderer-ghosting
          COMMAND "${CMAKE_COMMAND}" -E env
                  --unset=WAYLAND_DISPLAY SDL_VIDEODRIVER=x11 SDL_VIDEO_DRIVER=x11
                  LIBGL_ALWAYS_SOFTWARE=1
                  SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip
                  "${MCR_XVFB_RUN}" -a
                  -s "-screen 0 800x600x24 +extension GLX +render -noreset"
                  "$<TARGET_FILE:mcr_native_renderer_ghosting_tests>")
        add_test(NAME native-track-renderer-texture-smoke
          COMMAND "${CMAKE_COMMAND}" -E env
                  --unset=WAYLAND_DISPLAY SDL_VIDEODRIVER=x11 SDL_VIDEO_DRIVER=x11
                  LIBGL_ALWAYS_SOFTWARE=1
                  SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip
                  "${MCR_XVFB_RUN}" -a
                  -s "-screen 0 800x600x24 +extension GLX +render -noreset"
                  "$<TARGET_FILE:mcr_native_track_renderer_smoke_tests>")
      else()
        message(WARNING "xvfb-run not found; native renderer smoke tests will not be registered")
      endif()
    endif()

    add_executable(mcr_record_chain_tests tests/record_chain_test.cpp)
    target_link_libraries(mcr_record_chain_tests PRIVATE mcr_core)
    add_test(NAME asphalt-duell-record-chain COMMAND mcr_record_chain_tests)

    add_executable(mcr_datfile_asset_tests tests/datfile_asset_test.cpp)
    target_link_libraries(mcr_datfile_asset_tests PRIVATE mcr_core)

    add_executable(mcr_msd_asset_tests tests/asphalt_duell_msd_asset_test.cpp)
    target_link_libraries(mcr_msd_asset_tests PRIVATE mcr_core)

    add_executable(mcr_record_chain_asset_tests tests/record_chain_asset_test.cpp)
    target_link_libraries(mcr_record_chain_asset_tests PRIVATE mcr_core)

    add_executable(mcr_mesh_payload_asset_tests tests/mesh_payload_asset_test.cpp)
    target_link_libraries(mcr_mesh_payload_asset_tests
      PRIVATE mcr_vehicle_simulation)

    add_executable(mcr_fun_grid analysis/qa_harness/fun_grid.cpp)
    target_link_libraries(mcr_fun_grid PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
    add_executable(mcr_fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp)
    target_link_libraries(mcr_fun_pair_replay PRIVATE mcr_vehicle_simulation)
    foreach(component IN ITEMS cpu_parameters opponent_course_navigation cpu_driver versus_results versus_roster versus_seed_regression)
      add_executable(mcr_${component}_tests tests/${component}_test.cpp)
      target_link_libraries(mcr_${component}_tests PRIVATE mcr_vehicle_simulation)
      string(REPLACE "_" "-" test_name "${component}")
      add_test(NAME ${test_name} COMMAND mcr_${component}_tests)
    endforeach()

    add_executable(mcr_versus_grid_shadow analysis/qa_harness/versus_grid_shadow.cpp)
    target_link_libraries(mcr_versus_grid_shadow PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
    add_executable(mcr_versus_tracks analysis/qa_harness/versus_tracks.cpp)
    target_link_libraries(mcr_versus_tracks PRIVATE mcr_vehicle_simulation)
    add_executable(mcr_versus_replay analysis/qa_harness/versus_replay.cpp)
    target_link_libraries(mcr_versus_replay PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
    add_executable(mcr_pool_oracle analysis/qa_harness/pool_oracle.cpp)
    target_link_libraries(mcr_pool_oracle PRIVATE mcr_vehicle_simulation)
    add_executable(mcr_damage_oracle analysis/qa_harness/damage_oracle.cpp)
    target_link_libraries(mcr_damage_oracle PRIVATE mcr_vehicle_simulation)
    add_executable(mcr_state_oracle analysis/qa_harness/state_oracle.cpp)
    target_link_libraries(mcr_state_oracle PRIVATE mcr_vehicle_simulation)

    add_executable(mcr_original_differential_tests tests/original_differential_test.cpp)
    target_link_libraries(mcr_original_differential_tests PRIVATE mcr_vehicle_simulation)
    if(MSVC)
      target_compile_options(mcr_original_differential_tests PRIVATE /W4)
    else()
      target_compile_options(mcr_original_differential_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(Python3_Interpreter_FOUND)
      set(MCR_DAT_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/extracted/asphalt-duell/datfile.dat"
        CACHE FILEPATH "Optional canonical Asphalt Duell DAT used by local asset tests")
      set(MCR_EXE_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/original/asphalt-duell/AsphaltDuell.exe"
        CACHE FILEPATH "Optional hash-pinned Asphalt Duell executable used for embedded wheel material")
      set(MCR_DAT_ASSET_GATE
        "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/run_canonical_dat_asset_test.py")
      # Keep the gate and its missing-DAT exit code together for every test.
      function(mcr_add_dat_test name target)
        add_test(NAME "${name}"
          COMMAND "${Python3_EXECUTABLE}" "${MCR_DAT_ASSET_GATE}"
                  "$<TARGET_FILE:${target}>" "${MCR_DAT_ASSET}")
        set_tests_properties("${name}" PROPERTIES SKIP_RETURN_CODE 77)
      endfunction()

      mcr_add_dat_test(datfile-index-local-asset mcr_datfile_asset_tests)
      mcr_add_dat_test(msd-local-asset mcr_msd_asset_tests)
      mcr_add_dat_test(frontend-image-local-asset mcr_frontend_image_asset_tests)
      mcr_add_dat_test(record-chain-local-asset mcr_record_chain_asset_tests)
      add_executable(mcr_combat_audio_asset_tests tests/combat_audio_asset_test.cpp)
      target_link_libraries(mcr_combat_audio_asset_tests PRIVATE mcr_core)
      if(MSVC)
        target_compile_options(mcr_combat_audio_asset_tests PRIVATE /W4)
      else()
        target_compile_options(mcr_combat_audio_asset_tests PRIVATE -Wall -Wextra -Wpedantic)
      endif()
      mcr_add_dat_test(combat-audio-local-asset mcr_combat_audio_asset_tests)
      mcr_add_dat_test(mesh-payload-local-asset mcr_mesh_payload_asset_tests)
      add_test(NAME native-race-projection-local-capture
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/run_native_race_projection_capture_test.py"
                "$<TARGET_FILE:mcr_native_race_projection_asset_tests>"
                "${MCR_DAT_ASSET}"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/raw/runtime-traces/mcr03/followup/20261110T223240Z-89518/mcr08-projected-body-vertices.bin"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/raw/runtime-traces/mcr03/followup/20261110T223240Z-89518/mcr08-body-matrix-204.bin"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/raw/runtime-traces/mcr03/followup/20261110T223240Z-89518/mcr08-body-matrix-244.bin"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mcr09-drive-coherence.mcrtrace")
      mcr_add_dat_test(fun-objective-candidates-local-asset mcr_fun_objective_candidates_asset_tests)
      mcr_add_dat_test(fun-pickup-replacement-local-asset mcr_fun_pickup_replacement_asset_tests)
      mcr_add_dat_test(fun-projectile-original-trace-local-asset mcr_fun_projectile_original_trace_tests)
      mcr_add_dat_test(fun-projectile-expiry-local-asset mcr_fun_projectile_expiry_tests)
      mcr_add_dat_test(fun-terrain-edge-local-asset mcr_fun_terrain_edge_asset_tests)
      mcr_add_dat_test(fun-layered-terrain-local-asset mcr_fun_layered_terrain_asset_tests)
      mcr_add_dat_test(fun-slope-firing-local-asset mcr_fun_slope_firing_asset_tests)
      mcr_add_dat_test(fun-model-centre-local-asset mcr_fun_model_centre_asset_tests)
      mcr_add_dat_test(fun-course-objects-local-asset mcr_fun_course_objects_asset_tests)
      mcr_add_dat_test(fun-emp-missile-pair-local-asset mcr_fun_emp_missile_pair_asset_tests)
      mcr_add_dat_test(fun-quantum-return-local-asset mcr_fun_quantum_return_asset_tests)
      mcr_add_dat_test(fun-rear-pair-local-asset mcr_fun_rear_pair_asset_tests)
      mcr_add_dat_test(fun-upgrade-drive-local-asset mcr_fun_upgrade_drive_asset_tests)
      mcr_add_dat_test(vehicle-collision-extents-local-asset mcr_vehicle_collision_extents_tests)
      mcr_add_dat_test(fun-capture-zone-local-asset mcr_fun_capture_zone_asset_tests)
      mcr_add_dat_test(course-candidate-local-asset mcr_course_payload_asset_tests)
      mcr_add_dat_test(original-differential-local-asset mcr_original_differential_tests)
      add_test(NAME destruction-mesh-local-exe
        COMMAND "$<TARGET_FILE:mcr_destruction_mesh_tests>" "${MCR_EXE_ASSET}")
      add_test(NAME bm15-fire-local-dat
        COMMAND "$<TARGET_FILE:mcr_bm15_tests>" "${MCR_DAT_ASSET}")
      set_tests_properties(native-race-projection-local-capture
        destruction-mesh-local-exe bm15-fire-local-dat
        PROPERTIES SKIP_RETURN_CODE 77)
      # MCR-13 full-viewport EMP Missile hit: the pre-HUD P1 viewport and the post-HUD P0
      # viewport (HUD boxes excluded) against retained local captures; skips (77) when absent.
      add_test(NAME fun-fullframe-emp-missile-local-capture
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/fun_fullframe_compare.py"
                --check --no-images)
      set_tests_properties(fun-fullframe-emp-missile-local-capture PROPERTIES SKIP_RETURN_CODE 77)
      # Decoding all 3,650 intro frames takes about a minute and exercises the
      # same mcr_core code in every preset; the core preset leaves it to dev.
      if(MCR_SKIP_FULL_INTRO_DECODE)
        set_tests_properties(msd-local-asset PROPERTIES DISABLED TRUE)
      endif()

      if(MCR_BUILD_VIEWER AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND MCR_XVFB_RUN)
        add_test(NAME mcr06-canonical-appearance-validation
          COMMAND "${CMAKE_COMMAND}" -E env
                  --unset=WAYLAND_DISPLAY SDL_VIDEODRIVER=x11 SDL_VIDEO_DRIVER=x11
                  "${Python3_EXECUTABLE}"
                  "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/run_mcr06_asset_validation.py"
                  --viewer "$<TARGET_FILE:mcr_vehicle_viewer>"
                  --dat "${MCR_DAT_ASSET}"
                  --exe "${MCR_EXE_ASSET}"
                  --xvfb-run "${MCR_XVFB_RUN}")
        set_tests_properties(mcr06-canonical-appearance-validation
          PROPERTIES SKIP_RETURN_CODE 77)
      endif()

      add_test(NAME inventory-tool
        COMMAND "${Python3_EXECUTABLE}" -m unittest discover
                -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p "test_inventory.py")
      add_test(NAME fun-smoke-controlled-input
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fun_smoke_controlled_input.py")
      add_test(NAME vehicle-resource-map-verifier
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_vehicle_resource_verifier.py")
      add_test(NAME mcr06-visibility-resource-decoder
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mcr06_visibility_decoder.py")
      add_test(NAME mcr03-dat-read-trace
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mcr03_dat_read_trace.py")
      add_test(NAME mcr06-stage-matrix-preservation
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mcr06_stage_matrix_preservation.py")
      add_test(NAME datfile-catalog-cli
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/datfile_catalog_cli_test.py"
                "$<TARGET_FILE:mcr_datfile_catalog>")
      add_test(NAME docs-validation
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/check_docs.py"
                --root "${CMAKE_CURRENT_SOURCE_DIR}")
      add_test(NAME docs-validator-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_check_docs.py")
      add_test(NAME qa-harness-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qa_harness.py")
      add_test(NAME fun-audio-compare-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fun_audio_compare.py")
      add_test(NAME fun-upgrade-runtime-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fun_upgrade_runtime.py")
      add_test(NAME fun-drive-compare-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fun_drive_compare.py")
      # Exercise CLI dispatch and the full source-owned asset-free registry
      # in both CI presets. No optional reference may satisfy this test.
      add_test(NAME state-oracle-synthetic
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/mcr_qa_harness.py"
                oracle-suite --profile synthetic --build "$<TARGET_FILE_DIR:mcr_state_oracle>")
      add_test(NAME state-oracle-local-fun
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/check_fun_damage_replays.py"
                --native-bin "$<TARGET_FILE:mcr_fun_pair_replay>" --oracle)
      set_tests_properties(state-oracle-local-fun PROPERTIES SKIP_RETURN_CODE 77)
      add_test(NAME state-oracle-commands-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_race_commands.py")
      add_test(NAME state-oracle-suite-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_oracle_suite.py")
      add_test(NAME state-oracle-damage-unit
        COMMAND "${CMAKE_COMMAND}" -E env "MCR_QA_DAMAGE=$<TARGET_FILE:mcr_damage_oracle>"
                "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_damage_oracle.py")
      add_test(NAME state-oracle-pool-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_pool_oracle.py")
      add_test(NAME state-oracle-fun-motion-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fun_shot_motion.py")
      add_test(NAME state-oracle-keep-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_keep_oracle.py")
      add_test(NAME state-oracle-fun-capture-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fun_capture.py")
      foreach(scenario IN ITEMS r13-parked r13-moving armor-control r20 r219 r225 r226 r227 r228 e1-layer)
        add_test(NAME state-oracle-local-fun-${scenario}
          COMMAND "${Python3_EXECUTABLE}"
                  "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/fun_cases.py"
                  replay "${scenario}" --native "$<TARGET_FILE:mcr_fun_pair_replay>" --local)
        set_tests_properties(state-oracle-local-fun-${scenario} PROPERTIES SKIP_RETURN_CODE 77)
      endforeach()
      foreach(scenario IN ITEMS n1 n1-control moving-ram moving-ram-control
                                n2-p0 n2-p1 n2-both n2-recovery
                                n3-busy n3-persistent n3-retarget n4-armor n4-full
                                e1-trio e1-pair e1-rear e1-jump e1-nitro e1-fragments)
        add_test(NAME state-oracle-local-grid-${scenario}
          COMMAND "${Python3_EXECUTABLE}"
                  "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/fun_cases.py"
                  grid "${scenario}" --native "$<TARGET_FILE:mcr_fun_grid>" --local)
        set_tests_properties(state-oracle-local-grid-${scenario} PROPERTIES SKIP_RETURN_CODE 77)
      endforeach()
      foreach(scenario IN ITEMS r225 n1 n1-control n2-recovery n3-busy n3-persistent e1-layer)
        add_test(NAME state-oracle-local-repeat-${scenario}
          COMMAND "${Python3_EXECUTABLE}"
                  "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/fun_cases.py"
                  repeat "${scenario}" --local)
        set_tests_properties(state-oracle-local-repeat-${scenario} PROPERTIES SKIP_RETURN_CODE 77)
      endforeach()
      foreach(phase IN ITEMS repeat replay substitution offline live)
        add_test(NAME state-oracle-local-cpu-${phase}
          COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.cpu_comparison
                  --phase "${phase}" --native "$<TARGET_FILE:mcr_versus_replay>" --local)
        set_tests_properties(state-oracle-local-cpu-${phase} PROPERTIES
          WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)
      endforeach()
      foreach(level IN ITEMS medium hard)
        foreach(phase IN ITEMS repeat offline live)
          add_test(NAME state-oracle-local-cpu-${level}-${phase}
            COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.cpu_comparison
                    --phase "${phase}" --level "${level}" --native "$<TARGET_FILE:mcr_versus_replay>" --local)
          set_tests_properties(state-oracle-local-cpu-${level}-${phase} PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)
        endforeach()
      endforeach()
      foreach(phase IN ITEMS offline live)
        add_test(NAME state-oracle-local-cpu-grid-${phase}
          COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.versus_grid
                  --phase "${phase}" --shadow "$<TARGET_FILE:mcr_versus_grid_shadow>" --local)
        set_tests_properties(state-oracle-local-cpu-grid-${phase} PROPERTIES
          WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)
      endforeach()
      add_test(NAME state-oracle-local-cpu-grid-repeat
        COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.versus_grid
                --phase live --shadow "$<TARGET_FILE:mcr_versus_grid_shadow>" --repeat --local)
      set_tests_properties(state-oracle-local-cpu-grid-repeat PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)
      foreach(phase IN ITEMS offline live)
        add_test(NAME state-oracle-local-cpu-late-grid-${phase}
          COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.versus_grid
                  --phase "${phase}" --late-seed 25743 --repeat
                  --shadow "$<TARGET_FILE:mcr_versus_grid_shadow>" --local)
        set_tests_properties(state-oracle-local-cpu-late-grid-${phase} PROPERTIES
          WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
      endforeach()
      foreach(scenario IN ITEMS defaults effects)
        if(scenario STREQUAL defaults)
          set(grid_seed 0)
        else()
          set(grid_seed 4294967295)
        endif()
        add_test(NAME state-oracle-local-cpu-grid-${scenario}
          COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.versus_grid
                  --phase live --late-seed "${grid_seed}" "--${scenario}" --repeat
                  --shadow "$<TARGET_FILE:mcr_versus_grid_shadow>" --local)
        set_tests_properties(state-oracle-local-cpu-grid-${scenario} PROPERTIES
          WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
      endforeach()
      add_test(NAME state-oracle-local-cpu-rematch
        COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.versus_rematch
                --native "$<TARGET_FILE:mcr_versus_replay>" --repeat --local)
      set_tests_properties(state-oracle-local-cpu-rematch PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)
      add_test(NAME state-oracle-local-cpu-grid-rematch
        COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.versus_grid_rematch
                --native "$<TARGET_FILE:mcr_versus_grid_shadow>" --repeat --local)
      set_tests_properties(state-oracle-local-cpu-grid-rematch PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77 RUN_SERIAL TRUE)
      foreach(scenario IN ITEMS gear course4 jump)
        foreach(phase IN ITEMS repeat offline live)
          add_test(NAME state-oracle-local-cpu-${scenario}-${phase}
            COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.cpu_comparison
                    --phase "${phase}" --scenario "${scenario}" --native "$<TARGET_FILE:mcr_versus_replay>" --local)
          set_tests_properties(state-oracle-local-cpu-${scenario}-${phase} PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)
        endforeach()
      endforeach()
      add_test(NAME state-oracle-unit
        COMMAND "${CMAKE_COMMAND}" -E env "MCR_QA_ORACLE=$<TARGET_FILE:mcr_state_oracle>"
                "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_state_oracle.py")
      foreach(scenario IN ITEMS left_turn repeat brake_reverse wall_hit c4_ramp_booster_jump
                                bridge_c10_round_trip_s20 c27_volcanic_ground_s20 lap_c0_finish_full_s20
                                c24_reverse c4_bounce_recovery c3_drift_recovery c21_ice_slide
                                route-c0_start_return repeat-route-c0_start_return
                                route-lap_c0_finish_full route-bridge_c10_round_trip
                                commands-versus p1-substitution computer-lap repeat-computer-lap
                                n4-keep repeat-n4-keep)
        add_test(NAME state-oracle-local-${scenario}
          COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_state_oracle.py"
                  --local "$<TARGET_FILE:mcr_state_oracle>" "${scenario}")
        set_tests_properties(state-oracle-local-${scenario} PROPERTIES SKIP_RETURN_CODE 77)
      endforeach()
      add_test(NAME inventory-audit-unit
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/test_mcr_preservation_audit.py")
      add_test(NAME inventory-audit-check
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/mcr_preservation_audit.py"
                --check)
      add_test(NAME qa-harness-local-integration
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qa_harness_integration.py"
                --ctest-skip-77)
      set_tests_properties(qa-harness-local-integration
        PROPERTIES SKIP_RETURN_CODE 77)
      if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME headless-runner-safety
          COMMAND "${Python3_EXECUTABLE}"
                  "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_headless_runner.py")
      endif()
    endif()
  endif()
endif()

