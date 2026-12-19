/* PARSE and templates (ARexx manual chapter 8) */
parse value '1234567890' with 1 a 3 b +2 1 c
say a b c
check = 'one,two,three'
parse var check a ',' b ',' c
say a b c
parse value 'hammer 1 each $600.00' with item qty units cost .
say '['item']['qty']['units']['cost']'
rec = '00010000050123456789'
parse var rec 1 start +5 length +5 =start name +length
say start length name
parse value 'a b c' with p q, r
say '['p']['q']['r']'
parse value '  lead   two  ' with w1 rest
say '['w1']['rest']'
call t1 'one two', 12, 'sort'
parse numeric d f m; say d f m
parse value 'k=v;x=y' with k1 '=' v1 ';' k2 '=' v2
say k1 v1 k2 v2
delim = ':'; parse value 'a:b:c' with x1 (delim) x2 (delim) x3
say x1 x2 x3
parse value 'abcdef' with 3 mid +2 =1 first +1 -1 again +1
say mid first again
parse upper value 'MiXeD case' with u1 u2
say u1 u2
parse value 'x y z' with . . last
say last
parse value '' with e1 e2
say '['e1']['e2']'
exit
t1: arg first second, amount, action, option
say first second amount action '['option']' arg() arg(2) arg(4,'e') arg(3,'O')
return
