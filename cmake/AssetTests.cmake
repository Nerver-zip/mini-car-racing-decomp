set(MCR_DAT_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/extracted/asphalt-duell/datfile.dat"
  CACHE FILEPATH "Optional canonical Asphalt Duell DAT used by local asset tests")
set(MCR_EXE_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/original/asphalt-duell/AsphaltDuell.exe"
  CACHE FILEPATH "Optional hash-pinned Asphalt Duell executable used for embedded wheel material")
set(MCR_ISO_ASSET "${CMAKE_CURRENT_SOURCE_DIR}/original/asphalt-duell/Asphalt Duell.iso"
  CACHE FILEPATH "Optional image of the canonical Asphalt Duell disc, only read")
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
mcr_add_dat_test(hd-art-catalog-local-asset mcr_hd_catalog_tests)
mcr_add_dat_test(hd-course-art-local-asset mcr_hd_course_asset_tests)
mcr_add_dat_test(record-chain-local-asset mcr_record_chain_asset_tests)
mcr_add_dat_test(shortcut-banner-local-asset mcr_shortcut_banner_tests)
# Every cut between two lines on every course, for the shortcut warning.
add_executable(mcr_shortcut_courses_asset_tests tests/app/shortcut_courses_asset_test.cpp)
target_link_libraries(mcr_shortcut_courses_asset_tests PRIVATE mcr_race_session)
mcr_enable_warnings(mcr_shortcut_courses_asset_tests)
mcr_add_dat_test(shortcut-courses-local-asset mcr_shortcut_courses_asset_tests)
# And the drives that the original recorded.
add_executable(mcr_shortcut_recordings_asset_tests tests/app/shortcut_recordings_asset_test.cpp)
target_link_libraries(mcr_shortcut_recordings_asset_tests PRIVATE mcr_race_session)
target_compile_definitions(mcr_shortcut_recordings_asset_tests PRIVATE
  MCR_SCENARIOS="${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/scenarios")
mcr_enable_warnings(mcr_shortcut_recordings_asset_tests)
mcr_add_dat_test(shortcut-recordings-local-asset mcr_shortcut_recordings_asset_tests)
if(MCR_BUILD_VIEWER)
  add_executable(mcr_car_lamps_asset_tests tests/app/car_lamps_asset_test.cpp)
  target_include_directories(mcr_car_lamps_asset_tests PRIVATE src/app)
  target_link_libraries(mcr_car_lamps_asset_tests PRIVATE mcr_native_race_app)
  mcr_enable_warnings(mcr_car_lamps_asset_tests)
  mcr_add_dat_test(car-lamps-local-asset mcr_car_lamps_asset_tests)
endif()
add_executable(mcr_combat_audio_asset_tests tests/audio/combat_audio_asset_test.cpp)
target_link_libraries(mcr_combat_audio_asset_tests PRIVATE mcr_core)
mcr_enable_warnings(mcr_combat_audio_asset_tests)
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
# The launcher's import from the owner's disc image, against the canonical hashes.
add_executable(mcr_launcher_image_asset_tests tests/launcher/launcher_image_asset_test.cpp)
target_link_libraries(mcr_launcher_image_asset_tests PRIVATE mcr_launcher_core)
mcr_enable_warnings(mcr_launcher_image_asset_tests)
add_test(NAME launcher-image-local-iso
  COMMAND "$<TARGET_FILE:mcr_launcher_image_asset_tests>" "${MCR_ISO_ASSET}")
set_tests_properties(launcher-image-local-iso PROPERTIES TIMEOUT 300)
set_tests_properties(native-race-projection-local-capture launcher-image-local-iso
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
    PROPERTIES SKIP_RETURN_CODE 77 RESOURCE_LOCK virtual-display)
  # MCR-17: the Missile fixture at Car Graphics 0, 1 and 2 must draw the
  # projectile mesh and its shadow at every evidence tick, never the marker.
  add_test(NAME fun-projectile-mesh-car-graphics-local
    COMMAND "${CMAKE_COMMAND}" -E env
            --unset=DISPLAY --unset=WAYLAND_DISPLAY --unset=XAUTHORITY
            --unset=SDL_VIDEODRIVER --unset=SDL_VIDEO_DRIVER
            "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/fun_projectile_grid_check.py"
            --exe "$<TARGET_FILE:mini-car-racing>"
            --dat "${MCR_DAT_ASSET}"
            --xvfb-run "${MCR_XVFB_RUN}")
  set_tests_properties(fun-projectile-mesh-car-graphics-local
    PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 1200 RUN_SERIAL TRUE)
endif()
