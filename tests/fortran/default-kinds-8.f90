! A generic with only a real(8) specific procedure: the calls resolve to it
! only when default real and `double precision` are both real(8)
module default_kinds_8_m
  implicit none
  interface show
    module procedure show_real_8
  end interface show
contains
  subroutine show_real_8(x)
    real(8), intent(in) :: x
    print *, x
  end subroutine show_real_8
end module default_kinds_8_m

program default_kinds_8
  use default_kinds_8_m, only: show
  implicit none
  real :: x
  double precision :: d
  x = 1.5
  d = 1.5d0
  call show(x)
  call show(d)
end program default_kinds_8
