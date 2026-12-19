/* error: inside a subroutine */
call sub
exit
sub:
  y = "abc" + 1
  return
