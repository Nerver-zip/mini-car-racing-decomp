add_executable(mcr_vehicle_replay src/app/vehicle_replay_cli.cpp)
target_link_libraries(mcr_vehicle_replay PRIVATE mcr_vehicle_simulation)
mcr_enable_warnings(mcr_vehicle_replay)

add_executable(mcr_hazard_planner tools/hazard_planner.cpp)
target_link_libraries(mcr_hazard_planner PRIVATE mcr_vehicle_simulation)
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
