# Install the build in BUILD to a fresh PREFIX, and check the MPICH
# files of the install (#92). The MPICH files are mpif.h and the MPI
# module files that Flang reads when SALT-FM instruments a Fortran
# source that uses MPI. The install must have them. It must not have a
# file that can change a build with another MPI: a .mod file, mpi.h, or
# an MPI library. Then add a stale module file to the MPICH files, and
# install again to PREFIX. The second install must remove the stale
# file and pass the same checks. The installed saltfm must then
# instrument SRC, a source that uses the `mpi` module.
#
# Usage: cmake -DBUILD=<dir> -DPREFIX=<dir> -DSRC=<source>
#          -P check_mpi_install.cmake

foreach(arg BUILD PREFIX SRC)
  if("${${arg}}" STREQUAL "")
    message(FATAL_ERROR "check_mpi_install.cmake needs -D${arg}=<value>")
  endif()
endforeach()

set(_mpich "${PREFIX}/include/salt/mpi/mpich")
set(_stale "${_mpich}/modules/stale.saltmod")
file(REMOVE_RECURSE "${PREFIX}")
foreach(run first second)
  execute_process(COMMAND ${CMAKE_COMMAND} --install "${BUILD}" --prefix "${PREFIX}"
    OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
  if(EXISTS "${_stale}")
    message(FATAL_ERROR "The second install did not remove ${_stale}")
  endif()
  foreach(file include/mpif.h modules/mpi.saltmod COPYRIGHT)
    if(NOT EXISTS "${_mpich}/${file}")
      message(FATAL_ERROR "The ${run} install has no ${_mpich}/${file}")
    endif()
  endforeach()
  file(GLOB_RECURSE _found "${PREFIX}/*.mod" "${PREFIX}/*/mpi.h" "${PREFIX}/*/libmpi*"
    "${PREFIX}/*/libpmpi*" "${PREFIX}/*/libmpifort*" "${PREFIX}/*/libfmpich*")
  if(_found)
    list(JOIN _found "\n  " _found)
    message(FATAL_ERROR "The ${run} install has files that can change a build:\n  ${_found}")
  endif()
  if(run STREQUAL "first")
    file(TOUCH "${_stale}")
  endif()
endforeach()

execute_process(COMMAND "${PREFIX}/bin/saltfm" "--tau_output=${PREFIX}/out.inst.F90" "${SRC}"
  RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "exit status ${_rc}: ${PREFIX}/bin/saltfm ${SRC}\n${_out}")
endif()
file(READ "${PREFIX}/out.inst.F90" _inst)
if(NOT _inst MATCHES "TAU_PROFILE_START")
  message(FATAL_ERROR "${PREFIX}/out.inst.F90 has no timer")
endif()
message("The install has the MPICH files and no mpi.mod, mpi.h, or MPI library")
