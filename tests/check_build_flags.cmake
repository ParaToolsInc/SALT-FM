# Checks that saltfm, with the compiler flags FLAGS, instruments a copy of SRC
# in DIR, does not change the copy, and writes only its output and .saltmod
# files. Flang -fsyntax-only with SYNTAX_FLAGS must accept the output. Each
# text in LOG must be in the messages of saltfm. Without FALLBACK, the Flang
# driver must translate the flags.
#
# Usage: cmake -DSALTFM=<saltfm> -DFLANG=<flang> -DSRC=<source> -DDIR=<dir>
#          -DFLAGS=<flags> [-DSYNTAX_FLAGS=<flags>] [-DLOG=<texts>]
#          [-DFALLBACK=ON] -P check_build_flags.cmake

foreach(arg SALTFM FLANG SRC DIR FLAGS)
  if("${${arg}}" STREQUAL "")
    message(FATAL_ERROR "check_build_flags.cmake needs -D${arg}=<value>")
  endif()
endforeach()

file(REMOVE_RECURSE "${DIR}")
file(COPY "${SRC}" DESTINATION "${DIR}")
cmake_path(GET SRC FILENAME _source)
execute_process(COMMAND "${SALTFM}" --tau_output=out.F90 "${_source}" -- ${FLAGS}
  WORKING_DIRECTORY "${DIR}" RESULT_VARIABLE _rc OUTPUT_VARIABLE _log ERROR_VARIABLE _log)
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "exit status ${_rc}: saltfm ${_source} -- ${FLAGS}\n${_log}")
endif()
file(SHA256 "${SRC}" _original)
file(SHA256 "${DIR}/${_source}" _copy)
if(NOT _copy STREQUAL _original)
  message(FATAL_ERROR "saltfm changed the source ${_source}\n${_log}")
endif()
file(GLOB _found RELATIVE "${DIR}" "${DIR}/*")
list(FILTER _found EXCLUDE REGEX "[.]saltmod$")
list(REMOVE_ITEM _found "${_source}")
if(NOT _found STREQUAL "out.F90")
  message(FATAL_ERROR "Expected only out.F90, but found: ${_found}\n${_log}")
endif()
file(READ "${DIR}/out.F90" _text)
if(NOT _text MATCHES "TAU_PROFILE_START")
  message(FATAL_ERROR "The output has no timer:\n${_text}")
endif()
if(NOT FALLBACK)
  string(FIND "${_log}" "cannot translate" _at)
  if(NOT _at EQUAL -1)
    message(FATAL_ERROR "The driver did not translate the flags:\n${_log}")
  endif()
endif()
foreach(expected IN LISTS LOG)
  string(FIND "${_log}" "${expected}" _at)
  if(_at EQUAL -1)
    message(FATAL_ERROR "Expected '${expected}' in the messages:\n${_log}")
  endif()
endforeach()
execute_process(COMMAND "${FLANG}" -fsyntax-only ${SYNTAX_FLAGS} out.F90
  WORKING_DIRECTORY "${DIR}" COMMAND_ERROR_IS_FATAL ANY)
