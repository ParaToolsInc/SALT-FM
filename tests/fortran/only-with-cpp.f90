module only_with_cpp_m
  implicit none
end module only_with_cpp_m

#ifdef __flang__
program only_with_cpp
  use only_with_cpp_m
  implicit none
  print *, "preprocessed"
end program only_with_cpp
#endif
