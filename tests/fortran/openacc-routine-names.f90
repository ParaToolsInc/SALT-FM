module routine_names
  implicit none
contains
  subroutine first()
  end subroutine first
  subroutine second()
  end subroutine second
  subroutine work()
    !$acc routine(first, second) seq
    call first()
    call second()
  end subroutine work
end module routine_names
