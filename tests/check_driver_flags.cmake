# Checks that each compiler flag gets to `flang -fc1` in the form that the
# Flang driver gives it. Each entry of FLAGS is `<flag>|<arguments>|<version>`:
# the -fc1 command must have <arguments>, or, before LLVM <version>, saltfm
# must tell that it removes <flag>.
#
# Usage: cmake -DSALTFM=<saltfm> -DLLVM_VERSION_MAJOR=<version> -DSRC=<source>
#          -DFLAGS=<entries> -P check_driver_flags.cmake

foreach(arg SALTFM LLVM_VERSION_MAJOR SRC FLAGS)
  if("${${arg}}" STREQUAL "")
    message(FATAL_ERROR "check_driver_flags.cmake needs -D${arg}=<value>")
  endif()
endforeach()

set(_given ${FLAGS})
list(TRANSFORM _given REPLACE "\\|.*" "")
execute_process(COMMAND "${SALTFM}" --show "${SRC}" -- ${_given}
  OUTPUT_VARIABLE _out ERROR_VARIABLE _err COMMAND_ERROR_IS_FATAL ANY)
if(NOT _out MATCHES "\ncmd: ([^\n]*)")
  message(FATAL_ERROR "saltfm --show did not print the command:\n${_out}${_err}")
endif()
set(_command "${CMAKE_MATCH_1} ")
foreach(entry IN LISTS FLAGS)
  string(REPLACE "|" ";" _entry "${entry}")
  list(GET _entry 0 _flag)
  list(GET _entry 1 _arguments)
  list(GET _entry 2 _version)
  set(_text "${_command}")
  set(_expected " ${_arguments} ")
  if(LLVM_VERSION_MAJOR LESS _version)
    set(_text "${_err}")
    set(_expected "Removed unknown flag: ${_flag}\n")
  endif()
  string(FIND "${_text}" "${_expected}" _at)
  if(_at EQUAL -1)
    message(SEND_ERROR "${_flag}: expected '${_expected}' in\n${_text}")
  endif()
endforeach()
