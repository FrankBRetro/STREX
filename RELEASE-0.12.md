# STREX 0.12

- RX.PRG: the log keeps the last 1000 lines (was 160) and scrolls back with
  the window's slider and arrows, or Up/Down (Shift: a page), Clr Home and
  Shift-Clr Home. New output is followed again once you are back at the end.
- RX.PRG: **Save log...** button (Control-S) writes the log to a text file
  (CR LF lines), at any time, even while the script runs.
- RX.PRG: **Run...** button (Control-R): when a script has ended, run
  another from the file selector in the same window and a fresh session;
  its output follows the last under a heading.
- DATE() and TIME() never give a date or time that can't be. When GEMDOS's
  Tgetdate gives an impossible month or day (as a clock with TOS 2.06's
  year 2000 trouble can), DATE() takes the C library's date, which MiNT
  keeps itself, or else the nearest real date. Before, DATE() could show
  day 0 and read a month name from outside its table.
- New functions MOUSE([x, y[, buttons]]) and MOUSECLICK(x, y[, button[, times]])
  drive the mouse as if by hand: move, drag, and left, right or double
  clicks, in any program. With MOUSECLICK(x, y, 'RIGHT') a script can open
  a context menu and then MOUSECLICK an entry in it, to test it. They go
  in where the mouse's own packets do, so every AES sees them. Once a
  script has used them, RX.PRG no longer brings its window back to the
  front, and it doesn't wait for the screen while another program's menu
  or dialog has it.
