/* error: runaway recursion stops cleanly */
say r(1)
exit
r: return r(arg(1)+1)
