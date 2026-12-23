# Exercise CLI dispatch and the full source-owned asset-free registry
# in both CI presets. No optional reference may satisfy this test. The
# suite counts any skip as invalid, and some of its unit tests skip on a
# non-POSIX host, so it runs on the Linux host only (as the QA harness).
if(NOT WIN32)
  add_test(NAME state-oracle-synthetic
    COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/mcr_qa_harness.py"
            oracle-suite --profile synthetic --build "$<TARGET_FILE_DIR:mcr_state_oracle>")
endif()
add_test(NAME state-oracle-local-fun
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/check_fun_damage_replays.py"
          --native-bin "$<TARGET_FILE:mcr_fun_pair_replay>" --oracle)
set_tests_properties(state-oracle-local-fun PROPERTIES SKIP_RETURN_CODE 77)
mcr_python_test(state-oracle-commands-unit test_race_commands.py)
mcr_python_test(state-oracle-suite-unit test_oracle_suite.py)
mcr_python_test(state-oracle-circuit-ledger-unit test_circuit_ledger.py)
add_test(NAME state-oracle-damage-unit
  COMMAND "${CMAKE_COMMAND}" -E env "MCR_QA_DAMAGE=$<TARGET_FILE:mcr_damage_oracle>"
          "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_damage_oracle.py")
mcr_python_test(state-oracle-pool-unit test_pool_oracle.py)
mcr_python_test(state-oracle-fun-motion-unit test_fun_shot_motion.py)
mcr_python_test(state-oracle-keep-unit test_keep_oracle.py)
mcr_python_test(state-oracle-fun-capture-unit test_fun_capture.py)
mcr_python_test(state-oracle-evidence-unit test_oracle_evidence.py)

# Declare each optional comparison with the readiness directories it opens.
# Collect first so one Python invocation can inspect the manifests and give
# us a retention inventory even for tests that cannot run on this checkout.
set(oracle_index "${CMAKE_CURRENT_BINARY_DIR}/oracle-captures.tsv")
file(WRITE "${oracle_index}" "")
function(mcr_capture_test suffix captures)
  set(name "state-oracle-local-${suffix}")
  string(JOIN "\t" inputs ${captures})
  file(APPEND "${oracle_index}" "${name}\t${inputs}\n")
  set_property(DIRECTORY APPEND PROPERTY MCR_CAPTURE_TESTS "${name}")
  set_property(DIRECTORY PROPERTY "MCR_COMMAND_${name}" "${ARGN}")
endfunction()

foreach(scenario IN ITEMS r13-parked r13-moving armor-control r20 r219 r225 r226 r227 r228 e1-layer)
  mcr_capture_test("fun-${scenario}" "${scenario}a"
    "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/fun_cases.py"
    replay "${scenario}" --native "$<TARGET_FILE:mcr_fun_pair_replay>" --local)
endforeach()
foreach(scenario IN ITEMS n1 n1-control moving-ram moving-ram-control
                          n2-p0 n2-p1 n2-both n2-recovery
                          n3-busy n3-persistent n3-retarget n4-armor n4-full
                          e1-trio e1-pair e1-rear e1-jump e1-nitro e1-fragments)
  mcr_capture_test("grid-${scenario}" "${scenario}a"
    "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/fun_cases.py"
    grid "${scenario}" --native "$<TARGET_FILE:mcr_fun_grid>" --local)
endforeach()
foreach(scenario IN ITEMS r225 n1 n1-control n2-recovery n3-busy n3-persistent e1-layer)
  mcr_capture_test("repeat-${scenario}" "${scenario}a;${scenario}b"
    "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/fun_cases.py"
    repeat "${scenario}" --local)
endforeach()

# The max-track scenario reads the DAT directly, without runner evidence.
add_test(NAME state-oracle-local-cpu-versus-max
  COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.versus_max
          --native "$<TARGET_FILE:mcr_versus_tracks>" --local)
set_tests_properties(state-oracle-local-cpu-versus-max PROPERTIES
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)

# Shortcuts, laps and "Wrong Way" against the original's own instructions.
add_test(NAME state-oracle-local-route-rules
  COMMAND "${Python3_EXECUTABLE}" -m analysis.qa_harness.route_oracle
          --native "$<TARGET_FILE:mcr_route_replay>" --cases --courses 0 6 15 34 --local)
set_tests_properties(state-oracle-local-route-rules PROPERTIES
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)

function(mcr_cpu_test scenario captures module)
  mcr_capture_test("cpu-${scenario}" "${captures}"
    "${Python3_EXECUTABLE}" -m "analysis.qa_harness.${module}" ${ARGN} --local)
endfunction()

function(mcr_cpu_pair scenario capture module)
  mcr_cpu_test("${scenario}" "${capture};${capture}-repeat" "${module}" ${ARGN})
endfunction()

set(tracks "$<TARGET_FILE:mcr_versus_tracks>")
mcr_cpu_pair(versus-forward-max versus-forward-max versus_max_capture check --native "${tracks}")
foreach(level IN ITEMS easy medium hard)
  mcr_cpu_pair("championship-launch-${level}" "championship-${level}"
               championship_capture check "${level}" --native "${tracks}")
  foreach(players RANGE 0 4)
    set(ledger "championship-ledger-${players}-${level}")
    mcr_cpu_pair("${ledger}" "${ledger}" championship_ledger check
                 --players "${players}" --difficulty "${level}" --native "${tracks}")
  endforeach()
endforeach()
mcr_cpu_pair(championship-finish championship-easy-finish
             championship_finish check --native "${tracks}")
mcr_cpu_pair(championship-drive championship-easy-drive
             championship_capture check easy --drive --native "${tracks}")
mcr_cpu_pair(championship-shopping championship-easy-league1-shopping
             championship_capture check easy --league 1 --shopping --native "${tracks}")
foreach(seed IN ITEMS 10041 20000)
  set(ledger "championship-ledger-0-easy-seed${seed}")
  mcr_cpu_pair("${ledger}" "${ledger}" championship_ledger check --seed ${seed} --native "${tracks}")
endforeach()
set(ledger championship-ledger-4-easy-events)
mcr_cpu_pair("${ledger}" "${ledger}" championship_ledger check --players 4 --events --native "${tracks}")
foreach(league RANGE 1 7)
  mcr_cpu_pair("championship-restore-${league}" "championship-easy-league${league}"
               championship_capture check easy --league "${league}" --native "${tracks}")
endforeach()

set(replay "$<TARGET_FILE:mcr_versus_replay>")
foreach(case IN ITEMS versus-direction versus-forward)
  mcr_cpu_pair("${case}" "${case}" versus_direction "${case}" --native "${replay}")
endforeach()

function(mcr_cpu_phases prefix capture)
  foreach(phase IN ITEMS repeat offline live)
    set(inputs "${capture}")
    if(phase STREQUAL "repeat")
      list(APPEND inputs "${capture}-repeat")
    endif()
    mcr_cpu_test("${prefix}${phase}" "${inputs}" cpu_comparison
                 --phase "${phase}" ${ARGN} --native "${replay}")
  endforeach()
endfunction()

mcr_cpu_phases("" cpu-lap)
foreach(phase IN ITEMS replay substitution)
  mcr_cpu_test("${phase}" cpu-lap cpu_comparison --phase "${phase}" --native "${replay}")
endforeach()
foreach(level IN ITEMS medium hard)
  mcr_cpu_phases("${level}-" "cpu-lap-${level}-m0" --level "${level}")
endforeach()
mcr_cpu_phases(gear- cpu-gear --scenario gear)
mcr_cpu_phases(course4- cpu-holdout-course4-easy-1cpu-4000ticks --scenario course4)
mcr_cpu_phases(jump- cpu-jump-hard-c9-seed18-4000 --scenario jump)

set(shadow "$<TARGET_FILE:mcr_versus_grid_shadow>")
set(roster "cpu-max-roster-7cpu-course0-easy-400ticks")
foreach(phase IN ITEMS offline live)
  mcr_cpu_test("grid-${phase}" "${roster}" versus_grid --phase "${phase}" --shadow "${shadow}")
endforeach()
mcr_cpu_test(grid-repeat "${roster};${roster}-repeat-c2e5b1-capture15s" versus_grid
             --phase live --shadow "${shadow}" --repeat)
foreach(phase IN ITEMS offline live)
  mcr_cpu_pair("late-grid-${phase}" cpu-grid-hard-c0-seed25743-4000 versus_grid
               --phase "${phase}" --late-seed 25743 --repeat --shadow "${shadow}")
endforeach()
mcr_cpu_pair(grid-defaults cpu-grid-defaults-c0-seed0-4000 versus_grid
             --phase live --late-seed 0 --defaults --repeat --shadow "${shadow}")
mcr_cpu_pair(grid-effects cpu-grid-hard-c0-seed4294967295-4000-effects versus_grid
             --phase live --late-seed 4294967295 --effects --repeat --shadow "${shadow}")
mcr_cpu_pair(rematch versus-rematch-easy-c0 versus_rematch --native "${replay}" --repeat)
mcr_cpu_pair(grid-rematch versus-rematch-hard-c0-seed42-seven
             versus_grid_rematch --native "${shadow}" --repeat)

add_test(NAME state-oracle-unit
  COMMAND "${CMAKE_COMMAND}" -E env "MCR_QA_ORACLE=$<TARGET_FILE:mcr_state_oracle>"
          "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_state_oracle.py")
foreach(scenario IN ITEMS left_turn repeat brake_reverse wall_hit c4_ramp_booster_jump
                          bridge_c10_round_trip_s20 c27_volcanic_ground_s20 lap_c0_finish_full_s20
                          c24_reverse c4_bounce_recovery c3_drift_recovery c21_ice_slide
                          route-c0_start_return repeat-route-c0_start_return
                          route-lap_c0_finish_full route-bridge_c10_round_trip
                          route-c6_checkpoint_skip route-c34_checkpoint_skip
                          route-c15_jump_over_road route-c18_neighbour_lines
                          route-c5_reverse_neighbour route-c30_wrong_way_recovery)
  add_test(NAME state-oracle-local-${scenario}
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_state_oracle.py"
            --local "$<TARGET_FILE:mcr_state_oracle>" "${scenario}")
  set_tests_properties(state-oracle-local-${scenario} PROPERTIES SKIP_RETURN_CODE 77)
endforeach()

function(mcr_versus_test scenario captures)
  mcr_capture_test("${scenario}" "${captures}"
    "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_state_oracle.py"
    --local "$<TARGET_FILE:mcr_state_oracle>" "${scenario}")
endfunction()
mcr_versus_test(commands-versus versus-2)
mcr_versus_test(p1-substitution versus-lap)
mcr_versus_test(computer-lap versus-lap)
mcr_versus_test(repeat-computer-lap "versus-lap;versus-lap-repeat")
mcr_versus_test(n4-keep keep-a)
mcr_versus_test(repeat-n4-keep "keep-a;keep-b")

set(oracle_script "${CMAKE_CURRENT_SOURCE_DIR}/analysis/qa_harness/oracle_evidence.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${oracle_script}")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${oracle_script}" "${oracle_index}"
          --output "${CMAKE_CURRENT_BINARY_DIR}/oracle-evidence.json"
  OUTPUT_VARIABLE omitted OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE "\n" ";" omitted "${omitted}")
list(LENGTH omitted missing_count)
message(STATUS "Omitted ${missing_count} local comparisons with missing evidence (see oracle-evidence.json)")

get_property(capture_tests DIRECTORY PROPERTY MCR_CAPTURE_TESTS)
foreach(name IN LISTS capture_tests)
  if(name IN_LIST omitted)
    continue()
  endif()
  get_property(command DIRECTORY PROPERTY "MCR_COMMAND_${name}")
  add_test(NAME "${name}" COMMAND ${command})
  set_tests_properties("${name}" PROPERTIES SKIP_RETURN_CODE 77)
  if(name MATCHES "^state-oracle-local-cpu-")
    set_tests_properties("${name}" PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
endforeach()
foreach(case IN ITEMS late-grid-offline late-grid-live grid-defaults grid-effects grid-rematch)
  if(TEST "state-oracle-local-cpu-${case}")
    set_tests_properties("state-oracle-local-cpu-${case}" PROPERTIES RUN_SERIAL TRUE)
  endif()
endforeach()
