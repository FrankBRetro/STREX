# STREX 0.10

The first release of STREX, an ARexx-compatible REXX interpreter for the
Atari ST, STE, TT and Falcon under TOS, MiNT, MultiTOS and MagiC. Still
early (0.x), but it already runs real scripts across six programs.

## In this package

- `RX.TTP`: runs a REXX script in a console window.
- `RX.PRG`: the same as a GEM program: a window with a progress bar and the
  script's output, a file selector when it's started without a script, and
  a dialog for `PULL`.
- `RX030.TTP`, `RX030.PRG`: the same for the 68030 (TT, Falcon); they need
  no FPU.
- `REXXD.PRG`: the resident process that hands out ports, so scripts can
  `ADDRESS` programs such as `EDWORD.1`. Needs MultiTOS, XaAES, MagiC or
  Geneva.
- `WORKFLOW.REX` (described in `WORKFLOW.TXT`): a proof of concept in which
  one script drives EdWord, FView, FPaint, TaskMan and Fbench together, and
  Fbench reports how long every step took.

## The language

- ARexx's instructions, operators and built-in functions, with decimal
  arithmetic in software (no FPU needed), `PARSE`, `INTERPRET`, `SIGNAL`,
  procedures and compound variables.
- `ADDRESS` to program ports through REXXD, `ADDRESS COMMAND` for programs
  and the shell, `SHOW('P', ...)` to wait for a port.
- STREX additions: `PROGRESS(done, total[, text])` for RX.PRG's progress
  bar and `RXWINDOW(SHOW|BAR|HIDE)` for its window.

## Programs with a port

EdWord 3.4 (`EDWORD.1`), Fbench 1.4 (`FBENCH.1`), FView 1.11 (`FVIEW.1`),
FPaint 0.3 (`FPAINT.1`), TaskMan 1.2 (`TASKMAN.1`) and FArchive 1.7
(`FARCHIVE.1`). Each has its commands in its own README, with example
scripts. The SDK (`src/rexxst.h`, `src/rxsdk.c`) gives other programs a
port.
