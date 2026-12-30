include("${CMAKE_CURRENT_LIST_DIR}/Embed.cmake")
add_library(mcr_core STATIC
  src/lan/discovery.cpp
  src/lan/lockstep.cpp
  src/lan/menu.cpp
  src/lan/protocol.cpp
  src/lan/session.cpp
  src/lan/validation.cpp
  src/app/frontend_navigation.cpp
  src/app/frontend/lan_actions.cpp
  src/app/frontend/driver_actions.cpp
  src/app/frontend/garage_actions.cpp
  src/app/frontend/input.cpp
  src/app/frontend/menu_actions.cpp
  src/app/frontend/multiplayer_actions.cpp
  src/app/frontend/race_actions.cpp
  src/app/frontend/setup_actions.cpp
  src/app/frontend/tour_actions.cpp
  src/app/world_tour/campaign.cpp
  src/app/world_tour/content.cpp
  src/app/frontend/stats_actions.cpp
  src/app/stats_view.cpp
  src/app/frontend_garage.cpp
  src/app/display_settings.cpp
  src/app/driver_stats.cpp
  src/app/enhancements.cpp
  src/app/gamepad.cpp
  src/app/gamepad_navigation.cpp
  src/app/haptics.cpp
  src/app/asset_package.cpp
  src/app/build_info.cpp
  src/app/game_data.cpp
  src/app/installation.cpp
  src/app/startup_signal.cpp
  src/app/frontend_profile.cpp
  src/audio/audio_clip.cpp
  src/audio/audio_mixer.cpp
  src/audio/combat_cues.cpp
  src/audio/race_audio_controls.cpp
  src/audio/race_voice.cpp
  src/core/semver.cpp
  src/core/sha256.cpp
  src/core/version.cpp
  src/platform/file_lock.cpp
  src/platform/files.cpp
  src/platform/process.cpp
  src/simulation/deterministic_math.cpp
  src/formats/asphalt_duell_record_chain.cpp
  src/formats/asphalt_duell_resource139.cpp
  src/formats/asphalt_duell_mesh_payload.cpp
  src/formats/asphalt_duell_course.cpp
  src/app/frontend_scene.cpp
  src/formats/asphalt_duell_frontend_image.cpp
  src/render/shortcut_banner.cpp
  src/render/visual_source.cpp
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
if(WIN32)
  target_sources(mcr_core PRIVATE src/platform/file_reader_windows.cpp)
else()
  target_sources(mcr_core PRIVATE src/platform/file_reader_posix.cpp)
endif()
target_include_directories(mcr_core SYSTEM PRIVATE third_party)
target_include_directories(mcr_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
# Half a gigabyte is hashed per installation; unoptimized that takes minutes.
if(NOT MSVC)
  set_property(SOURCE src/core/sha256.cpp APPEND PROPERTY COMPILE_OPTIONS -O2)
endif()
set(MCR_BUILD_REVISION "" CACHE STRING "Revision appended to the version (package builds)")
# Empty means the project's version, so that a build folder follows a change.
set(MCR_GAME_VERSION "" CACHE STRING "Game release version (SemVer); empty: the project's")
if(NOT MCR_GAME_VERSION)
  set(MCR_GAME_VERSION "${PROJECT_VERSION}")
endif()
set_property(SOURCE src/core/version.cpp APPEND PROPERTY
  COMPILE_DEFINITIONS "MCR_GAME_VERSION=\"${MCR_GAME_VERSION}\"")
if(MCR_BUILD_REVISION)
  set_property(SOURCE src/core/version.cpp APPEND PROPERTY
    COMPILE_DEFINITIONS "MCR_BUILD_REVISION=\"${MCR_BUILD_REVISION}\"")
endif()
target_compile_features(mcr_core PUBLIC cxx_std_20)

add_library(mcr_vehicle_simulation STATIC
  src/simulation/original_physics.cpp
  src/simulation/physics/contact.cpp
  src/simulation/physics/course.cpp
  src/simulation/physics/effects.cpp
  src/simulation/physics/vehicle.cpp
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
  src/simulation/vehicle_fleet.cpp
  src/simulation/fun_drivers.cpp
  src/simulation/versus_results.cpp
  src/simulation/versus_roster.cpp
  src/simulation/championship_restore.cpp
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

# Menu-to-race state and result publication. No window or input backend.
add_library(mcr_race_session STATIC src/app/race_session.cpp src/app/lan_race.cpp src/lan/checkpoint.cpp src/app/championship_session.cpp
  src/app/championship_ending.cpp src/app/world_tour/opponents.cpp src/app/world_tour/save.cpp
  src/app/driver_recorder.cpp src/app/driver_stats_store.cpp src/app/race_stats.cpp src/app/stats_keeper.cpp
  src/app/review_telemetry.cpp
  src/app/shortcut_warning.cpp)
target_link_libraries(mcr_race_session PUBLIC mcr_vehicle_simulation)
target_include_directories(mcr_race_session SYSTEM PRIVATE third_party)
mcr_enable_warnings(mcr_race_session)

# Viewer options are also built headlessly for the menu/CLI comparison.
add_library(mcr_race_options STATIC src/app/race/options.cpp)
target_link_libraries(mcr_race_options PUBLIC mcr_race_session)
mcr_enable_warnings(mcr_race_options)

# Portable software composition of the frontend screens (no SDL or files).
add_library(mcr_frontend_compose STATIC
  src/app/frontend_compose.cpp
  src/app/frontend/controls.cpp
  src/app/frontend/focus.cpp
  src/app/tour_layout.cpp
  src/app/frontend/screens/championship.cpp
  src/app/frontend/screens/garage.cpp
  src/app/frontend/screens/multiplayer.cpp
  src/app/frontend/screens/results.cpp
  src/app/frontend/screens/settings.cpp
  src/app/frontend/screens/modes.cpp
  src/app/frontend/screens/setup.cpp
  src/app/frontend/screens/tour.cpp
  src/app/frontend/screens/stats.cpp
  src/app/frontend/screens/vehicle.cpp
  src/app/frontend/screens/widgets.cpp
)
target_link_libraries(mcr_frontend_compose PUBLIC mcr_vehicle_simulation)

# Read the asset packages of the World Tour and the Experimental League.
add_library(mcr_tour_package STATIC src/app/tour_art.cpp src/app/experimental_league.cpp)
target_include_directories(mcr_tour_package SYSTEM PRIVATE third_party)
target_link_libraries(mcr_tour_package PUBLIC mcr_core)
mcr_enable_warnings(mcr_tour_package)

# Asset packages are released apart from the programs. The programs of a build
# find them in the folder "assets" beside them, like a portable copy.
file(GLOB mcr_asset_manifests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/*/manifest.json")
add_custom_target(mcr_assets ALL)
foreach(manifest IN LISTS mcr_asset_manifests)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
  file(READ "${manifest}" text)
  string(JSON name GET "${text}" name)
  string(JSON version GET "${text}" version)
  get_filename_component(folder "${manifest}" DIRECTORY)
  add_custom_command(TARGET mcr_assets POST_BUILD COMMAND "${CMAKE_COMMAND}" -E copy_directory
    "${folder}" "${CMAKE_BINARY_DIR}/assets/${name}/${version}")
endforeach()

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

# Original art as plain pictures, for the high-definition renderer and for the
# program that prepares enhanced art. No window, graphics API or files.
add_library(mcr_hd_art STATIC
  src/hd/art_catalog.cpp
  src/hd/art_file.cpp
  src/hd/tape.cpp
  src/hd/course_art.cpp
  src/hd/lighting.cpp
  src/hd/jpeg_reader.cpp
  src/hd/jpeg_writer.cpp
)
target_include_directories(mcr_hd_art SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
target_link_libraries(mcr_hd_art PUBLIC mcr_vehicle_render_data)
mcr_enable_warnings(mcr_hd_art)

# Brings the pictures of the next race into memory while a menu is open.
find_package(Threads REQUIRED)
add_library(mcr_race_read_ahead STATIC src/app/race_read_ahead.cpp)
target_link_libraries(mcr_race_read_ahead PUBLIC mcr_race_session mcr_hd_art Threads::Threads)
mcr_enable_warnings(mcr_race_read_ahead)

# Prepares enhanced art with two small networks, on the processor or, in
# mcr_hd_renderer, on the graphics card.
mcr_embed("${CMAKE_BINARY_DIR}/generated/mcr_networks.cpp" mcr::hd::embedded
  surfaces "${CMAKE_CURRENT_SOURCE_DIR}/third_party/real-esrgan/surfaces.net"
  nature "${CMAKE_CURRENT_SOURCE_DIR}/third_party/real-esrgan/nature.net")
add_library(mcr_hd_maker STATIC
  src/hd/network/kernel.cpp
  src/hd/network/network.cpp
  src/hd/maker/art_library.cpp
  src/hd/maker/art_maker.cpp
  src/hd/maker/bc7.cpp
  src/hd/maker/filters.cpp
  "${CMAKE_BINARY_DIR}/generated/mcr_networks.cpp"
)
target_link_libraries(mcr_hd_maker PUBLIC mcr_hd_art Threads::Threads)
# Minutes of arithmetic, so a debug build optimizes it as well.
set_source_files_properties(src/hd/network/kernel.cpp PROPERTIES
  COMPILE_OPTIONS "-O3;-ffp-contract=fast;-Wno-psabi")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  add_library(mcr_hd_kernel_avx2 OBJECT src/hd/network/kernel_avx2.cpp)
  target_compile_options(mcr_hd_kernel_avx2 PRIVATE -O3 -mavx2 -mfma -ffp-contract=fast)
  target_compile_features(mcr_hd_kernel_avx2 PRIVATE cxx_std_20)
  target_sources(mcr_hd_maker PRIVATE $<TARGET_OBJECTS:mcr_hd_kernel_avx2>)
  target_compile_definitions(mcr_hd_maker PRIVATE MCR_NETWORK_AVX2)
endif()
mcr_enable_warnings(mcr_hd_maker)

# Opens everything the game takes from the player's own files. Shared by
# `mini-car-racing --check-data` and the launcher's installer.
add_library(mcr_original_resources STATIC src/app/original_resources.cpp)
target_link_libraries(mcr_original_resources PUBLIC mcr_vehicle_render_data)

mcr_enable_warnings(mcr_core mcr_vehicle_simulation mcr_vehicle_render_data mcr_original_resources)


# The portable session is always available, including to headless checks.
# Only the native endpoint knows about interfaces, socket handles or clocks.
# Linux and Windows share one endpoint over small socket primitives.
# Other targets (for example Android) get the unavailable stub.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_library(mcr_lan_transport STATIC
    src/platform/lan_endpoint.cpp src/platform/lan_posix.cpp)
  set(MCR_LAN_ENDPOINT ON)
elseif(WIN32)
  add_library(mcr_lan_transport STATIC
    src/platform/lan_endpoint.cpp src/platform/lan_winsock.cpp)
  target_link_libraries(mcr_lan_transport PRIVATE ws2_32 iphlpapi)
  set(MCR_LAN_ENDPOINT ON)
else()
  add_library(mcr_lan_transport STATIC src/platform/lan_unavailable.cpp)
  set(MCR_LAN_ENDPOINT OFF)
endif()
target_link_libraries(mcr_lan_transport PUBLIC mcr_core)
mcr_enable_warnings(mcr_lan_transport)
