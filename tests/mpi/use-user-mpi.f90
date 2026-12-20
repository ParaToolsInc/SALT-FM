! Use the `mpi` module that user-mpi.f90 defines for the user's build.
! SALT-FM's `mpi` module does not define `user_mpi_answer` (#92).
program use_user_mpi
  use mpi, only: user_mpi_answer
  implicit none
  print '(i0)', user_mpi_answer
end program use_user_mpi
