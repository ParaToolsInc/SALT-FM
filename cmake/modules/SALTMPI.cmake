# SALTMPI.cmake -- Find the MPI sources for SALT-FM's MPI files (#92).
#
# The MPI files are `mpif.h` and the module files of `mpi`, `mpi_f08`,
# and the modules that they use. Flang reads them when SALT-FM
# instruments a Fortran source that uses MPI. SALT-FM makes its own MPI
# files from the sources of an MPI implementation, because Flang cannot
# read an `mpi.mod` file that another compiler wrote. The MPICH files
# are the MPI files from the MPICH sources. This file records the MPICH
# release that SALT-FM pins, and finds an MPI source tree.
# SALTMPIFiles.cmake makes the MPICH files.

# The MPICH release, from https://www.mpich.org/downloads/. The SHA-256
# is the digest of the same tarball in the GitHub release of
# pmodels/mpich.
set(SALT_MPICH_VERSION 5.0.2)
set(SALT_MPICH_URL
  "https://www.mpich.org/static/downloads/${SALT_MPICH_VERSION}/mpich-${SALT_MPICH_VERSION}.tar.gz")
set(SALT_MPICH_SHA256 928c2f18d350a91443fe8024ad01ce2c6009e9c551e0a73e797fc567f119137d)

# The options of MPICH's configure. SALT-FM needs only mpif.h and the
# sources of the Fortran modules, and does not build an MPICH library.
# With hwloc, configure adds `-framework` flags on macOS, and Flang
# refuses them.
set(SALT_MPICH_CONFIGURE_ARGS
  --with-device=ch3:nemesis --with-pm=no --with-datatype-engine=dataloop
  --with-hwloc=no --disable-romio)

# The sources of the `mpi` and `mpi_f08` modules and of the modules that
# they use. The paths are relative to src/binding/fortran in the MPICH
# source tree or build tree. Each source follows the sources of the
# modules that it uses.
set(SALT_MPICH_MPI_SOURCES
  use_mpi/mpi_constants.f90 use_mpi/mpi_sizeofs.f90 use_mpi/mpi_base.f90
  use_mpi/pmpi_base.f90 use_mpi/mpi.f90)
set(SALT_MPICH_MPI_F08_SOURCES
  use_mpi_f08/mpi_c_interface_types.f90 use_mpi_f08/mpi_f08_types.f90
  use_mpi_f08/mpi_f08_compile_constants.f90 use_mpi_f08/mpi_f08_callbacks.f90
  use_mpi_f08/mpi_f08_link_constants.f90 use_mpi_f08/pmpi_f08.f90
  use_mpi_f08/mpi_f08.f90)

# salt_mpi_source(<var> <url> <sha256> <dir> <out>)
#
# Set <out> to the MPI source tree that cache variable <var> selects:
#   download          the tarball at <url>, downloaded into <dir>
#   <tarball>         a local tarball
#   <directory>       a source tree that has `configure`
#   OFF               no source tree; <out> is empty
# Unpack a tarball into <dir>/src. Warn when a local tarball does not
# have the SHA-256 <sha256>, and use it anyway. When the download fails,
# or the downloaded file does not have that SHA-256, warn and set <out>
# to empty. Stop with an error when a tarball does not have exactly one
# top directory with `configure`. For any other value of <var>, stop
# with the error of salt_mpi_check_source().
function(salt_mpi_source var url sha256 dir out)
  set(${out} "" PARENT_SCOPE)
  salt_mpi_check_source(${var})
  set(value "${${var}}")
  if(NOT value)
    return()
  endif()
  if(value STREQUAL "download")
    cmake_path(GET url FILENAME name)
    set(tarball "${dir}/${name}")
    _salt_mpi_download(${var} "${url}" ${sha256} "${tarball}" ok)
    if(NOT ok)
      return()
    endif()
    set(have ${sha256})
  elseif(IS_DIRECTORY "${value}")
    set(${out} "${value}" PARENT_SCOPE)
    return()
  else()
    set(tarball "${value}")
    file(SHA256 "${tarball}" have)
    if(NOT have STREQUAL sha256)
      message(WARNING
        "${var}=${value} has the SHA-256 ${have}, not ${sha256} of the "
        "release that SALT-FM pins. SALT-FM uses it anyway.")
    endif()
  endif()
  # Unpack again only for another tarball
  set(src "${dir}/src")
  set(stamp "${dir}/src.sha256")
  set(unpacked "")
  if(EXISTS "${stamp}")
    file(READ "${stamp}" unpacked)
  endif()
  if(NOT unpacked STREQUAL have)
    message(STATUS "Unpacking ${tarball}")
    file(REMOVE_RECURSE "${src}" "${stamp}")
    file(MAKE_DIRECTORY "${src}")
    execute_process(COMMAND ${CMAKE_COMMAND} -E tar xf "${tarball}"
      WORKING_DIRECTORY "${src}" COMMAND_ERROR_IS_FATAL ANY)
    file(WRITE "${stamp}" "${have}")
  endif()
  file(GLOB configure LIST_DIRECTORIES false "${src}/*/configure")
  list(LENGTH configure count)
  if(NOT count EQUAL 1)
    message(FATAL_ERROR
      "The tarball of ${var}=${value} does not have exactly one top directory with "
      "configure. Set ${var} to download, a tarball, a source directory, or OFF.")
  endif()
  cmake_path(GET configure PARENT_PATH tree)
  set(${out} "${tree}" PARENT_SCOPE)
endfunction()

# salt_mpi_check_source(<var>)
#
# Stop with an error unless cache variable <var> has a form that
# salt_mpi_source() accepts. The forms are download, OFF, the path of a
# file, and a directory that has `configure`. Unlike salt_mpi_source(),
# this function does not download or unpack anything. A configure step
# that cannot make the MPI files can still check the path.
function(salt_mpi_check_source var)
  set(value "${${var}}")
  set(stop "Set ${var} to download, a tarball, a source directory, or OFF.")
  if(NOT value OR value STREQUAL "download")
    return()
  elseif(IS_DIRECTORY "${value}")
    if(NOT EXISTS "${value}/configure")
      message(FATAL_ERROR "${var}=${value} is a directory without configure. ${stop}")
    endif()
  elseif(NOT EXISTS "${value}")
    message(FATAL_ERROR "${var}=${value} does not exist. ${stop}")
  endif()
endfunction()

# _salt_mpi_download(<var> <url> <sha256> <tarball> <ok>)
#
# Download <url> to <tarball> for salt_mpi_source(), unless <tarball>
# already has the SHA-256 <sha256>. Set <ok> to whether <tarball> then
# has that SHA-256. When it does not, remove <tarball> and warn. The
# warning names cache variable <var>.
function(_salt_mpi_download var url sha256 tarball ok)
  set(${ok} TRUE PARENT_SCOPE)
  if(EXISTS "${tarball}")
    file(SHA256 "${tarball}" have)
    if(have STREQUAL sha256)
      return()
    endif()
  endif()
  message(STATUS "Downloading ${url}")
  # Without a timeout, a stalled download blocks the configure step
  file(DOWNLOAD "${url}" "${tarball}" STATUS status INACTIVITY_TIMEOUT 60)
  list(GET status 0 code)
  list(GET status 1 reason)
  if(code EQUAL 0)
    file(SHA256 "${tarball}" have)
    if(have STREQUAL sha256)
      return()
    endif()
    set(reason "its SHA-256 is ${have}, not ${sha256}")
  endif()
  set(${ok} FALSE PARENT_SCOPE)
  file(REMOVE "${tarball}")
  message(WARNING
    "Could not download ${url}: ${reason}. SALT-FM is built without these "
    "MPI files. To build with them, download the file and set ${var} to "
    "its path. To build without them and without this warning, set "
    "${var}=OFF.")
endfunction()
