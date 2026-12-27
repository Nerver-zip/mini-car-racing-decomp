function(mcr_python_test name script)
  add_test(NAME "${name}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/${script}")
endfunction()

add_test(NAME inventory-tool
  COMMAND "${Python3_EXECUTABLE}" -m unittest discover
          -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p "test_inventory.py")
mcr_python_test(fun-smoke-controlled-input test_fun_smoke_controlled_input.py)
mcr_python_test(frontend-run-integrity test_frontend_run_integrity.py)
mcr_python_test(gamepad-compare-unit test_gamepad_compare.py)
mcr_python_test(vehicle-resource-map-verifier test_vehicle_resource_verifier.py)
mcr_python_test(mcr06-visibility-resource-decoder test_mcr06_visibility_decoder.py)
mcr_python_test(mcr03-dat-read-trace test_mcr03_dat_read_trace.py)
mcr_python_test(mcr06-stage-matrix-preservation test_mcr06_stage_matrix_preservation.py)
add_test(NAME datfile-catalog-cli
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/datfile_catalog_cli_test.py"
          "$<TARGET_FILE:mcr_datfile_catalog>")
add_test(NAME docs-validation
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/check_docs.py"
          --root "${CMAKE_CURRENT_SOURCE_DIR}")
# Repository and QA-host tooling that assumes a POSIX host: shebang test
# stubs, '/' in generated paths and in tracked-file lookups. It runs on
# the Linux host (and its CI legs); the Windows build registers the rest.
if(NOT WIN32)
  mcr_python_test(docs-validator-unit test_check_docs.py)
  mcr_python_test(qa-harness-unit test_qa_harness.py)
  mcr_python_test(release-notes test_release_notes.py)
  mcr_python_test(track-review-harness-unit test_track_review_harness.py)
endif()
mcr_python_test(lan-capture-unit test_lan_capture.py)
mcr_python_test(lan-journal-unit test_lan_journal.py)
mcr_python_test(fun-audio-compare-unit test_fun_audio_compare.py)
mcr_python_test(fun-upgrade-runtime-unit test_fun_upgrade_runtime.py)
mcr_python_test(fun-drive-compare-unit test_fun_drive_compare.py)

include(cmake/OracleTests.cmake)

add_test(NAME inventory-audit-unit
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/test_mcr_preservation_audit.py")
if(NOT WIN32)
  add_test(NAME inventory-audit-check
    COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/analysis/scripts/mcr_preservation_audit.py"
            --check)
endif()
add_test(NAME qa-harness-local-integration
  COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qa_harness_integration.py"
          --ctest-skip-77)
set_tests_properties(qa-harness-local-integration
  PROPERTIES SKIP_RETURN_CODE 77)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  mcr_python_test(headless-runner-safety test_headless_runner.py)
endif()
if(NOT WIN32)
  add_test(NAME update-feed
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_update_feed.py"
            "$<TARGET_FILE:mcr_release>")
endif()
if(TARGET mcr_launcher_http)
  add_executable(mcr_launcher_http_probe tests/launcher/http_probe.cpp)
  target_link_libraries(mcr_launcher_http_probe PRIVATE mcr_launcher_http)
  mcr_enable_warnings(mcr_launcher_http_probe)
  add_test(NAME launcher-http
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_launcher_http.py"
            "$<TARGET_FILE:mcr_launcher_http_probe>")
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_test(NAME launcher-window
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_launcher_window.py"
              "$<TARGET_FILE_DIR:mini-car-racing-launcher>")
    set_tests_properties(launcher-window PROPERTIES SKIP_RETURN_CODE 77 RUN_SERIAL ON)
  endif()
endif()
