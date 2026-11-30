# Run a QA executable with every home-directory variable pointing at an empty directory and fail if the run created
# anything there. It catches a path that reaches the real user folders by a route the settings, cache and documents
# overrides do not cover, such as one derived from HOME directly.
#
# Usage: cmake -DQA_EXECUTABLE=<exe> -DQA_ARGUMENTS=<arg;arg...> -P check_no_user_writes.cmake

if( NOT QA_EXECUTABLE )
    message( FATAL_ERROR "QA_EXECUTABLE is not set" )
endif()

string( RANDOM LENGTH 12 suffix )
set( probe_home "${CMAKE_CURRENT_BINARY_DIR}/qa_empty_home_${suffix}" )
file( MAKE_DIRECTORY "${probe_home}" )

# What the harness may have set for its own runs must not hide a leak
foreach( name KICAD_CONFIG_HOME KICAD_CACHE_HOME KICAD_DOCUMENTS_HOME KICAD_STOCK_DATA_HOME KICAD_USER_TEMPLATE_DIR
              KICTIUM_CONFIG_HOME KICTIUM_CACHE_HOME KICTIUM_DOCUMENTS_HOME KICTIUM_STOCK_DATA_HOME
              XDG_CONFIG_HOME XDG_CACHE_HOME XDG_DATA_HOME XDG_STATE_HOME )
    unset( ENV{${name}} )
endforeach()

foreach( name HOME USERPROFILE APPDATA LOCALAPPDATA )
    set( ENV{${name}} "${probe_home}" )
endforeach()

execute_process(
    COMMAND "${QA_EXECUTABLE}" ${QA_ARGUMENTS}
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE output
    ERROR_VARIABLE error_output
)

file( GLOB_RECURSE leaked LIST_DIRECTORIES true RELATIVE "${probe_home}" "${probe_home}/*" )
file( REMOVE_RECURSE "${probe_home}" )

if( NOT exit_code EQUAL 0 )
    message( FATAL_ERROR "${QA_EXECUTABLE} exited with ${exit_code}\n${output}\n${error_output}" )
endif()

if( leaked )
    string( REPLACE ";" "\n  " leaked_lines "${leaked}" )
    message( FATAL_ERROR "${QA_EXECUTABLE} created files under an empty home directory:\n  ${leaked_lines}" )
endif()
