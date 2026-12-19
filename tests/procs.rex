/* procedures, EXPOSE, stems, external programs */
j = 123; a.123 = 'x'; a.j = 'set'
call p1
say 'after p1:' k a.123 a.j a.5
b. = 'def'; b.1 = 'one'
call p2
say 'b.1' b.1 'b.2' b.2 'b.3' b.3
drop b.1; say 'dropped b.1:' b.1
drop b.; say 'dropped stem:' b.1 b.2
c.x.y = 'cxy'; x = 'X'; y = 'Y'; say c.x.y c.X.Y
z = 5; call p3; say 'z still' z
say recurse(50)
call extfn 'abc', 'def'
say 'ext result' result
say rev2('hello')
address rexx 'rev2 dlrow'
say 'rc from macro' rc
options results
address rexx 'rev2 dlrow'
say 'rc' rc 'result' result
say value('j') value('a.j') value('nosuch')
call value 'j', 999; say j
exit 0
p1: procedure expose j a.j k
k = 'kval'; a.j = 'changed'; a.5 = 'five'
return
p2: procedure expose b.
b.1 = 'uno'; b.2 = 'dos'; return
p3: procedure
z = 'inner'; return
recurse: procedure
parse arg n
if n = 0 then return 'done'
return recurse(n - 1)
