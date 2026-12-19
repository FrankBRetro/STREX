/* queue, PULL, files */
push 'pushed1'; push 'pushed2'; queue 'queued1'
say queued()
pull a; say a
parse pull b; say b
parse pull c; say c
options prompt 'Name? '
parse pull nm; say 'hello' nm
parse pull l2; say 'second line' l2
call open 'out', 'iotest.tmp', 'W'
call writeln 'out', 'line one'
call writech 'out', 'line two'
call close 'out'
call open 'in', 'iotest.tmp'
do while ~eof('in')
  l = readln('in'); say '>' l
end
say seek('in', 0, 'B') readch('in', 4) seek('in',0,'E')
say show('F') show('F', 'in')
call close 'in'
say exists('iotest.tmp') exists('no_such_file.tmp')
say open('x','/no/such/dir/f','W')
