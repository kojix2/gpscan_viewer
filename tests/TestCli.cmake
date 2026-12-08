# These options must work without initializing any Qt platform plugin.
set(ENV{QT_QPA_PLATFORM} "plugin-does-not-exist")
foreach(option --help --help-all --version)
  execute_process(COMMAND "${VIEWER}" "${option}"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error TIMEOUT 5)
  if(NOT result STREQUAL "0" OR output STREQUAL "")
    message(FATAL_ERROR "${option} failed: ${result}\n${error}")
  endif()
endforeach()

if(NOT DEFINED PLATFORM)
  set(PLATFORM offscreen)
endif()
set(ENV{QT_QPA_PLATFORM} "${PLATFORM}")
execute_process(COMMAND "${VIEWER}" -- --help another.xml
  RESULT_VARIABLE result ERROR_VARIABLE error TIMEOUT 5)
if(NOT result STREQUAL "2" OR NOT error MATCHES "Expected at most one scan file")
  message(FATAL_ERROR "Arguments after -- must be filenames: ${result}\n${error}")
endif()
