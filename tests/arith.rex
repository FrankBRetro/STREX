/* arithmetic and number formatting (ARexx manual 3-5, 3-6) */
say 3.12 + 0 '|' 1.5 * 1.50 '|' 12 * 3
say 6/3 8/3 '|' 5%3 (-8 % 3) '|' 5//3 (-5//3) (5.1//0.2)
say 2**3 2**-1 0.5**2 (-2**2) ((-2)**2) (2**3**2)
say 12+3 3.1+4.05 '|' 12-3 5.55-1.55
say (-'3.12') '|' (-1.5E2)
numeric digits 3; say +1.5001; numeric digits
say 1e3 + 0 '|' 1e20 * 10 '|' 123456789 * 10 '|' 0.000001 / 3
say 999999999 + 1 '|' 12345678 * 100 '|' 1 - 1.000 '|' 0.1 + 0.2
numeric digits 20; say 2 ** 64 '|' 1/7; numeric digits
numeric form engineering; say 1.23e10 * 1 '|' 4.5E-7 * 1; numeric form
say (17 % 5) (17 // 5) (-17 % 5) (-17 // 5) (17.5 % 5) (17.5 // 5)
s = 0; do i = 1 to 100; s = s + i; end; say 'sum' s
say fact(10) fact(20)
numeric digits 30; say fact(25); numeric digits
say (1 & 0) (1 | 0) (1 && 1) (~1) (\0) (^0)
say ('a' = '  a  ') ('a' == ' a') (2 = 2.0) ('2' == '2.0') ('abc' < 'abd') (10 > 9) ('10' >> '9')
say (' 12 ' + 1) ('+ 15.' + 0) ('0.0' = 0) ('1E2' = 100)
numeric fuzz 1; say (123456789 = 123456785) (123456789 = 123456780); numeric fuzz 0; say (123456789 = 123456785)
exit
fact: procedure
arg n
if n <= 1 then return 1
return n * fact(n - 1)
