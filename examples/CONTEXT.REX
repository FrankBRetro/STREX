/* CONTEXT.REX - opens a context menu by script and picks an entry.
     RX CONTEXT x y dx dy     right-click at x y, then left-click the entry
                              dx dy pixels from there (defaults: 16 then 24)
   Copyright (c) 2026 Francis C Bullen. MIT licence. */
parse arg x y dx dy .
if \datatype(x, 'W') | \datatype(y, 'W') then do
    say 'usage: RX CONTEXT x y [dx dy]'
    exit 10
end
if dx = '' then dx = 16
if dy = '' then dy = 24
call rxwindow 'BAR'                 /* out of the way of the clicks */
was = mouse()
if was = '' then do
    say 'There is no mouse to drive here.'
    exit 10
end
say 'The pointer was at' was
call mouseclick x, y, 'RIGHT'       /* the context menu */
call delay 25                       /* half a second for it to open */
call mouseclick x + dx, y + dy      /* an entry in it */
say 'Clicked at' x y 'with the right button, then at' x + dx y + dy
parse var was ox oy .
call mouse ox, oy                   /* the pointer back where it was */
exit 0
