file(MAKE_DIRECTORY "${TEST_DIR}")
foreach(macro source-cs137.mac source.mac setup-source-geometry.mac)
  configure_file("${SOURCE_DIR}/macros/${macro}" "${TEST_DIR}/${macro}" COPYONLY)
endforeach()

foreach(macro run-simple.mac run-cs137-water-annulus.mac run-cs137-tissue-annulus.mac
    run-cs137-water-annulus-1e7-events.mac run-cs137-tissue-annulus-1e7-events.mac
    vis-simple.mac init_vis.mac)
  file(READ "${SOURCE_DIR}/macros/${macro}" content)
  if(macro MATCHES "-1e7-events\\.mac$")
    if(NOT content MATCHES "/run/beamOn 10000000[\r\n]")
      message(FATAL_ERROR "${macro}: expected 10 million events")
    endif()
    string(REPLACE "/run/beamOn 10000000\n" "/run/beamOn 100\n" content "${content}")
  endif()
  # Exercise the visualization macros' source setup without requiring a display.
  string(REPLACE "/vis/open OGL\n" "" content "${content}")
  string(REPLACE "/control/execute vis.mac\n" "" content "${content}")
  string(REPLACE "/run/beamOn 5\n" "/run/beamOn 100\n" content "${content}")
  string(REPLACE "/run/beamOn 10\n" "/run/beamOn 100\n" content "${content}")
  if(macro STREQUAL "init_vis.mac")
    string(APPEND content "\n/run/beamOn 100\n")
  endif()
  file(WRITE "${TEST_DIR}/run-test.mac"
    "/random/setSeeds 12345 67890\n/gps/verbose 2\n${content}")

  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=Serial "LAB_OUTPUT_DIR=${TEST_DIR}/output"
            "${APP}" -b "${TEST_DIR}/run-test.mac"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "${macro} failed (${result}):\n${output}\n${error}")
  endif()
  string(REGEX MATCH "Output path: ([^\r\n]+)" path_line "${output}")
  set(output_file "${CMAKE_MATCH_1}")
  string(FIND "${output_file}" "${TEST_DIR}/output/" prefix)
  list(FIND previous_outputs "${output_file}" duplicate)
  if(NOT path_line OR NOT EXISTS "${output_file}" OR NOT prefix EQUAL 0
      OR NOT duplicate EQUAL -1)
    message(FATAL_ERROR "${macro}: output is missing or not unique under the configured output root")
  endif()
  list(APPEND previous_outputs "${output_file}")
  if(NOT output MATCHES "Run complete:.*source=cs137.*decay=on")
    message(FATAL_ERROR "${macro}: expected Cs-137 metadata and radioactive decay enabled")
  endif()
  if(macro MATCHES "^run-cs137-tissue-annulus" AND NOT output MATCHES "material=G4_TISSUE_SOFT_ICRP")
    message(FATAL_ERROR "${macro}: expected ICRP soft-tissue material")
  endif()
  if((macro STREQUAL "run-simple.mac" OR macro MATCHES "^run-cs137-water-annulus")
      AND NOT output MATCHES "file=sourceLab-.*\.root.*material=G4_WATER.*geometry=water-annulus")
    message(FATAL_ERROR "${macro}: expected water output and metadata")
  endif()

  set(expected 100)
  string(REGEX MATCHALL "Particle name: Cs137[\r\n ]+Energy: 0[\r\n ]+Position: \\([-0-9.eE+]+,[-0-9.eE+]+,[-0-9.eE+]+\\)" primaries "${output}")
  list(LENGTH primaries count)
  if(NOT count EQUAL expected)
    message(FATAL_ERROR "${macro}: expected ${expected} Cs-137 ions at rest; found ${count}")
  endif()

  set(x_low 0)
  set(x_high 0)
  set(y_low 0)
  set(y_high 0)
  set(z_low 0)
  set(z_high 0)
  foreach(primary IN LISTS primaries)
    string(REGEX REPLACE ".*Position: \\(([^,]+),([^,]+),([^\\)]+)\\)$" "\\1" x "${primary}")
    string(REGEX REPLACE ".*Position: \\(([^,]+),([^,]+),([^\\)]+)\\)$" "\\2" y "${primary}")
    string(REGEX REPLACE ".*Position: \\(([^,]+),([^,]+),([^\\)]+)\\)$" "\\3" z "${primary}")
    if(x LESS -2.376 OR x GREATER 2.376 OR y LESS -2.376 OR y GREATER 2.376
        OR z LESS -25.001 OR z GREATER 25.001)
      message(FATAL_ERROR "${macro}: primary position outside the cylinder's bounding box: ${primary}")
    endif()
    foreach(axis x y)
      if(${axis} LESS -1.5)
        math(EXPR ${axis}_low "${${axis}_low} + 1")
      endif()
      if(${axis} GREATER 1.5)
        math(EXPR ${axis}_high "${${axis}_high} + 1")
      endif()
    endforeach()
    if(z LESS -20)
      math(EXPR z_low "${z_low} + 1")
    endif()
    if(z GREATER 20)
      math(EXPR z_high "${z_high} + 1")
    endif()
  endforeach()
  if(x_low LESS 3 OR x_high LESS 3 OR y_low LESS 3 OR y_high LESS 3
      OR z_low LESS 3 OR z_high LESS 3)
    message(FATAL_ERROR "${macro}: primary positions do not span the source volume")
  endif()
endforeach()

file(WRITE "${TEST_DIR}/custom-source.mac"
  "/control/macroPath .:macros:../macros\n"
  "/random/setSeeds 12345 67890\n"
  "/sourceLab/geometry/worldSize 20 cm\n"
  "/sourceLab/geometry/phantomHeight 8 cm\n"
  "/sourceLab/geometry/sourceRadius 5 mm\n"
  "/sourceLab/geometry/sourceShellThickness 2 mm\n"
  "/run/initialize\n/control/execute source-cs137.mac\n/gps/verbose 2\n/run/beamOn 50\n")
set(source_modes Serial)
if(MT_ENABLED)
  list(APPEND source_modes MT)
endif()
foreach(mode IN LISTS source_modes)
  set(thread_args)
  if(mode STREQUAL "MT")
    set(thread_args -t 2)
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "G4RUN_MANAGER_TYPE=${mode}" "LAB_OUTPUT_DIR=${TEST_DIR}/output"
            "${APP}" ${thread_args} -b "${TEST_DIR}/custom-source.mac"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "${mode}: custom source run failed (${result}):\n${output}\n${error}")
  endif()
  string(REGEX MATCHALL "Position: \\([-0-9.eE+]+,[-0-9.eE+]+,[-0-9.eE+]+\\)" primaries "${output}")
  list(LENGTH primaries count)
  if(NOT count EQUAL 50)
    message(FATAL_ERROR "${mode}: expected 50 primaries in the custom source, found ${count}:\n${output}")
  endif()
  set(radial_span 0)
  set(axial_span 0)
  foreach(primary IN LISTS primaries)
    string(REGEX REPLACE ".*Position: \\(([^,]+),([^,]+),([^\\)]+)\\)$" "\\1" x "${primary}")
    string(REGEX REPLACE ".*Position: \\(([^,]+),([^,]+),([^\\)]+)\\)$" "\\2" y "${primary}")
    string(REGEX REPLACE ".*Position: \\(([^,]+),([^,]+),([^\\)]+)\\)$" "\\3" z "${primary}")
    if(x LESS -5.001 OR x GREATER 5.001 OR y LESS -5.001 OR y GREATER 5.001
        OR z LESS -40.001 OR z GREATER 40.001)
      message(FATAL_ERROR "${mode}: primary outside custom source bounds: ${primary}")
    endif()
    if(x LESS -2.5 OR x GREATER 2.5 OR y LESS -2.5 OR y GREATER 2.5)
      math(EXPR radial_span "${radial_span} + 1")
    endif()
    if(z LESS -25 OR z GREATER 25)
      math(EXPR axial_span "${axial_span} + 1")
    endif()
  endforeach()
  if(radial_span LESS 3 OR axial_span LESS 3)
    message(FATAL_ERROR "${mode}: primary positions do not span the custom cylinder")
  endif()
endforeach()

foreach(command IN ITEMS
    "/gps/pos/type Point"
    "/gps/pos/radius 1 mm"
    "/gps/pos/halfz 1 cm"
    "/gps/pos/centre 1 0 0 mm"
    "/gps/pos/rot1 0 0 1"
    "/gps/source/add 1")
  file(WRITE "${TEST_DIR}/invalid-gps.mac"
    "/run/initialize\n${command}\n/run/beamOn 1\n")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=Serial "LAB_OUTPUT_DIR=${TEST_DIR}/output"
            "${APP}" -b "${TEST_DIR}/invalid-gps.mac"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(result STREQUAL "0" OR NOT "${output}${error}" MATCHES "must use the centered, unconfined source cylinder")
    message(FATAL_ERROR "Conflicting GPS command '${command}' was not rejected:\n${output}\n${error}")
  endif()
endforeach()
if(MT_ENABLED)
  file(WRITE "${TEST_DIR}/invalid-gps-mt.mac"
    "/run/initialize\n/gps/pos/radius 1 mm\n/run/beamOn 1\n")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=MT "LAB_OUTPUT_DIR=${TEST_DIR}/output"
            "${APP}" -t 2 -b "${TEST_DIR}/invalid-gps-mt.mac"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(result STREQUAL "0" OR NOT "${output}${error}" MATCHES "must use the centered, unconfined source cylinder")
    message(FATAL_ERROR "MT GPS mismatch was not rejected:\n${output}\n${error}")
  endif()
endif()

foreach(setup IN ITEMS
    "/gps/pos/radius 1 mm\n/sourceLab/geometry/sourceRadius 5 mm\n/run/initialize"
    "/sourceLab/geometry/sourceRadius 5 mm\n/gps/pos/radius 1 mm\n/run/initialize"
    "/run/initialize\n/gps/pos/radius 1 mm\n/run/reinitializeGeometry true\n/run/initialize")
  file(WRITE "${TEST_DIR}/invalid-gps-order.mac" "${setup}\n/run/beamOn 1\n")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=Serial "LAB_OUTPUT_DIR=${TEST_DIR}/output"
            "${APP}" -b "${TEST_DIR}/invalid-gps-order.mac"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(result STREQUAL "0" OR NOT "${output}${error}" MATCHES "must use the centered, unconfined source cylinder")
    message(FATAL_ERROR "Conflicting GPS position was not rejected for setup:\n${setup}\n${output}\n${error}")
  endif()
endforeach()

file(WRITE "${TEST_DIR}/multiple-sources.mac"
  "/sourceLab/geometry/sourceRadius 5 mm\n/run/initialize\n"
  "/gps/particle gamma\n/gps/energy 1 MeV\n/gps/source/add 1\n"
  "/gps/particle gamma\n/gps/energy 1 MeV\n/gps/pos/type Volume\n"
  "/gps/pos/shape Cylinder\n/gps/pos/radius 5 mm\n/gps/pos/halfz 2.5 cm\n"
  "/gps/source/set 0\n/run/beamOn 2\n")
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=Serial "LAB_OUTPUT_DIR=${TEST_DIR}/output"
          "${APP}" -b "${TEST_DIR}/multiple-sources.mac"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "Matching GPS sources were rejected:\n${output}\n${error}")
endif()

file(WRITE "${TEST_DIR}/invalid-world.mac"
  "/sourceLab/geometry/worldSize 10 cm\n/sourceLab/geometry/sourceRadius 10 mm\n"
  "/sourceLab/geometry/sourceShellThickness 20 mm\n/run/initialize\n")
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=Serial "LAB_OUTPUT_DIR=${TEST_DIR}/output"
          "${APP}" -b "${TEST_DIR}/invalid-world.mac"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result STREQUAL "0" OR NOT "${output}${error}" MATCHES "Phantom must fit inside the world")
  message(FATAL_ERROR "Oversized phantom was not rejected:\n${output}\n${error}")
endif()

foreach(command IN ITEMS
    "/sourceLab/geometry/worldSize 20 cm"
    "/sourceLab/geometry/phantomHeight 4 cm"
    "/sourceLab/geometry/sourceRadius 3 mm"
    "/sourceLab/geometry/sourceShellThickness 2 mm")
  file(WRITE "${TEST_DIR}/late-geometry.mac"
    "/run/initialize\n${command}\n")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=Serial "LAB_OUTPUT_DIR=${TEST_DIR}/output"
            "${APP}" -b "${TEST_DIR}/late-geometry.mac"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(result STREQUAL "0")
    message(FATAL_ERROR "Geometry change after initialization was accepted: ${command}\n${output}\n${error}")
  endif()
endforeach()

file(WRITE "${TEST_DIR}/late-material.mac"
  "/run/initialize\n/sourceLab/geometry/phantomMaterial G4_TISSUE_SOFT_ICRP\n")
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=Serial "LAB_OUTPUT_DIR=${TEST_DIR}/output"
          "${APP}" -b "${TEST_DIR}/late-material.mac"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(result STREQUAL "0" OR NOT "${output}${error}" MATCHES "phantomMaterial")
  message(FATAL_ERROR "Material changes after initialization must be rejected:\n${output}\n${error}")
endif()

file(WRITE "${TEST_DIR}/multiple-runs.mac"
  "/run/initialize\n/gps/particle gamma\n/gps/energy 1 MeV\n/run/beamOn 2\n/run/beamOn 2\n")
set(modes Serial)
if(MT_ENABLED)
  list(APPEND modes MT)
endif()
foreach(mode IN LISTS modes)
  set(thread_args)
  if(mode STREQUAL "MT")
    set(thread_args -t 2)
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "G4RUN_MANAGER_TYPE=${mode}" "LAB_OUTPUT_DIR=${TEST_DIR}/output"
            "${APP}" ${thread_args} -b "${TEST_DIR}/multiple-runs.mac"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
  string(REGEX MATCHALL "Output path: [^\r\n]+" paths "${output}")
  list(LENGTH paths path_count)
  list(REMOVE_DUPLICATES paths)
  list(LENGTH paths unique_path_count)
  if(NOT result STREQUAL "0" OR NOT path_count EQUAL 2 OR NOT unique_path_count EQUAL 2)
    message(FATAL_ERROR "${mode}: repeated runs did not create distinct output files:\n${output}\n${error}")
  endif()
  foreach(path IN LISTS paths)
    string(REPLACE "Output path: " "" path "${path}")
    if(NOT EXISTS "${path}")
      message(FATAL_ERROR "${mode}: repeated run output is missing: ${path}")
    endif()
  endforeach()
endforeach()

execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env G4RUN_MANAGER_TYPE=Serial "LAB_OUTPUT_DIR=${TEST_DIR}/output"
          "${APP}" -r off -b "${TEST_DIR}/run-test.mac"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result STREQUAL "0" OR NOT output MATCHES "Run complete:.*source=cs137.*decay=off")
  message(FATAL_ERROR "Explicit -r off failed (${result}):\n${output}\n${error}")
endif()
