! A module named `mpi` in the user's build. Flang must read it, not the
! `mpi` module that SALT-FM makes from MPICH (#92).
module mpi
  implicit none
  integer, parameter :: user_mpi_answer = 42
end module mpi
