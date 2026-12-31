find_package(SDL3 3.2 CONFIG REQUIRED)

# OpenGL entry points are resolved at run time through SDL on every
# platform, so no target links libGL or opengl32 directly.
add_library(mcr_gl_api STATIC src/render/native/gl_api.cpp)
target_include_directories(mcr_gl_api PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/third_party/khronos/include")
target_link_libraries(mcr_gl_api PUBLIC SDL3::SDL3)
target_compile_features(mcr_gl_api PUBLIC cxx_std_20)

add_library(mcr_sdl_gamepads STATIC src/platform/sdl_gamepads.cpp)
if(MCR_ENABLE_GAMEPAD_DIAG)
  target_sources(mcr_sdl_gamepads PRIVATE src/platform/gamepad_diag.cpp)
  target_compile_definitions(mcr_sdl_gamepads PUBLIC MCR_ENABLE_GAMEPAD_DIAG=1)
else()
  target_compile_definitions(mcr_sdl_gamepads PUBLIC MCR_ENABLE_GAMEPAD_DIAG=0)
endif()
target_link_libraries(mcr_sdl_gamepads PUBLIC mcr_core SDL3::SDL3)
mcr_enable_warnings(mcr_sdl_gamepads)

add_library(mcr_sdl_monitors STATIC src/platform/sdl_monitors.cpp)
target_link_libraries(mcr_sdl_monitors PUBLIC mcr_core SDL3::SDL3)
mcr_enable_warnings(mcr_sdl_monitors)

add_library(mcr_native_renderer STATIC
  src/render/native_renderer.cpp
  src/render/native/face_rasterizer.cpp
  src/render/native/gl_context.cpp
  src/render/native/mesh_upload.cpp
  src/render/native/overlays.cpp
  src/render/native/scanline_pass.cpp
)
target_include_directories(mcr_native_renderer
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(mcr_native_renderer
  PUBLIC mcr_vehicle_render_data mcr_gl_api SDL3::SDL3)
target_compile_features(mcr_native_renderer PUBLIC cxx_std_20)

add_executable(mcr_vehicle_viewer src/app/native_vehicle_viewer.cpp)
target_link_libraries(mcr_vehicle_viewer PRIVATE mcr_native_renderer)

# Draws every scene of the Enhanced graphics features at the output size.
add_library(mcr_hd_renderer STATIC
  src/hd/gl/art_store.cpp
  src/hd/gl/gpu_network.cpp
  src/hd/gl/painter.cpp
  src/hd/gl/programs.cpp
  src/hd/gl/stage.cpp
  src/hd/gl/tape_player.cpp
)
target_link_libraries(mcr_hd_renderer PUBLIC mcr_hd_maker mcr_gl_api)
mcr_enable_warnings(mcr_hd_renderer)

add_library(mcr_native_race_app STATIC
  src/app/native_race_viewer.cpp
  src/app/race/audio.cpp
  src/app/race/diagnostics.cpp
  src/app/race/dialogs.cpp
  src/app/race/inspection.cpp
  src/app/race/hd/effect_lights.cpp
  src/app/race/hd/models.cpp
  src/app/race/hd/picture.cpp
  src/app/race/hd/preview.cpp
  src/app/race/hd/world.cpp
  src/app/race/loop.cpp
  src/app/race/random.cpp
  src/app/race/review_capture.cpp
  src/app/race/viewer.cpp

  src/app/race/assets/course.cpp
  src/app/race/assets/dat.cpp
  src/app/race/assets/destruction.cpp
  src/app/race/assets/sprites.cpp
  src/app/race/assets/vehicle.cpp

  src/app/race/callbacks/autopilot.cpp
  src/app/race/callbacks/captures.cpp
  src/app/race/callbacks/finish.cpp
  src/app/race/callbacks/fun.cpp
  src/app/race/callbacks/original.cpp
  src/app/race/callbacks/session.cpp
  src/app/race/callbacks/versus.cpp

  src/app/race/scene/compositor.cpp
  src/app/race/scene/debris.cpp
  src/app/race/scene/drive.cpp
  src/app/race/scene/effects.cpp
  src/app/race/scene/experimental_debris.cpp
  src/app/race/scene/explosion.cpp
  src/app/race/scene/frame.cpp
  src/app/race/scene/hud.cpp
  src/app/race/scene/hud_frame.cpp
  src/app/race/scene/other_cars.cpp
  src/app/race/scene/presentation.cpp
  src/app/race/scene/projectiles.cpp
  src/app/race/scene/projection.cpp

  src/app/drive/effects.cpp
  src/app/drive/events.cpp
  src/app/drive/haptics.cpp
  src/app/drive/fixtures.cpp
  src/app/drive/fun.cpp
  src/app/drive/fun_actions.cpp
  src/app/drive/fun_step.cpp
  src/app/drive/loop.cpp
  src/app/drive/lan.cpp
  src/app/drive/lan_forecast.cpp
  src/app/drive/lan_probe.cpp
  src/app/drive/lan_trace.cpp
  src/app/drive/presentation.cpp
  src/app/drive/replay.cpp
  src/app/drive/script.cpp
  src/app/drive/time_trial.cpp
  src/app/drive/versus.cpp

  src/platform/sdl_audio_backend.cpp
  src/app/native_drive_loop.cpp
  src/app/native_original_drive_loop.cpp)
target_include_directories(mcr_native_race_app PRIVATE src/app)
target_link_libraries(mcr_native_race_app
  PUBLIC mcr_native_renderer mcr_hd_renderer mcr_race_session mcr_race_read_ahead mcr_sdl_gamepads
  PRIVATE mcr_race_options)
target_compile_features(mcr_native_race_app PUBLIC cxx_std_20)

add_executable(mcr_race_viewer src/app/native_race_viewer_entry.cpp)
target_link_libraries(mcr_race_viewer PRIVATE mcr_native_race_app)

if(MCR_BUILD_TESTS)
  add_executable(mcr_sdl_audio_backend_tests tests/audio/sdl_audio_backend_test.cpp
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
  PUBLIC mcr_vehicle_render_data mcr_gl_api SDL3::SDL3)
target_compile_features(mcr_native_track_renderer PUBLIC cxx_std_20)

add_executable(mcr_track_viewer src/app/native_track_viewer.cpp)
target_link_libraries(mcr_track_viewer PRIVATE mcr_native_track_renderer)

mcr_enable_warnings(mcr_native_renderer mcr_native_track_renderer mcr_vehicle_viewer
  mcr_race_viewer mcr_track_viewer mcr_native_race_app)

target_sources(mini-car-racing PRIVATE
  src/app/art_command.cpp
  src/app/native_frontend.cpp
  src/app/frontend/assets.cpp
  src/app/frontend/diagnostics.cpp
  src/app/frontend/hd/menu_picture.cpp
  src/app/frontend/drawing.cpp
  src/app/frontend/events.cpp
  src/app/frontend/network.cpp
  src/app/frontend/network_race.cpp
  src/app/frontend/intro.cpp
  src/app/frontend/ending.cpp
  src/app/frontend/menu.cpp
  src/app/frontend/race.cpp
  src/app/frontend/screen.cpp
  src/app/frontend/tour.cpp
  src/app/native_vehicle_preview.cpp
)
target_link_libraries(mini-car-racing
  PRIVATE mcr_frontend_compose mcr_tour_package mcr_native_race_app mcr_lan_transport
    mcr_sdl_monitors SDL3::SDL3)
add_dependencies(mini-car-racing mcr_assets)
target_include_directories(mini-car-racing SYSTEM PRIVATE third_party)
target_compile_definitions(mini-car-racing PRIVATE MCR_HAS_NATIVE_FRONTEND=1)
# Shows that a league is only a definition: tests/world_tour/extra_league.hpp.
option(MCR_WORLD_TOUR_TEST_LEAGUE "Add a test league to the World Tour (never for players)" OFF)
if(MCR_WORLD_TOUR_TEST_LEAGUE)
  if(MCR_TRUST_ROOT_FILE AND NOT MCR_FIXTURE_TRUST)
    message(FATAL_ERROR "The test league must not get into a release")
  endif()
  target_compile_definitions(mini-car-racing PRIVATE MCR_WORLD_TOUR_TEST_LEAGUE=1)
  target_include_directories(mini-car-racing PRIVATE tests/world_tour)
endif()
add_executable(mcr_frontend_preview_states
  tools/frontend_preview_states.cpp src/app/native_vehicle_preview.cpp)
target_link_libraries(mcr_frontend_preview_states
  PRIVATE mcr_frontend_compose mcr_native_race_app SDL3::SDL3)

if(WIN32)
  # Run from the build tree: put the SDL3 runtime next to the player build.
  add_custom_command(TARGET mini-car-racing POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:SDL3::SDL3>"
            "$<TARGET_FILE_DIR:mini-car-racing>")
endif()
