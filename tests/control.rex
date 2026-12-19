/* control structures */
i = 2
select
  when i = 1 then say 'one'
  when i = 2 then say 'two'
  otherwise say 'other'
end
if 1 > 2 then say 'really?'
else say 'I thought so'
if 1 then if 0 then say 'x'; else nop; else say 'not here'
o = ''; do i = 1 to 10 by 3; o = o i; end; say o
o = ''; do 3; o = o'*'; end; say o
o = ''; do i = 1 while i < 4; o = o i; end; say o
o = ''; do i = 10 to 1 by -2 for 3; o = o i; end; say o
o = ''; do i = 1 to 5; if i = 2 then iterate; if i = 4 then leave; o = o i; end; say o
j = 0; do forever; j = j + 1; if j > 3 then leave; end; say 'j' j
n = 0; do until n >= 3; n = n + 1; end; say 'n' n
o = ''
do i = 1 to 3
  do k = 1 to 3
    if k = 2 then iterate i
    if i = 3 then leave i
    o = o i||k
  end k
end i
say o
do; say 'simple do'; end
do i = 1 to 3; if i = 2 then break; say 'break' i; end
interpret 'say "interp" 1+1; x = 5'
say 'x=' x
interpret 'do i = 1 to 3; if i = 2 then leave; say "loop" i; end'
signal skip
say 'not reached'
skip:
say 'after signal'
call sub1; say 'result' result
call nores; say 'result after nores' symbol('RESULT')
signal on error
address rexx 'no_such_program_xyz'
say 'not reached either'
error: say 'error trapped rc=' rc 'line' sigl
signal on syntax
say 1 + 'abc'
exit
syntax: say 'syntax trapped' rc errortext(rc) 'line' sigl
signal on novalue
say undefined_var
exit 1
novalue: say 'novalue at line' sigl
exit 3
sub1: return 'sub1 value'
nores: return
