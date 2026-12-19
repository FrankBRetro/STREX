/* tracing */
trace r
a = 1 + 2
if a > 2 then say 'big'
trace i
b = a * 2 + f(3)
trace off
say trace('L') trace()
trace !c
'this command is inhibited'
say 'rc' rc
trace off
exit
f: return arg(1) + 1
