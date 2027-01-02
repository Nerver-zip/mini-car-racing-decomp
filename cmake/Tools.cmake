add_executable(mcr_vehicle_replay src/app/vehicle_replay_cli.cpp)
target_link_libraries(mcr_vehicle_replay PRIVATE mcr_vehicle_simulation)
mcr_enable_warnings(mcr_vehicle_replay)

add_executable(mcr_hazard_planner tools/hazard_planner.cpp)
target_link_libraries(mcr_hazard_planner PRIVATE mcr_vehicle_simulation)
add_executable(mcr_review_replay tools/review_replay.cpp)
target_link_libraries(mcr_review_replay PRIVATE mcr_race_session mcr_vehicle_render_data)
target_include_directories(mcr_review_replay SYSTEM PRIVATE third_party)
mcr_enable_warnings(mcr_review_replay)
# Compares the physics of two builds on the original courses.
add_executable(mcr_physics_digest EXCLUDE_FROM_ALL tools/physics_digest.cpp)
target_link_libraries(mcr_physics_digest PRIVATE mcr_vehicle_simulation)
mcr_enable_warnings(mcr_physics_digest)
add_executable(mcr_datfile_catalog tools/datfile_catalog.cpp)
target_link_libraries(mcr_datfile_catalog PRIVATE mcr_core)
mcr_enable_warnings(mcr_datfile_catalog)

add_executable(mcr_vehicle_mesh_inspect tools/vehicle_mesh_inspect.cpp)
add_library(mcr_vehicle_mesh_obj_export STATIC tools/vehicle_mesh_obj_export.cpp)
target_include_directories(mcr_vehicle_mesh_obj_export
  PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(mcr_vehicle_mesh_obj_export PUBLIC mcr_core)
target_link_libraries(mcr_vehicle_mesh_inspect PRIVATE mcr_vehicle_mesh_obj_export)
mcr_enable_warnings(mcr_vehicle_mesh_inspect mcr_vehicle_mesh_obj_export)

# Renders the Championship Tour scenery. The results are in the repository, so
# a normal build does not need it: cmake --build DIR --target mcr_tour_art
find_package(Threads REQUIRED)
add_executable(mcr_tour_art EXCLUDE_FROM_ALL tools/tour_art/tour_art.cpp)
target_compile_features(mcr_tour_art PRIVATE cxx_std_20)
target_link_libraries(mcr_tour_art PRIVATE Threads::Threads)

# Measures the balance of the World Tour with the owner's own game files. Use a
# Release build: cmake --build DIR --target mcr_world_tour_lab
add_executable(mcr_world_tour_lab EXCLUDE_FROM_ALL tools/world_tour_lab.cpp)
target_link_libraries(mcr_world_tour_lab PRIVATE mcr_race_session Threads::Threads)
mcr_enable_warnings(mcr_world_tour_lab)

# The Track Studio makes the courses of the Experimental League from code alone:
#   cmake --build DIR --target experimental-league
# renders those whose sources have changed and puts the asset package beside
# the game of this build. All of them take a while; see docs/TRACK-STUDIO.md.
set(MCR_TRACK_SAMPLES 12 CACHE STRING "Eye rays for each pixel of the Experimental League's pictures")
set(MCR_TRACK_HD_SAMPLES 16 CACHE STRING "Eye rays for each pixel of their pictures at twice the size")
set(mcr_league_version 1.0.0)
set(mcr_league_hd_version 1.0.0)
file(GLOB mcr_studio_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/track_studio/*.[ch]pp")
file(GLOB mcr_studio_tracks CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/track_studio/tracks/*.cpp")
add_executable(mcr_track_studio EXCLUDE_FROM_ALL ${mcr_studio_sources} ${mcr_studio_tracks})
target_link_libraries(mcr_track_studio PRIVATE mcr_hd_art mcr_vehicle_render_data mcr_vehicle_simulation Threads::Threads)
mcr_enable_warnings(mcr_track_studio)
if(NOT MSVC) # a renderer is of no use without optimization
  target_compile_options(mcr_track_studio PRIVATE -O3 -fno-trapping-math -Wno-missing-field-initializers)
endif()
set(mcr_league_work "${CMAKE_BINARY_DIR}/experimental-league")
set(mcr_league_hd_work "${CMAKE_BINARY_DIR}/experimental-league-hd")
set(mcr_league_files)
set(mcr_league_hd_files)
foreach(source IN LISTS mcr_studio_tracks)
  get_filename_component(stem "${source}" NAME_WE)
  string(REGEX REPLACE "^[0-9]+_" "" id "${stem}")
  string(REGEX MATCH "^[0-9]+" number "${stem}")
  add_custom_command(OUTPUT "${mcr_league_work}/${id}.course" "${mcr_league_work}/${id}.rgb565" "${mcr_league_work}/${id}.json"
    COMMAND mcr_track_studio build ${number} "${mcr_league_work}" ${MCR_TRACK_SAMPLES}
    DEPENDS "${source}" ${mcr_studio_sources}
    COMMENT "Building track ${stem}" VERBATIM)
  list(APPEND mcr_league_files "${mcr_league_work}/${id}.course")
  add_custom_command(OUTPUT "${mcr_league_hd_work}/${id}.art"
    COMMAND mcr_track_studio large ${number} "${mcr_league_work}" "${mcr_league_hd_work}" ${MCR_TRACK_HD_SAMPLES}
    DEPENDS "${mcr_league_work}/${id}.course"
    COMMENT "Drawing track ${stem} in high definition" VERBATIM)
  list(APPEND mcr_league_hd_files "${mcr_league_hd_work}/${id}.art")
endforeach()
set(mcr_league_package "${CMAKE_BINARY_DIR}/assets/experimental-league/${mcr_league_version}")
add_custom_command(OUTPUT "${mcr_league_package}/manifest.json"
  COMMAND mcr_track_studio package "${mcr_league_work}" "${mcr_league_package}" "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
  DEPENDS ${mcr_league_files} COMMENT "Packing the Experimental League" VERBATIM)
add_custom_target(experimental-league DEPENDS "${mcr_league_package}/manifest.json")
# The same tracks at twice the size, for players with enhanced textures. The
# scenes are drawn again, not enlarged. This takes several times longer.
set(mcr_league_hd_package "${CMAKE_BINARY_DIR}/assets/experimental-league-hd/${mcr_league_hd_version}")
add_custom_command(OUTPUT "${mcr_league_hd_package}/manifest.json"
  COMMAND mcr_track_studio package-hd "${mcr_league_hd_work}" "${mcr_league_hd_package}" "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
  DEPENDS ${mcr_league_hd_files} COMMENT "Packing the Experimental League in high definition" VERBATIM)
add_custom_target(experimental-league-hd DEPENDS "${mcr_league_hd_package}/manifest.json" "${mcr_league_package}/manifest.json")
# Drives every track with every car, without a window. Needs the owner's game.
add_custom_target(experimental-league-check
  COMMAND mcr_track_studio check "${CMAKE_CURRENT_SOURCE_DIR}/extracted/asphalt-duell/datfile.dat" "${mcr_league_work}"
  DEPENDS "${mcr_league_package}/manifest.json" USES_TERMINAL VERBATIM)

# Standalone authoring tools. Do not register these circuits in a game catalogue.
add_executable(mcr_classic EXCLUDE_FROM_ALL ${mcr_studio_sources}
  tools/classic/circuits.cpp tools/classic/scenery.cpp tools/classic/night.cpp
  tools/classic/roadside.cpp)
target_include_directories(mcr_classic PRIVATE tools/track_studio)
target_link_libraries(mcr_classic PRIVATE mcr_hd_art mcr_vehicle_render_data mcr_vehicle_simulation Threads::Threads)
mcr_enable_warnings(mcr_classic)
if(NOT MSVC)
  target_compile_options(mcr_classic PRIVATE -O3 -fno-trapping-math -Wno-missing-field-initializers)
endif()

# The glacial and volcanic circuits. Like the classic circuits they are for solo Time
# Trials from a local folder and stay out of every game catalogue.
file(GLOB mcr_elements_sources CONFIGURE_DEPENDS tools/elements/*.cpp tools/elements/glacial/*.cpp
  tools/elements/volcanic/*.cpp)
add_executable(mcr_elements EXCLUDE_FROM_ALL ${mcr_studio_sources} ${mcr_elements_sources}
  tools/classic/roadside.cpp)
target_include_directories(mcr_elements PRIVATE tools/track_studio)
target_link_libraries(mcr_elements PRIVATE mcr_hd_art mcr_vehicle_render_data mcr_vehicle_simulation Threads::Threads)
mcr_enable_warnings(mcr_elements)
if(NOT MSVC)
  target_compile_options(mcr_elements PRIVATE -O3 -fno-trapping-math -Wno-missing-field-initializers)
endif()
set(mcr_trial_dir "${CMAKE_CURRENT_SOURCE_DIR}/out/trials")
# Every pixel gets this many eye rays. Snow and the glow of lava need more than a day course.
set(MCR_ELEMENTS_SAMPLES 16 CACHE STRING "Eye rays for each pixel of the glacial and volcanic circuits")
# One circuit at a time: each one keeps all processors busy and needs a few gigabytes.
set_property(GLOBAL APPEND PROPERTY JOB_POOLS mcr_elements_pool=1)
foreach(collection IN ITEMS glacial volcanic)
  set(mcr_elements_files)
  set(mcr_elements_ids)
  file(GLOB mcr_elements_circuits CONFIGURE_DEPENDS tools/elements/${collection}/*.cpp)
  foreach(source IN LISTS mcr_elements_circuits)
    get_filename_component(stem "${source}" NAME_WE)
    string(REGEX MATCH "^[0-9]+" number "${stem}")
    set(id "${collection}${number}")
    add_custom_command(OUTPUT "${mcr_trial_dir}/${id}.course"
      COMMAND mcr_elements build ${id} "${CMAKE_CURRENT_BINARY_DIR}/elements-stage" ${MCR_ELEMENTS_SAMPLES}
      COMMAND "${CMAKE_COMMAND}" "-DFROM=${CMAKE_CURRENT_BINARY_DIR}/elements-stage" "-DTO=${mcr_trial_dir}"
        -DID=${id} -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/elements/publish.cmake"
      DEPENDS mcr_elements JOB_POOL mcr_elements_pool
      COMMENT "Rendering ${collection} circuit ${number}" VERBATIM)
    list(APPEND mcr_elements_files "${mcr_trial_dir}/${id}.course")
    list(APPEND mcr_elements_ids ${id})
  endforeach()
  add_custom_target(${collection}-trials DEPENDS ${mcr_elements_files})
  # Explicit local check with all eight cars on every route, and the owner's collision meshes.
  add_custom_target(${collection}-trials-check
    COMMAND mcr_elements check "${CMAKE_CURRENT_SOURCE_DIR}/extracted/asphalt-duell/datfile.dat"
      "${mcr_trial_dir}" ${mcr_elements_ids}
    COMMAND "${CMAKE_COMMAND}" "-DTRIAL_DIR=${mcr_trial_dir}" "-DCIRCUITS=${mcr_elements_ids}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/elements/check.cmake"
    DEPENDS ${mcr_elements_files} USES_TERMINAL VERBATIM)
endforeach()
set(mcr_trial_files)
foreach(number RANGE 1 5)
  set(mcr_trial_course "${mcr_trial_dir}/classic0${number}.course")
  add_custom_command(OUTPUT "${mcr_trial_course}"
    COMMAND "${CMAKE_COMMAND}" -E env --unset=MCR_CLASSIC_LIGHTING
      "$<TARGET_FILE:mcr_classic>" build ${number} "${CMAKE_CURRENT_BINARY_DIR}/trial-stage" 12
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${mcr_trial_dir}"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/trial-stage/classic0${number}.course" "${mcr_trial_course}"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/trial-stage/classic0${number}.ppm" "${mcr_trial_dir}/classic0${number}.ppm"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/trial-stage/classic0${number}.json" "${mcr_trial_dir}/classic0${number}.json"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/trial-stage/classic0${number}.rgb565" "${mcr_trial_dir}/classic0${number}.rgb565"
    DEPENDS mcr_classic
    COMMENT "Rendering classic circuit 0${number}" VERBATIM)
  list(APPEND mcr_trial_files "${mcr_trial_course}")
endforeach()
add_custom_target(classic-trials DEPENDS ${mcr_trial_files})

# Night previews share the picker, with their own render target for quick iteration.
set(mcr_night_files)
foreach(id IN ITEMS 06 07 08 09 10)
  set(mcr_night_course "${mcr_trial_dir}/classic${id}.course")
  add_custom_command(OUTPUT "${mcr_night_course}"
    COMMAND mcr_classic build "classic${id}" "${CMAKE_CURRENT_BINARY_DIR}/night-stage" 8
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${mcr_trial_dir}"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/night-stage/classic${id}.course" "${mcr_night_course}"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/night-stage/classic${id}.ppm" "${mcr_trial_dir}/classic${id}.ppm"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/night-stage/classic${id}.json" "${mcr_trial_dir}/classic${id}.json"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/night-stage/classic${id}.rgb565" "${mcr_trial_dir}/classic${id}.rgb565"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/night-stage/classic${id}.lighting.json" "${mcr_trial_dir}/classic${id}.lighting.json"
    COMMAND "${CMAKE_COMMAND}" -E rename
      "${CMAKE_CURRENT_BINARY_DIR}/night-stage/classic${id}.gbuf" "${mcr_trial_dir}/classic${id}.gbuf"
    DEPENDS mcr_classic
    COMMENT "Rendering night circuit ${id}" VERBATIM)
  list(APPEND mcr_night_files "${mcr_night_course}")
endforeach()
add_custom_target(classic-night-trials DEPENDS ${mcr_night_files})


add_executable(mcr_classic_spill_check EXCLUDE_FROM_ALL tools/classic/check_spills.cpp)
target_link_libraries(mcr_classic_spill_check PRIVATE mcr_vehicle_simulation)
mcr_enable_warnings(mcr_classic_spill_check)

# Explicit local check with all eight cars and the owner's collision meshes.
add_custom_target(classic-trials-check
  COMMAND mcr_classic_spill_check "${mcr_trial_dir}"
  COMMAND mcr_classic check "${CMAKE_CURRENT_SOURCE_DIR}/extracted/asphalt-duell/datfile.dat"
    "${mcr_trial_dir}" classic01 classic02 classic03 classic04 classic05
  COMMAND "${CMAKE_COMMAND}" "-DTRIAL_DIR=${mcr_trial_dir}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/classic/check.cmake"
  DEPENDS ${mcr_trial_files} USES_TERMINAL VERBATIM)

# Require continuous contact on every clean lap, including the alternate roads.
add_custom_target(classic-night-trials-check
  COMMAND mcr_classic check "${CMAKE_CURRENT_SOURCE_DIR}/extracted/asphalt-duell/datfile.dat"
    "${mcr_trial_dir}" classic06 classic07 classic08 classic09 classic10
  COMMAND "${CMAKE_COMMAND}" "-DTRIAL_DIR=${mcr_trial_dir}" -DNIGHT=ON -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/classic/check.cmake"
  DEPENDS ${mcr_night_files} USES_TERMINAL VERBATIM)
