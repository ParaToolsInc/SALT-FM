# Checks that saltfm treats each file name and flag only as text: a shell
# command in one does not run, and a name `@<file>` does not make Flang
# read arguments from <file>. SRC prints the macro VALUE.
#
# Usage: cmake -DSALTFM=<saltfm> -DFLANG=<flang> -DSRC=<source> -DDIR=<dir>
#          -P check_hostile_args.cmake

foreach(arg SALTFM FLANG SRC DIR)
  if("${${arg}}" STREQUAL "")
    message(FATAL_ERROR "check_hostile_args.cmake needs -D${arg}=<value>")
  endif()
endforeach()

file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")

# Instruments a copy of SRC with name `name` and the flags in ARGN. The
# output must have a timer and the correct syntax.
function(_instrument name)
  configure_file("${SRC}" "${DIR}/${name}" COPYONLY)
  set(out "out-${name}")
  execute_process(COMMAND "${SALTFM}" "--tau_output=${out}" "${name}" -- ${ARGN}
    WORKING_DIRECTORY "${DIR}" RESULT_VARIABLE rc OUTPUT_VARIABLE log ERROR_VARIABLE log
    INPUT_FILE /dev/null)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "exit status ${rc}: saltfm '${name}'\n${log}")
  endif()
  file(READ "${DIR}/${out}" text)
  if(NOT text MATCHES "TAU_PROFILE_START")
    message(FATAL_ERROR "The output for '${name}' has no timer:\n${text}")
  endif()
  execute_process(COMMAND "${FLANG}" -fsyntax-only -DVALUE=1 "./${out}"
    WORKING_DIRECTORY "${DIR}" COMMAND_ERROR_IS_FATAL ANY)
endfunction()

set(_command "\$(touch ran)`touch ran`")
_instrument("a ${_command}' & touch ran.F90" "-DVALUE='${_command}\\\"'"
  "-DUNUSED=\" & touch ran & \"" "-I${_command}")

# Flang stops with an error if it reads this file as arguments
file(WRITE "${DIR}/args" "-not-a-flag\n")
file(WRITE "${DIR}/args.F90" "-not-a-flag\n")
_instrument("@args.F90" -DVALUE=1 -I @args -I@args)

if(EXISTS "${DIR}/ran")
  message(FATAL_ERROR "saltfm ran the command in a file name or a flag")
endif()
