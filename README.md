# STREX

An ARexx-compatible REXX interpreter for Atari ST, STE, TT and Falcon
machines running TOS, MiNT or MultiTOS.

Copyright (c) 2026 Francis C Bullen. MIT licence (see `LICENSE`).

It has the interpreter core (`RX.TTP`, phase 1) and the first part of
phase 2: `REXXD.PRG`, the resident process that hands out and finds
ports, and the SDK (`src/rexxst.h`, `src/rxsdk.c`) that gives a program a
port such as `EDWORD.1` for scripts to `ADDRESS`.

Programs with a port so far: EdWord 3.4 (`EDWORD.1`), Fbench 1.4
(`FBENCH.1`), FView 1.11 (`FVIEW.1`), FPaint 0.3 (`FPAINT.1`), TaskMan 1.2
(`TASKMAN.1`) and FArchive 1.7 (`FARCHIVE.1`). Each has its commands in its
own README and example scripts with it. `examples/WORKFLOW.REX` drives all
of them but FArchive at once, as a proof of concept (see
`examples/README.md`).

## Building

```
make            # host build (build/rx) for quick testing on Linux/macOS
make test       # host build + regression tests
make atari      # build/RX.TTP     68000 (ST, STE, Mega STE)
make rexxd      # build/REXXD.PRG  the resident process (any processor)
make atari030   # build/RX030.TTP  68030 (TT, Falcon)
```

The host build also makes `build/rexxd` and `build/rxhost` (a test
program with port `RXTEST.1`); `make test` runs the interpreter tests and
then `tests/ipc.sh`, which starts REXXD and two RXTEST hosts and runs
`tests/ipc.rex` against them.

The Atari targets use `m68k-atari-mint-gcc`, mintlib and GEMLib. Change the
prefix with `make atari CROSS=...` if yours is different.

## Using RX

```
rx [-m kbytes] [-p host] [-q] program [argument string]
rx [-m kbytes] [-p host] [-q] -e "source" [argument string]
```

RX comes two ways on the Atari. `RX.TTP` writes to the console, for
shells such as MSH. `RX.PRG` is RX as a GEM program: it opens a window with a progress bar and the
script's output (`SAY`, `TRACE`, errors) underneath, and `PULL` asks in a
small dialog. The bar shows what the script last gave
`PROGRESS(done, total, text)`, or the line it has reached if it never
calls it. The window's closer (or Control-C in it) stops the script. When
the script ends the window shows how it ended and stays until it is
closed (Return, Esc or Undo close it too); with `-q` it closes by itself.
A script can make the window just the bar, or hide it, with
`RXWINDOW('BAR')` or `RXWINDOW('HIDE')`, and bring it back with
`RXWINDOW('SHOW')`; hidden, it comes back at the end to show how the
script ended (not with `-q`).
The log keeps the last 1000 lines (fewer if memory is short) and scrolls
back with the window's slider and arrows, or Up/Down (Shift: a page),
Clr Home (the oldest line) and Shift-Clr Home (the newest; new output is
followed again). Two buttons in the bar: **Save log...** (Control-S)
writes the log as a text file at any time, and **Run...** (Control-R),
once the script has ended, runs another one from the file selector in the
same window, its output following the last under a heading.
Double-clicked, `RX.PRG` opens the file selector on `*.REX` in its own
folder, then asks for the script's arguments; a script dragged onto it
runs at once. (Renamed `RX.GTP`, desktops that know `.GTP` ask for a
command line first; MagiC's doesn't, and opens it as a text.) `RX030.TTP` and `RX030.PRG` are the same for the 68030.

- The program is looked for as given, then with `.REX`, `.rex`, `.REXX`
  and `.rexx` added, in the current directory and then along `REXXPATH`
  (separated by `;` or `,`). On the Atari `REXXPATH` defaults to
  `C:\REXX`.
- Everything after the program name is passed as the single argument
  string, as ARexx's `RX` does.
- `-m` caps the program's heap in KB. The default is 256 KB on the
  Atari and unlimited on host builds; `-m 0` means no cap. Hitting the
  cap gives error 3 (Insufficient memory) instead of starving the
  machine.
- `-p` sets the initial host address (default `REXX`).
- The exit status is the program's return code (from `EXIT n`), or the
  error severity (10 or 20) if the program failed.

### Host environments

Two are built in, and any other name is a program's port, found through
REXXD:

| Address   | What a command does                                         |
|-----------|-------------------------------------------------------------|
| `COMMAND` | runs a program: through `$SHELL -c` if `SHELL` is set, otherwise the first word is found as given or along `PATH` (trying `.TTP`, `.PRG`, `.TOS`, `.APP`) and run with `Pexec`; arguments over 124 bytes use the ARGV convention. `RUN prog [args]` starts it without waiting: a GEM program through the AES (`shel_write`), beside the others, a TOS program with `Pexec` mode 100 (MiNT) |
| `REXX`    | runs another REXX program: first word is the program name, the rest is its argument string (`OPTIONS RESULTS` returns its result) |

Any other address is looked up with REXXD; if REXXD isn't running or no
program has that port, the command gives error 13 (Host environment not
found).

## Ports, REXXD and the SDK

REXXD is STREX's RexxMast. Run `REXXD.PRG` at boot under MultiTOS, XaAES,
MagiC or Geneva (for example `run C:\STREX\REXXD.PRG` in GEM.CNF, or MagiC's
START folder). It has no window. A program registers a base name
(`EDWORD`) and gets the first free unit (`EDWORD.1`, `EDWORD.2`...); port
names are at most 10 characters, so a base name has up to 8 (`FARCHIVE`,
with units 1 to 9; up to 7 characters get units to 99). When REXXD starts, it tells every running
program, so programs started before it register then.

Registering and looking up are AES messages with the name inside the
message. A command then goes straight from the script to the program: an
AES message pointing to the command in global memory (`Mxalloc`
`MX_GLOBAL`), so it works with MiNT's memory protection and under MagiC.
The program answers with the return code and, with `OPTIONS RESULTS`, a
result string in its own global memory; RX copies it and tells the
program to free it, as ARexx's rexxsyslib does with argstrings. RX calls
`appl_init()` the first time a script addresses a port.

For a GEM program, `src/rexxst.h` explains the API. In short:
`rxs_open("MYAPP", ap_id, handler, user)` after `appl_init()`; pass every
AES message to `rxs_message()` before your own handling (and to
`rxs_message_later()` in loops that only pump redraws, with `rxs_idle()`
in the main loop so kept commands run); `rxs_close()` before
`appl_exit()`. The handler gets each command as a writable string and
returns an ARexx return code; `rxs_set_result()` sets RESULT. Commands
that arrive while one is running (a dialog with its own event loop) wait
in a queue.

A command that starts a long job (loading a file in a background worker)
can answer later instead of making the program wait: the handler calls
`rxs_defer(res)`, keeps the ticket and returns `RXS_DEFERRED`; when the job
is done the program calls `rxs_reply(port, ticket, rc, result, len)`. The
script waits as for any command, and other commands run meanwhile. FView
and FArchive answer their loading, tools and archive jobs this way.

Two calls are for scripts and launchers rather than hosts:
`rxs_exists(port)` (what `SHOW('P', name)` uses) and `rxs_launch(prog,
args)` (what `ADDRESS COMMAND 'RUN ...'` uses).

Using the SDK is optional at run time. Without a multitasking system
(MiNT, MagiC or Geneva in the cookie jar), with an AES that runs one
program at a time, or with `STREX=OFF` in the environment,
`rxs_available()` is 0: `rxs_open()` returns NULL, every call accepts a
NULL port and does nothing, and `rxs_send()` answers "no such port"
without any AES call. One program then runs on plain TOS as well and
only has a port where STREX can work. RX itself runs scripts on plain
TOS; only `ADDRESS` to a program's port needs the multitasking system.

On Linux and macOS the same API works over Unix sockets in
`$STREX_DIR` (default `/tmp/strex-<uid>`), with `rxs_fd()` and
`rxs_poll()`, so hosts and scripts can be tested off the ST.

Message numbers are 0x5258 to 0x5260 (`RXS_HELLO` ... `RXS_FREE` in
`rexxst.h`).

## What is implemented

Everything in chapters 3 to 8 of the ARexx User's Reference Manual:

- **Instructions:** ADDRESS, ARG, BREAK, CALL, DO (all forms: controlled,
  `TO`/`BY`/`FOR`, `FOREVER`, `WHILE`, `UNTIL`, repetition count, `END
  name`), DROP, ECHO, EXIT, IF/THEN/ELSE, INTERPRET, ITERATE, LEAVE, NOP,
  NUMERIC (DIGITS, FUZZ, FORM), OPTIONS (FAILAT, PROMPT, RESULTS),
  PARSE (ARG, EXTERNAL, NUMERIC, PULL, SOURCE, VALUE ... WITH, VAR,
  VERSION, UPPER), PROCEDURE EXPOSE, PULL, PUSH, QUEUE, RETURN, SAY,
  SELECT/WHEN/OTHERWISE, SHELL, SIGNAL (labels, VALUE, ON/OFF for
  BREAK_C to BREAK_F, ERROR, HALT, IOERR, NOVALUE, SYNTAX), TRACE,
  UPPER.
- **Templates:** words, patterns (literal and `(variable)`), absolute,
  `+n`/`-n`/`=n` positions with variables, placeholders, multiple
  templates.
- **Stems and compound symbols**, stem defaults, DROP of stems and tails,
  exposure of whole stems or single tails.
- **Arithmetic:** decimal and in software (no FPU or float library), with
  NUMERIC DIGITS up to 100 (ARexx itself stopped at about 14), FUZZ, and
  SCIENTIFIC/ENGINEERING notation. Whole numbers up to nine digits use a
  fast path through ordinary 32-bit maths.
- **Built-in functions:** all 78 in the manual, plus D2X, X2D, DATE,
  FORMAT, TRUNC, WORDPOS, FIND, QUEUED, SOURCELINE, DIGITS, FUZZ and
  FORM, and DELAY(ticks) and MAKEDIR(name) from rexxsupport.library
  (DELAY counts 1/50 s and sleeps without busy waiting under MiNT and
  MagiC). SHOW('P', name) asks REXXD whether a program has that port. PROGRESS(done, total, text) sets RX.PRG's progress bar (and returns the percentage; RX.TTP shows nothing), RXTIMING() gives how the last command to a port went, "lookup reply" in ms (the lookup is 0 when the port was already known: ports found are kept, and looked up again only if the program has gone or doesn't answer). On MiNT, REXXD and RX (while it waits for a reply) run a little above other programs, so commands stay quick on a busy machine; STREX_BOOST in the environment sets by how much (default 2, 0 for not at all). MOUSE([x, y[, buttons]]) tells where the mouse pointer is and which buttons are down ("x y NONE", LEFT, RIGHT or BOTH), and with x and y moves it there and then sets the buttons (for drags); MOUSECLICK(x, y[, button[, times]]) clicks there, LEFT by default or RIGHT for a context menu, times 2 for a double click. Both go in as the real mouse's, so they work on any program, for testing menus, popups and context menus by script; elsewhere than the Atari they do nothing (MOUSE gives "", MOUSECLICK 0). Once a script has used them, RX.PRG's window no longer comes back to the front by itself. And RXWINDOW(mode) shows RX.PRG's window with the bar and the log (SHOW), the bar alone (BAR) or not at all (HIDE), returning the mode before (RX.TTP: ""). IMPORT, EXPORT, STORAGE, GETSPACE and FREESPACE only work on the
  Atari (they need 32-bit pointers).
- **Function search order** as in the manual: internal label, built-in,
  then an external program file. Libraries added with ADDLIB are listed
  by SHOW('L') but not called yet.
- **Tracing:** ALL, COMMANDS, ERRORS, INTERMEDIATES, LABELS, NORMAL,
  OFF, RESULTS and SCAN, the `>V> >O> >F> >C> >U> >P> >L> >>> >.>`
  prefixes, `!` command inhibition, and `?` interactive tracing (empty
  line continues, `=` re-runs the clause, anything else is executed).
- **Errors** use ARexx's error numbers and messages (Appendix A), so
  ERRORTEXT() and SIGNAL ON SYNTAX behave as on the Amiga.

### Differences from ARexx worth knowing

- `PARSE VERSION` returns `STREX V0.11 cpu fpu video freq`, e.g.
  `STREX V0.11 68000 NONE PAL 50HZ`. Host builds report `HOST`.
- Default program extension is `.REX` (8.3 names), not `.rexx`.
- When a template splits words, the blank that ends a word is removed
  and the last variable gets the rest (the REXX standard). The manual's
  "hammer ... $600.00" note suggests ARexx kept a leading blank, but its
  own ARG example does not, so the standard rule was used.
- `OVERLAY('4','123',5,5,'-')` gives `123-4----` (the REXX standard);
  the manual's example shows a different result that looks like a typo.
- `SAY` and `WRITELN` end lines with CR LF on the Atari and LF on host
  builds. `READLN` accepts either.
- On the console, `PULL` and interactive tracing read lines with
  `Cconrs` (up to 200 characters, with TOS line editing). A line holding
  only Control-D or Control-Z is end of file.
- `TIME()` seconds come from GEMDOS, which counts in 2-second steps;
  STREX recovers the odd second from the 200 Hz timer once it has seen
  the GEMDOS time change, so the first call in a run may be one second
  behind.
- `TIME('E')` has 5 ms resolution on the Atari (the 200 Hz timer).
- `PRAGMA('P')` is accepted but does not change priority yet.
- `PUSH` and `QUEUE` use an internal queue, not the console's input
  stream. Phase 2 moves it into REXXD so MSH can read it.

## Memory and stack on a 4 MB machine

- On the Atari the core uses GEMDOS, BIOS and XBIOS directly for files,
  the console, time and running programs: no stdio, `time.h`,
  `system()` or `signal()`. From the C library it needs only
  `malloc`/`free`/`realloc`, `getenv`, `setjmp`/`longjmp`, `abort` and the
  `mem*`/`str*` functions, so mintlib's stdio and time-zone code are not
  linked in (and libcmini should be enough).
- Every allocation belongs to the running program and is freed in one
  go when it ends (as ARexx's resource tracking did), so errors and
  SIGNAL can never leak memory beyond the script's life.
- Deep recursion is stopped with error 43 before the C stack runs out
  (RX.TTP uses a 96 KB stack and allows 80 KB of it for nesting).
  Runaway `INTERPRET` loops are caught the same way.

## Tests

`make test` runs `tests/*.rex` and compares the output with the `.out`
files. The suite covers the manual's examples, arithmetic, parsing,
control flow, procedures and stems, external programs and the REXX host,
files and the queue, tracing, and the error paths (bad syntax, missing
labels, runaway recursion, the memory cap). It also passes under
AddressSanitizer and UndefinedBehaviorSanitizer with leak checking.

The tests run on the host build. Atari-specific parts (cookie jar,
50/60 Hz detection, `Malloc(-1)`, CR LF output) need checking in Hatari
or on real hardware.

## Source layout

| File          | Contents                                                     |
|---------------|--------------------------------------------------------------|
| `rexx.h`      | shared types and the internal API                            |
| `rxmem.c`     | tracked allocator and counted strings                        |
| `rxlex.c`     | scanner, clause splitting, IF/DO/SELECT structure            |
| `rxnum.c`     | decimal arithmetic                                           |
| `rxvar.c`     | symbol tables, stems, EXPOSE                                 |
| `rxexpr.c`    | expressions and function calls                               |
| `rxexec.c`    | instructions, PARSE, tracing, conditions, program start-up   |
| `rxbif.c`     | built-in functions                                           |
| `rxplat.c`    | platform layer (GEMDOS/POSIX files, console, time, Control-C, running programs) and the COMMAND/REXX environments |
| `rxmain.c`    | the RX command                                               |
| `rexxst.h`    | the SDK: port API and message protocol                       |
| `rxsdk.c`     | the SDK: ports for programs, and sending commands (AES / Unix sockets) |
| `rexxd.c`     | REXXD, the port registry                                     |

The core keeps all state in an `Rx` (one per running program) or an
`RxSession` (shared queue, Clip List, Library List, host hook). The only
writable globals are in `rxplat.c` (Supexec() scratch, the time-of-day
cache and the shared stdin/stdout buffers) and the session in
`rxmain.c`. That re-entrancy is what
lets REXXD run several scripts in one copy of the code.

## Next steps

1. **More of REXXD:** the Clip List and Library List shared between
   scripts, a list of all ports for `SHOW('P')` without a name, and the
   `RXSET`, `RXC`, `HI`, `TS`, `TE`, `TCO` and `TCC` commands for MSH.
2. **Script scheduling inside REXXD:** each script needs its own C stack
   to switch between them while they wait for host replies. Stack use per
   REXX call level is the number to keep down, which is why buffers are
   kept off the recursive path.
3. **More hosts:** MSH and Directory Opus ST, then XGDOS and EdCounts.
4. **GEMScript bridge**, then `.RXL` function libraries.
