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

# All CPU comparisons use the same module path and local-media policy.
function(mcr_cpu_test scenario module)
  set(name "state-oracle-local-cpu-${scenario}")
  add_test(NAME "${name}"
    COMMAND "${Python3_EXECUTABLE}" -m "analysis.qa_harness.${module}" ${ARGN} --local)
  set_tests_properties("${name}" PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" SKIP_RETURN_CODE 77)
endfunction()

mcr_cpu_test(versus-max versus_max --native "$<TARGET_FILE:mcr_versus_tracks>")
mcr_cpu_test(versus-forward-max versus_max_capture check --native "$<TARGET_FILE:mcr_versus_tracks>")
foreach(level IN ITEMS easy medium hard)
  mcr_cpu_test("championship-launch-${level}" championship_capture check "${level}"
               --native "$<TARGET_FILE:mcr_versus_tracks>")
  foreach(players RANGE 0 4)
    mcr_cpu_test("championship-ledger-${players}-${level}" championship_ledger check
                 --players "${players}" --difficulty "${level}" --native "$<TARGET_FILE:mcr_versus_tracks>")
  endforeach()
endforeach()
mcr_cpu_test(championship-finish championship_finish check
             --native "$<TARGET_FILE:mcr_versus_tracks>")
mcr_cpu_test(championship-drive championship_capture check easy --drive
             --native "$<TARGET_FILE:mcr_versus_tracks>")
mcr_cpu_test(championship-shopping championship_capture check easy --league 1 --shopping
             --native "$<TARGET_FILE:mcr_versus_tracks>")
foreach(seed IN ITEMS 10041 20000)
  mcr_cpu_test("championship-ledger-0-easy-seed${seed}" championship_ledger check
               --seed ${seed} --native "$<TARGET_FILE:mcr_versus_tracks>")
endforeach()
mcr_cpu_test(championship-ledger-4-easy-events championship_ledger check
             --players 4 --events --native "$<TARGET_FILE:mcr_versus_tracks>")
foreach(league RANGE 1 7)
  mcr_cpu_test("championship-restore-${league}" championship_capture check easy
               --league "${league}" --native "$<TARGET_FILE:mcr_versus_tracks>")
endforeach()
set(replay "$<TARGET_FILE:mcr_versus_replay>")
foreach(case IN ITEMS versus-direction versus-forward)
  mcr_cpu_test("${case}" versus_direction "${case}" --native "${replay}")
endforeach()
set(shadow "$<TARGET_FILE:mcr_versus_grid_shadow>")
foreach(phase IN ITEMS repeat replay substitution offline live)
  mcr_cpu_test("${phase}" cpu_comparison --phase "${phase}" --native "${replay}")
endforeach()
foreach(level IN ITEMS medium hard)
  foreach(phase IN ITEMS repeat offline live)
    mcr_cpu_test("${level}-${phase}" cpu_comparison
      --phase "${phase}" --level "${level}" --native "${replay}")
  endforeach()
endforeach()

foreach(phase IN ITEMS offline live)
  mcr_cpu_test("grid-${phase}" versus_grid --phase "${phase}" --shadow "${shadow}")
endforeach()
mcr_cpu_test(grid-repeat versus_grid --phase live --shadow "${shadow}" --repeat)
foreach(phase IN ITEMS offline live)
  mcr_cpu_test("late-grid-${phase}" versus_grid
    --phase "${phase}" --late-seed 25743 --repeat --shadow "${shadow}")
endforeach()
mcr_cpu_test(grid-defaults versus_grid
  --phase live --late-seed 0 --defaults --repeat --shadow "${shadow}")
mcr_cpu_test(grid-effects versus_grid
  --phase live --late-seed 4294967295 --effects --repeat --shadow "${shadow}")
mcr_cpu_test(rematch versus_rematch --native "${replay}" --repeat)
mcr_cpu_test(grid-rematch versus_grid_rematch --native "${shadow}" --repeat)
set_tests_properties(
  state-oracle-local-cpu-late-grid-offline
  state-oracle-local-cpu-late-grid-live
  state-oracle-local-cpu-grid-defaults
  state-oracle-local-cpu-grid-effects
  state-oracle-local-cpu-grid-rematch
  PROPERTIES RUN_SERIAL TRUE)

foreach(scenario IN ITEMS gear course4 jump)
  foreach(phase IN ITEMS repeat offline live)
    mcr_cpu_test("${scenario}-${phase}" cpu_comparison
      --phase "${phase}" --scenario "${scenario}" --native "${replay}")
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
