/* STREX IPC test: two host programs through REXXD (run by tests/ipc.sh) */
parse arg hostprog
options results
address 'RXTEST.1'
'ECHO hello world'; say rc result
'ADD 2 40'; say rc result
'FAIL'; say rc
'BOGUS'; say rc
'LONG 20000'; say rc length(result)
'SLOW reply'; say rc result
address 'rxtest.2' 'ECHO second copy'; say rc result
say address()
signal on syntax
address 'NOSUCH.1' 'HELLO'
say 'not reached'
syntax:
say 'error' rc errortext(rc)
say show('P', 'RXTEST.1') show('P', 'rxtest.2') show('P', 'NOSUCH.1') show('P', 'REXX')
address command 'RUN' hostprog                  /* a third, in the background */
do i = 1 to 100 while ~show('P', 'RXTEST.3'); call delay 5; end
say 'started' show('P', 'RXTEST.3')
address 'RXTEST.3' 'QUIT'; say rc
address 'RXTEST.1' 'QUIT'; say rc
address 'RXTEST.2' 'QUIT'; say rc
exit 0
