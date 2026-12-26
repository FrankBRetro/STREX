# STREX's script runner for SpriNTtoMac

RXRUN runs REXX scripts, one after another, and tells which of them did what they should: a test runner for everything that has a STREX port. It is made with SpIDE from the
[spasm](https://github.com/FrankBRetro/spasm) project, for [SpriNTtoMac](https://github.com/FrankBRetro/SpriNTtoMac). RX, RX.PRG and REXXD in the folder above are as they were.

![The tests of STREX itself](docs/window.png)

The interpreter is that of `../src`: the files here only include it. All of STREX's own tests pass in this program, as it is compiled by spcc.

- *Add scripts* (^O), or drop scripts and folders on the window or on the program's icon. The list is kept, and can be saved as a file: one path a line, a folder stands for all its scripts.
- *Run all* (^A), *the picked* (^R, or a double click), *those that failed* (^F), *Stop* (^C).
- **Passed** is a script that ends with RC 0. If there is a file `NAME.OUT` beside `NAME.REX`, it is one that writes exactly that; a last line `rc=N` there is the RC that is wanted.
  The first line that differs is shown.
- Lines that begin with `FAIL`, `not ok` or `+++` are red. *Save the output* writes the log.
- What a script asks for with `PULL` comes in a window, `PROGRESS` moves the bar, and `RXWINDOW` is answered but leaves the window alone.
- Each script runs in its own folder, with the text of *Arguments*. *Settings* (F2) has its memory and the port that commands go to first.

For ports REXXD has to run, as for RX. The settings are in `STREX.INF`, the list in `RXRUN.LST`, beside the program.

## Build

    make          RXRUN.PRG, for a 68030, with spcc and spasm from ../../spasm
    make test     on the simulated Atari
    make SPIDE_CPU=68000 SPIDE=RXRUN000.PRG     for any Atari

MIT licence, Copyright (c) 2026 Francis C Bullen: see `../LICENSE`.
