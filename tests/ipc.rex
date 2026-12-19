/* STREX IPC test: two host programs through REXXD (run by tests/ipc.sh) */
options results
address 'RXTEST.1'
'ECHO hello world'; say rc result
'ADD 2 40'; say rc result
'FAIL'; say rc
'BOGUS'; say rc
'LONG 20000'; say rc length(result)
address 'rxtest.2' 'ECHO second copy'; say rc result
say address()
signal on syntax
address 'NOSUCH.1' 'HELLO'
say 'not reached'
syntax:
say 'error' rc errortext(rc)
address 'RXTEST.1' 'QUIT'; say rc
address 'RXTEST.2' 'QUIT'; say rc
exit 0
