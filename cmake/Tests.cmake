# A conventional unit test has one source under tests/, a target named
# mcr_<stem>_tests and a dashed CTest name. Special commands, fixtures
# and historical target names stay explicit below.
function(mcr_unit_test source)
  get_filename_component(stem "${source}" NAME)
  string(REPLACE "_" "-" name "${stem}")
  set(target "mcr_${stem}_tests")
  add_executable(${target} "tests/${source}_test.cpp")
  target_link_libraries(${target} PRIVATE ${ARGN})
  mcr_enable_warnings(${target})
  add_test(NAME "${name}" COMMAND ${target})
endfunction()

mcr_unit_test(core/sha256 mcr_core)
# Logical, internal and output sizes; display options, file and monitors
mcr_unit_test(render/presentation mcr_core)
mcr_unit_test(app/display_settings mcr_core)
mcr_unit_test(app/enhancements mcr_core)
mcr_unit_test(app/haptics mcr_core)
mcr_unit_test(gamepad/gamepad mcr_core)
mcr_unit_test(gamepad/gamepad_navigation mcr_core)
mcr_unit_test(app/gamepad_drive_input mcr_core)
if(MCR_BUILD_VIEWER)
  mcr_unit_test(gamepad/sdl_gamepads mcr_sdl_gamepads)
  set_tests_properties(sdl-gamepads PROPERTIES SKIP_RETURN_CODE 77)
endif()
# Durable files, process locks and the launcher's startup report
mcr_unit_test(platform/files mcr_core)
mcr_unit_test(app/startup_signal mcr_core)
mcr_unit_test(app/asset_package mcr_core)
# Package data discovery and the GDATA font lookup (synthetic executable)
mcr_unit_test(app/game_data mcr_core)
# Non-ASCII narrow file names (the Windows UTF-8 code page manifest)
mcr_unit_test(app/narrow_paths)

# Native multiplayer without sockets or game assets
mcr_unit_test(lan/lan_protocol mcr_core)
mcr_unit_test(lan/lan_directory mcr_core)
if(MCR_LAN_ENDPOINT)
  mcr_unit_test(lan/lan_endpoint mcr_lan_transport)
  add_executable(mcr_lan_peer tests/lan/lan_process.cpp)
  target_link_libraries(mcr_lan_peer PRIVATE mcr_lan_transport mcr_vehicle_simulation)
  mcr_enable_warnings(mcr_lan_peer)
  if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME lan-processes COMMAND "${Python3_EXECUTABLE}"
      -m analysis.qa_harness.lan_processes "$<TARGET_FILE:mcr_lan_peer>")
    set_tests_properties(lan-processes PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" TIMEOUT 90)
  endif()
endif()
mcr_unit_test(lan/lan_session mcr_core)
mcr_unit_test(lan/lan_navigation mcr_frontend_compose)
mcr_unit_test(lan/lan_fun mcr_race_session)
mcr_unit_test(lan/lan_rollback mcr_race_session)
mcr_unit_test(lan/lan_route mcr_race_session)
mcr_unit_test(lan/lan_grid mcr_race_session mcr_frontend_compose)
mcr_unit_test(lan/lan_championship mcr_race_session mcr_frontend_compose)

# Vehicle motion and replay
add_executable(mcr_vehicle_simulation_tests
  tests/simulation/vehicle_simulation_test.cpp)
target_link_libraries(mcr_vehicle_simulation_tests
  PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
mcr_enable_warnings(mcr_vehicle_simulation_tests)
add_test(NAME vehicle-simulation
  COMMAND mcr_vehicle_simulation_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mcr09-drive-coherence.mcrtrace)
add_test(NAME mcr09-drive-replay-fixture
  COMMAND mcr_vehicle_replay
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mcr09-drive-60s.mcrtrace)
add_test(NAME mcr09-drive-coherence-replay-fixture
  COMMAND mcr_vehicle_replay
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/mcr09-drive-coherence.mcrtrace)

mcr_unit_test(simulation/deterministic_math mcr_vehicle_simulation)
# Package builds compare this line between processors, so it keeps all 16 digits.
# A Windows build is a GUI program without a console to read from.
if(NOT WIN32)
  add_test(NAME version-line COMMAND mini-car-racing --version)
  set_tests_properties(version-line PROPERTIES
    PASS_REGULAR_EXPRESSION "arithmetic 038a607b89472361\n")
endif()
mcr_unit_test(simulation/extended mcr_vehicle_simulation)
mcr_unit_test(simulation/flight_attitude mcr_vehicle_simulation)
mcr_unit_test(simulation/route_progress mcr_vehicle_simulation)
add_test(NAME simulation-math-imports
  COMMAND "${CMAKE_COMMAND}" -DNM=${CMAKE_NM}
          -DLIBRARY=$<TARGET_FILE:mcr_vehicle_simulation>
          -P "${CMAKE_SOURCE_DIR}/cmake/CheckSimulationImports.cmake")
mcr_unit_test(simulation/vehicle_attributes mcr_vehicle_simulation)
mcr_unit_test(simulation/enhanced_player_input mcr_race_session mcr_vehicle_render_data)
mcr_unit_test(simulation/original_physics mcr_vehicle_simulation mcr_vehicle_render_data)
mcr_unit_test(simulation/original_upgrade_formula mcr_vehicle_simulation)

# HUD and session rules
mcr_unit_test(formats/course_minimap mcr_core)

add_executable(mcr_system_font_tests tests/formats/system_font_test.cpp)
target_link_libraries(mcr_system_font_tests PRIVATE mcr_core)
mcr_enable_warnings(mcr_system_font_tests)
add_test(NAME system-font COMMAND mcr_system_font_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

add_executable(mcr_hud_sprite_tests tests/formats/hud_sprite_test.cpp)
target_link_libraries(mcr_hud_sprite_tests PRIVATE mcr_core)
mcr_enable_warnings(mcr_hud_sprite_tests)
add_test(NAME hud-sprite COMMAND mcr_hud_sprite_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

add_executable(mcr_texture_bank_tests tests/formats/texture_bank_test.cpp)
target_link_libraries(mcr_texture_bank_tests PRIVATE mcr_core)
mcr_enable_warnings(mcr_texture_bank_tests)
add_test(NAME texture-bank COMMAND mcr_texture_bank_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

mcr_unit_test(render/time_trial_hud mcr_vehicle_render_data)
mcr_unit_test(render/shortcut_banner mcr_core)
mcr_unit_test(render/sample_bounds mcr_vehicle_render_data)
mcr_unit_test(render/sample_grid mcr_vehicle_render_data)
mcr_unit_test(render/destruction_effect mcr_vehicle_render_data)
mcr_unit_test(simulation/time_trial_session mcr_vehicle_simulation)
mcr_unit_test(simulation/course_segment_crossing mcr_vehicle_simulation)
mcr_unit_test(simulation/league_extensions mcr_vehicle_simulation)

# Fun and combat
mcr_unit_test(fun/fun_mode_limit mcr_vehicle_simulation)
mcr_unit_test(fun/fun_objective_candidates mcr_vehicle_simulation)
mcr_unit_test(fun/fun_mode_session mcr_vehicle_simulation)
mcr_unit_test(fun/fun_projectile_owner mcr_vehicle_simulation)
mcr_unit_test(fun/fun_projectile_overpass mcr_vehicle_simulation)
mcr_unit_test(fun/fun_projectile_impact mcr_vehicle_simulation)
mcr_unit_test(fun/fun_destruction_effects mcr_vehicle_simulation)
mcr_unit_test(simulation/original_point_containment mcr_vehicle_simulation)
mcr_unit_test(fun/fun_projectile_expiry mcr_vehicle_simulation)
mcr_unit_test(fun/fun_tracer_line mcr_vehicle_render_data)

# Replays the ignored local Original capture; skips (exit 77) when it is absent.
add_executable(mcr_fun_line_pixels_verify analysis/qa_harness/fun_line_pixels_verify.cpp)
target_link_libraries(mcr_fun_line_pixels_verify PRIVATE mcr_vehicle_render_data)
mcr_enable_warnings(mcr_fun_line_pixels_verify)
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
mcr_enable_warnings(mcr_fun_rear_sprite_verify)
set(mcr_rear_sprite_dat357 "${CMAKE_CURRENT_SOURCE_DIR}/analysis/raw/qa-harness/mcr13-r201-plasma-draw/dat357.bin")
foreach(mcr_rear_run IN ITEMS mcr13-v1-mine-m4-a mcr13-v1-oil-m4-a
     mcr13-v1-glue-m4-a mcr13-v1-emp-m4-a mcr13-v1-cluster-m6-a)
  set(mcr_rear_dir "${CMAKE_CURRENT_SOURCE_DIR}/analysis/raw/qa-harness/${mcr_rear_run}/qa-io")
  add_test(NAME fun-rear-sprite-${mcr_rear_run}
    COMMAND mcr_fun_rear_sprite_verify "${mcr_rear_dir}/fun_rear_sprite_pixels.bin"
            "${mcr_rear_sprite_dat357}" "${mcr_rear_dir}/fun_rear_sprite_visibility.bin")
  set_tests_properties(fun-rear-sprite-${mcr_rear_run} PROPERTIES SKIP_RETURN_CODE 77)
endforeach()

mcr_unit_test(fun/fun_qa_stationary_participant mcr_vehicle_simulation)
mcr_unit_test(fun/combat_scenario mcr_vehicle_simulation)
mcr_unit_test(fun/combat_three_car_disruptor mcr_vehicle_simulation)
mcr_unit_test(fun/combat_emp_latched_special mcr_vehicle_simulation)
mcr_unit_test(audio/combat_cues mcr_vehicle_simulation)
mcr_unit_test(audio/combat_audio_playback mcr_vehicle_simulation)
mcr_unit_test(fun/fun_participant_combat mcr_vehicle_simulation)
mcr_unit_test(fun/fun_vehicle_collision_pass mcr_vehicle_simulation)
mcr_unit_test(simulation/original_object_contact mcr_vehicle_simulation)
mcr_unit_test(fun/fun_flag_world mcr_vehicle_simulation)
mcr_unit_test(simulation/vehicle_collision mcr_vehicle_simulation)
mcr_unit_test(simulation/vehicle_collision_extents mcr_vehicle_simulation)
mcr_unit_test(fun/fun_rear_contact mcr_vehicle_simulation)
mcr_unit_test(fun/fun_damage_effects mcr_vehicle_simulation)
mcr_unit_test(fun/combat_vehicle_collision mcr_vehicle_simulation)
mcr_unit_test(fun/fun_garage_transfer mcr_vehicle_simulation)
mcr_unit_test(fun/fun_session_lifecycle mcr_vehicle_simulation)
mcr_unit_test(fun/fun_rear_pool mcr_vehicle_simulation)
mcr_unit_test(fun/fun_low_health_latch mcr_vehicle_simulation)
mcr_unit_test(fun/fun_nitro_flame_emitter mcr_vehicle_simulation)
mcr_unit_test(fun/fun_mode_score mcr_vehicle_simulation)
mcr_unit_test(fun/fun_flag_rule_order mcr_vehicle_simulation)
mcr_unit_test(fun/fun_course_objects mcr_vehicle_simulation)
mcr_unit_test(fun/fun_object_pass mcr_vehicle_simulation)

# Ghosts and recordings
add_executable(mcr_ghost_track_tests tests/simulation/ghost_track_test.cpp)
target_link_libraries(mcr_ghost_track_tests PRIVATE mcr_vehicle_simulation)
add_test(NAME ghost-track COMMAND mcr_ghost_track_tests)
mcr_unit_test(simulation/original_vehicle_replay mcr_vehicle_simulation)
mcr_unit_test(app/native_drive_loop_diagnostics mcr_vehicle_simulation)

# Frontend and profiles
mcr_unit_test(app/race_session mcr_race_session)
mcr_unit_test(app/race_options mcr_race_options)
mcr_unit_test(stats/stats_model mcr_core)
mcr_unit_test(app/shortcut_warning mcr_race_session)
mcr_unit_test(stats/stats_recorder mcr_race_session)
mcr_unit_test(stats/stats_store mcr_race_session)
mcr_unit_test(stats/stats_race mcr_race_session)
mcr_unit_test(stats/stats_keeper mcr_race_session)
mcr_unit_test(stats/stats_screens mcr_frontend_compose)
target_include_directories(mcr_race_options_tests PRIVATE src/app)
mcr_unit_test(app/frontend_controls mcr_frontend_compose)

add_executable(mcr_core_tests tests/app/version_test.cpp)
target_link_libraries(mcr_core_tests PRIVATE mcr_core)
add_test(NAME core-version COMMAND mcr_core_tests)

# One test suite with two callers. The edge dumper records the actions
# exercised by the assertions without redefining production symbols or main.
add_library(mcr_navigation_checks STATIC
  tests/app/frontend_navigation_test.cpp
  tests/app/navigation/championship.cpp
  tests/app/navigation/drivers.cpp
  tests/app/navigation/menu.cpp
  tests/app/navigation/multiplayer.cpp
  tests/app/navigation/races.cpp
  tests/app/navigation/selection.cpp
)
target_include_directories(mcr_navigation_checks PUBLIC tests/app)
target_link_libraries(mcr_navigation_checks PUBLIC mcr_core)

add_executable(mcr_frontend_navigation_tests tests/app/frontend_navigation_main.cpp)
target_link_libraries(mcr_frontend_navigation_tests PRIVATE mcr_navigation_checks)
add_test(NAME frontend-navigation COMMAND mcr_frontend_navigation_tests)

add_executable(mcr_frontend_edge_dump tools/frontend_edge_dump.cpp)
target_include_directories(mcr_frontend_edge_dump PRIVATE tests/lan)
target_link_libraries(mcr_frontend_edge_dump PRIVATE mcr_frontend_compose mcr_navigation_checks mcr_race_session)
mcr_enable_warnings(mcr_frontend_edge_dump mcr_navigation_checks)
# The script runs the dumper directly, so it needs a host-native build.
if(Python3_Interpreter_FOUND AND NOT CMAKE_CROSSCOMPILING)
  add_test(NAME frontend-transition-coverage
    COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/mcr_frontend_transition_coverage.py"
      --check --dumper "$<TARGET_FILE:mcr_frontend_edge_dump>")
endif()

add_executable(mcr_frontend_garage_tests tests/app/frontend_garage_test.cpp)
target_link_libraries(mcr_frontend_garage_tests PRIVATE mcr_core)
add_test(NAME frontend-garage COMMAND mcr_frontend_garage_tests)

add_executable(mcr_frontend_skin_tests tests/app/frontend_skin_test.cpp)
target_link_libraries(mcr_frontend_skin_tests PRIVATE mcr_core)
add_test(NAME frontend-skin COMMAND mcr_frontend_skin_tests)

add_executable(mcr_frontend_compose_tests tests/app/frontend_compose_test.cpp)
target_link_libraries(mcr_frontend_compose_tests PRIVATE mcr_frontend_compose)
add_test(NAME frontend-compose COMMAND mcr_frontend_compose_tests)

add_executable(mcr_datfile_index_tests tests/formats/datfile_index_test.cpp)
target_link_libraries(mcr_datfile_index_tests PRIVATE mcr_core)
add_test(NAME datfile-index COMMAND mcr_datfile_index_tests)

add_executable(mcr_intro_playback_tests tests/app/intro_playback_test.cpp)
target_link_libraries(mcr_intro_playback_tests PRIVATE mcr_core)
add_test(NAME intro-playback COMMAND mcr_intro_playback_tests)

# Resource formats
add_executable(mcr_msd_tests tests/formats/asphalt_duell_msd_test.cpp)
target_link_libraries(mcr_msd_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-msd COMMAND mcr_msd_tests)

add_executable(mcr_msd_decoder_tests tests/formats/asphalt_duell_msd_decoder_test.cpp)
target_link_libraries(mcr_msd_decoder_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-msd-decoder COMMAND mcr_msd_decoder_tests)

add_executable(mcr_visual_source_tests tests/render/visual_source_test.cpp)
target_link_libraries(mcr_visual_source_tests PRIVATE mcr_core)
mcr_enable_warnings(mcr_visual_source_tests)
add_test(NAME visual-source COMMAND mcr_visual_source_tests)

add_executable(mcr_frontend_image_tests
  tests/formats/asphalt_duell_frontend_image_test.cpp)
target_link_libraries(mcr_frontend_image_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-frontend-image COMMAND mcr_frontend_image_tests)

add_executable(mcr_frontend_profile_tests tests/app/frontend_profile_test.cpp)
target_link_libraries(mcr_frontend_profile_tests PRIVATE mcr_core)
add_test(NAME frontend-profile COMMAND mcr_frontend_profile_tests)
add_executable(mcr_profile_tests tests/formats/asphalt_duell_profile_test.cpp)
target_link_libraries(mcr_profile_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-profile COMMAND mcr_profile_tests)

add_executable(mcr_destruction_mesh_tests
  tests/formats/asphalt_duell_destruction_mesh_test.cpp)
target_link_libraries(mcr_destruction_mesh_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-destruction-mesh
  COMMAND mcr_destruction_mesh_tests)

add_executable(mcr_hd_catalog_tests tests/hd/art_catalog_test.cpp)
target_link_libraries(mcr_hd_catalog_tests PRIVATE mcr_hd_art)
mcr_enable_warnings(mcr_hd_catalog_tests)
add_test(NAME hd-art-catalog COMMAND mcr_hd_catalog_tests)
foreach(case art_file art_maker tape)
  add_executable(mcr_hd_${case}_tests tests/hd/${case}_test.cpp)
  target_link_libraries(mcr_hd_${case}_tests PRIVATE mcr_hd_maker)
  mcr_enable_warnings(mcr_hd_${case}_tests)
  string(REPLACE "_" "-" name "${case}")
  add_test(NAME hd-${name} COMMAND mcr_hd_${case}_tests)
endforeach()
add_executable(mcr_hd_course_asset_tests tests/hd/course_art_asset_test.cpp)
target_link_libraries(mcr_hd_course_asset_tests PRIVATE mcr_hd_art)
mcr_enable_warnings(mcr_hd_course_asset_tests)
add_executable(mcr_bm15_tests tests/formats/asphalt_duell_bm15_test.cpp)
target_link_libraries(mcr_bm15_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-bm15 COMMAND mcr_bm15_tests)

add_executable(mcr_audio_clip_tests tests/audio/audio_clip_test.cpp)
target_link_libraries(mcr_audio_clip_tests PRIVATE mcr_core)
add_test(NAME audio-clip COMMAND mcr_audio_clip_tests)

add_executable(mcr_datfile_catalog_tests tests/formats/datfile_catalog_test.cpp)
target_link_libraries(mcr_datfile_catalog_tests PRIVATE mcr_core)
add_test(NAME datfile-catalog-analysis COMMAND mcr_datfile_catalog_tests)

add_executable(mcr_resource139_tests tests/formats/resource139_test.cpp)
target_link_libraries(mcr_resource139_tests PRIVATE mcr_core)
add_test(NAME resource139-decoder COMMAND mcr_resource139_tests)

add_executable(mcr_mesh_payload_tests tests/formats/mesh_payload_test.cpp)
target_link_libraries(mcr_mesh_payload_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-mesh-payload COMMAND mcr_mesh_payload_tests)

add_executable(mcr_course_payload_tests tests/formats/course_payload_test.cpp)
target_link_libraries(mcr_course_payload_tests
  PRIVATE mcr_vehicle_render_data)
mcr_enable_warnings(mcr_course_payload_tests)
add_test(NAME asphalt-duell-course-payload COMMAND mcr_course_payload_tests)

add_executable(mcr_course_tile_pattern_tests
  tests/formats/course_tile_pattern_test.cpp)
target_link_libraries(mcr_course_tile_pattern_tests PRIVATE mcr_core)
mcr_enable_warnings(mcr_course_tile_pattern_tests)
add_test(NAME asphalt-duell-course-tile-pattern
  COMMAND mcr_course_tile_pattern_tests)

add_executable(mcr_course_tile_renderer_tests
  tests/render/course_tile_renderer_test.cpp)
target_link_libraries(mcr_course_tile_renderer_tests
  PRIVATE mcr_vehicle_render_data)
mcr_enable_warnings(mcr_course_tile_renderer_tests)
add_test(NAME asphalt-duell-course-tile-renderer
  COMMAND mcr_course_tile_renderer_tests)

add_executable(mcr_course_tile_map_renderer_tests
  tests/render/course_tile_map_renderer_test.cpp)
target_link_libraries(mcr_course_tile_map_renderer_tests
  PRIVATE mcr_vehicle_render_data)
mcr_enable_warnings(mcr_course_tile_map_renderer_tests)
add_test(NAME asphalt-duell-course-tile-map-renderer
  COMMAND mcr_course_tile_map_renderer_tests)
set_tests_properties(asphalt-duell-course-tile-map-renderer PROPERTIES SKIP_RETURN_CODE 77)

mcr_unit_test(app/course_viewer_navigation mcr_core)

# Rendering and vehicle data
add_executable(mcr_vehicle_resource_map_tests tests/formats/vehicle_resource_map_test.cpp)
target_link_libraries(mcr_vehicle_resource_map_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-vehicle-resource-map
  COMMAND mcr_vehicle_resource_map_tests)
mcr_unit_test(render/vehicle_mesh_obj_export mcr_vehicle_mesh_obj_export Threads::Threads)
mcr_unit_test(render/vehicle_render_data mcr_vehicle_render_data)

mcr_unit_test(app/review_telemetry mcr_race_session)
target_include_directories(mcr_review_telemetry_tests SYSTEM PRIVATE third_party)

mcr_unit_test(render/scene_state mcr_vehicle_render_data)

if(MCR_BUILD_VIEWER)
  # Use the SDL event queue without a display or GL context. Scripted pauses
  # follow their draws, making the callback order independent of machine speed.
  add_executable(mcr_native_drive_loop_tests tests/app/native_drive_loop_test.cpp)
  target_link_libraries(mcr_native_drive_loop_tests PRIVATE mcr_native_race_app)
  mcr_enable_warnings(mcr_native_drive_loop_tests)
  add_test(NAME native-drive-loop COMMAND "${CMAKE_COMMAND}" -E env
    SDL_VIDEO_DRIVER=dummy --unset=MCR_QA_INPUT_PACED
    "MCR_QA_INPUT_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/drive-idle.txt"
    MCR_QA_RACE_CAPTURE_TICKS=1:0,1:7,2:1
    MCR_QA_RACE_PAUSE_TICKS=1:7,2:1
    MCR_QA_FUN_RNG_SEED=42
    "$<TARGET_FILE:mcr_native_drive_loop_tests>")
  set_tests_properties(native-drive-loop PROPERTIES TIMEOUT 15)

  add_executable(mcr_native_review_loop_tests tests/app/native_review_loop_test.cpp)
  target_link_libraries(mcr_native_review_loop_tests PRIVATE mcr_native_race_app)
  mcr_enable_warnings(mcr_native_review_loop_tests)
  add_test(NAME native-review-loop COMMAND "${CMAKE_COMMAND}" -E env
    SDL_VIDEO_DRIVER=dummy --unset=MCR_QA_INPUT_PACED
    "$<TARGET_FILE:mcr_native_review_loop_tests>")
  set_tests_properties(native-review-loop PROPERTIES TIMEOUT 15)

  # Versus draws the HUD after the per-frame compositor has gone out of scope.
  mcr_unit_test(app/native_race_hud mcr_native_race_app)
  target_include_directories(mcr_native_race_hud_tests PRIVATE src/app)

  # Normals of wreck parts and the place of a car's lamps.
  mcr_unit_test(app/race_models mcr_native_race_app)
  target_include_directories(mcr_race_models_tests PRIVATE src/app)

  # Lights of shots, hits, mines and explosions on night courses.
  mcr_unit_test(app/effect_lights mcr_native_race_app)
  target_include_directories(mcr_effect_lights_tests PRIVATE src/app)

  add_executable(mcr_native_renderer_smoke_tests
    tests/render/native_renderer_smoke_test.cpp)
  target_link_libraries(mcr_native_renderer_smoke_tests
    PRIVATE mcr_native_renderer)
  add_executable(mcr_native_renderer_ghosting_tests
    tests/render/native_renderer_ghosting_test.cpp)
  target_link_libraries(mcr_native_renderer_ghosting_tests
    PRIVATE mcr_native_renderer)
  add_executable(mcr_native_track_renderer_smoke_tests
    tests/render/native_track_renderer_smoke_test.cpp)
  target_link_libraries(mcr_native_track_renderer_smoke_tests
    PRIVATE mcr_native_track_renderer)
  mcr_enable_warnings(mcr_native_track_renderer_smoke_tests)
  add_executable(mcr_hd_gpu_network_tests tests/hd/gpu_network_test.cpp)
  target_link_libraries(mcr_hd_gpu_network_tests PRIVATE mcr_hd_renderer SDL3::SDL3)
  mcr_enable_warnings(mcr_hd_gpu_network_tests)
  add_executable(mcr_hd_tape_player_tests tests/hd/tape_player_test.cpp)
  target_link_libraries(mcr_hd_tape_player_tests PRIVATE mcr_hd_renderer SDL3::SDL3)
  mcr_enable_warnings(mcr_hd_tape_player_tests)
  add_executable(mcr_hd_painter_shade_tests tests/hd/painter_shade_test.cpp)
  target_link_libraries(mcr_hd_painter_shade_tests PRIVATE mcr_hd_renderer SDL3::SDL3)
  mcr_enable_warnings(mcr_hd_painter_shade_tests)
  add_executable(mcr_hd_painter_lighting_tests tests/hd/painter_lighting_test.cpp)
  target_link_libraries(mcr_hd_painter_lighting_tests PRIVATE mcr_hd_renderer SDL3::SDL3)
  mcr_enable_warnings(mcr_hd_painter_lighting_tests)
  find_program(MCR_XVFB_RUN xvfb-run)
  if(MCR_XVFB_RUN)
    function(mcr_xvfb_test name target)
      add_test(NAME "${name}"
        COMMAND "${CMAKE_COMMAND}" -E env
                --unset=WAYLAND_DISPLAY SDL_VIDEODRIVER=x11 SDL_VIDEO_DRIVER=x11
                LIBGL_ALWAYS_SOFTWARE=1
                SDL_OPENGL_FORCE_SRGB_FRAMEBUFFER=skip
                "${MCR_XVFB_RUN}" -a
                -s "-screen 0 800x600x24 +extension GLX +render -noreset"
                "$<TARGET_FILE:${target}>")
      # Two that start together can get the same display, and the first to end
      # takes it from the other.
      set_tests_properties("${name}" PROPERTIES RESOURCE_LOCK virtual-display)
    endfunction()
    mcr_xvfb_test(native-renderer-smoke mcr_native_renderer_smoke_tests)
    mcr_xvfb_test(native-renderer-ghosting mcr_native_renderer_ghosting_tests)
    mcr_xvfb_test(native-track-renderer-texture-smoke mcr_native_track_renderer_smoke_tests)
    mcr_xvfb_test(hd-gpu-network mcr_hd_gpu_network_tests)
    mcr_xvfb_test(hd-tape-player mcr_hd_tape_player_tests)
    mcr_xvfb_test(hd-painter-shade mcr_hd_painter_shade_tests)
    mcr_xvfb_test(hd-painter-lighting mcr_hd_painter_lighting_tests)
  else()
    message(WARNING "xvfb-run not found; native renderer smoke tests will not be registered")
  endif()
endif()

add_executable(mcr_record_chain_tests tests/formats/record_chain_test.cpp)
target_link_libraries(mcr_record_chain_tests PRIVATE mcr_core)
add_test(NAME asphalt-duell-record-chain COMMAND mcr_record_chain_tests)

include(cmake/AssetBinaries.cmake)

# Differential harness and CPU tests
foreach(component IN ITEMS cpu_parameters opponent_course_navigation cpu_driver
                           versus_results versus_roster versus_seed_regression)
  add_executable(mcr_${component}_tests tests/versus/${component}_test.cpp)
  target_link_libraries(mcr_${component}_tests PRIVATE mcr_vehicle_simulation)
  string(REPLACE "_" "-" test_name "${component}")
  add_test(NAME ${test_name} COMMAND mcr_${component}_tests)
endforeach()

add_executable(mcr_course_graph analysis/qa_harness/course_graph_dump.cpp)
target_link_libraries(mcr_course_graph PRIVATE mcr_vehicle_simulation)
add_executable(mcr_route_replay analysis/qa_harness/route_replay.cpp)
target_link_libraries(mcr_route_replay PRIVATE mcr_vehicle_simulation)
add_executable(mcr_fun_grid analysis/qa_harness/fun_grid.cpp)
target_link_libraries(mcr_fun_grid PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
add_executable(mcr_fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp)
target_link_libraries(mcr_fun_pair_replay PRIVATE mcr_vehicle_simulation)
add_executable(mcr_versus_grid_shadow analysis/qa_harness/versus_grid_shadow.cpp)
target_link_libraries(mcr_versus_grid_shadow PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
add_executable(mcr_versus_tracks analysis/qa_harness/versus_tracks.cpp)
target_link_libraries(mcr_versus_tracks PRIVATE mcr_race_session)
add_executable(mcr_moon_race analysis/qa_harness/moon_race.cpp)
target_link_libraries(mcr_moon_race PRIVATE mcr_race_session)
add_executable(mcr_shortcut_drives analysis/qa_harness/shortcut_drives.cpp)
target_link_libraries(mcr_shortcut_drives PRIVATE mcr_race_session)
add_executable(mcr_versus_replay analysis/qa_harness/versus_replay.cpp)
target_link_libraries(mcr_versus_replay PRIVATE mcr_vehicle_simulation mcr_vehicle_render_data)
add_executable(mcr_pool_oracle analysis/qa_harness/pool_oracle.cpp)
target_link_libraries(mcr_pool_oracle PRIVATE mcr_vehicle_simulation)
add_executable(mcr_damage_oracle analysis/qa_harness/damage_oracle.cpp)
target_link_libraries(mcr_damage_oracle PRIVATE mcr_vehicle_simulation)
add_executable(mcr_state_oracle analysis/qa_harness/state_oracle.cpp)
target_link_libraries(mcr_state_oracle PRIVATE mcr_vehicle_simulation)

foreach(case IN ITEMS qualification rewards moon flight progress input session restore shopping ending route viewports pickups)
  add_executable(mcr_championship_${case}_tests tests/championship/${case}_test.cpp)
  target_link_libraries(mcr_championship_${case}_tests PRIVATE mcr_race_session)
  add_test(NAME championship-${case} COMMAND mcr_championship_${case}_tests)
endforeach()
# The Experimental League, with a small package of its own.
mcr_unit_test(hd/lighting mcr_hd_art)
mcr_unit_test(app/experimental_league mcr_race_session mcr_tour_package)
# The parts of the Track Studio that know the course format. No track is built.
mcr_unit_test(tools/track_studio mcr_hd_art mcr_vehicle_render_data mcr_vehicle_simulation Threads::Threads)
foreach(part IN ITEMS check course_file large mesh render tracer track)
  target_sources(mcr_track_studio_tests PRIVATE tools/track_studio/${part}.cpp)
endforeach()
target_include_directories(mcr_track_studio_tests PRIVATE tools/track_studio)

mcr_unit_test(app/race_read_ahead mcr_race_read_ahead)
# World Tour: rules, saves, the way through the menus, and the screens.
foreach(case IN ITEMS rules save flow screens)
  add_executable(mcr_world_tour_${case}_tests tests/world_tour/${case}_test.cpp)
  target_link_libraries(mcr_world_tour_${case}_tests
    PRIVATE mcr_race_read_ahead mcr_race_session mcr_frontend_compose mcr_tour_package)
  mcr_enable_warnings(mcr_world_tour_${case}_tests)
endforeach()
target_include_directories(mcr_world_tour_save_tests SYSTEM PRIVATE third_party)
add_test(NAME world-tour-rules COMMAND mcr_world_tour_rules_tests)
add_test(NAME world-tour-save COMMAND mcr_world_tour_save_tests
  "${CMAKE_CURRENT_SOURCE_DIR}/tests/world_tour/fixtures")
add_test(NAME world-tour-flow COMMAND mcr_world_tour_flow_tests)
add_test(NAME world-tour-screens COMMAND mcr_world_tour_screens_tests
  "${CMAKE_CURRENT_SOURCE_DIR}/assets/championship-tour/manifest.json")

# Launcher: packages, signed metadata and the installation lifecycle, with
# synthetic originals and a real child process in the game's place.
add_executable(mcr_fake_game tests/launcher/fake_game.cpp)
target_link_libraries(mcr_fake_game PRIVATE mcr_core)
mcr_enable_warnings(mcr_fake_game)
foreach(stem IN ITEMS package trust image lifecycle update model artwork menu)
  mcr_unit_test(launcher/launcher_${stem} mcr_launcher_core mcr_miniz)
  set_tests_properties(launcher-${stem} PROPERTIES TIMEOUT 180)
  add_dependencies(mcr_launcher_${stem}_tests mcr_fake_game)
endforeach()
# With the asset packages of this repository, whose manifests must be current.
add_executable(mcr_launcher_assets_tests tests/launcher/launcher_assets_test.cpp)
target_link_libraries(mcr_launcher_assets_tests PRIVATE mcr_launcher_core)
mcr_enable_warnings(mcr_launcher_assets_tests)
add_dependencies(mcr_launcher_assets_tests mcr_fake_game)
add_test(NAME launcher-assets COMMAND mcr_launcher_assets_tests ${mcr_asset_manifests})
set_tests_properties(launcher-assets PROPERTIES TIMEOUT 180)
