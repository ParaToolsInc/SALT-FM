! The declaration is code only with OpenMP, so this parses only with OpenMP
program openmp_sentinel
  implicit none
  !$ integer :: threads
  threads = 1
  print *, threads
end program openmp_sentinel
