! Include the mpif.h that SALT-FM makes from MPICH (#92). The program
! needs its declaration of `mpi_comm_world`, because of `implicit none`.
program include_mpif
  implicit none
  include 'mpif.h'
  integer :: ierr, rank
  call mpi_init(ierr)
  call mpi_comm_rank(MPI_COMM_WORLD, rank, ierr)
  print '(a, i0)', "rank ", rank
  call mpi_finalize(ierr)
end program include_mpif
