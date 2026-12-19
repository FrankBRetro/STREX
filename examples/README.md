# STREX examples

## WORKFLOW.REX: five programs, one script

A proof of concept for STREX: a script drives five programs, which work
together the way ARexx lets Amiga programs do, while Fbench times every
step and TaskMan watches EdWord.

```
RX WORKFLOW [runs] [picture] [folder]
```

- `runs`: how many times the workflow is repeated (default 5)
- `picture`: a picture for FView to convert (GIF, PNG, JPEG, IFF, IMG,
  Degas...); without one, or with `-`, FPaint draws one first
- `folder`: where the files go (default `C:\STREXPOC\`)

The paths of the programs are at the top of the script. It starts each one
that isn't running (`ADDRESS COMMAND 'RUN ...'`) and waits for its port
(`SHOW('P', ...)`). Then:

1. **Fbench** starts timing (`FLOW`, then `FLOWSTART`/`FLOWSTEP`/`FLOWSTOP` each run)
2. **TaskMan** watches EdWord, four samples a second (`WATCH EDWORD`)
3. each run:
   - **EdWord**: a new document with some text
   - **FView**: opens the picture, makes it half the size in 16 colours
     (`RESIZE 50% SMOOTH`, `REDUCE 16`) and exports it as an IMG
   - **FPaint**: opens that IMG and puts a text watermark on it, bottom
     right, in its lightest colour, every other pixel (`NEAREST`,
     `TEXTSIZE`, `TEXT x y STIPPLE text`)
   - **EdWord**: inserts that picture (`PICTURE`, `PICTURESIZE`, `PICTUREWRAP`)
   - **FPaint**: a spirograph, worked out in REXX (ARexx has no `SIN()`, so
     two vectors are turned by a fixed angle each step) and plotted **one
     `PLOT` command per pixel**, a new colour for each turn of the wheel,
     then watermarked the same way and saved as an IMG; a different
     spirograph each run
   - **EdWord**: inserts the spirograph, then saves and closes the document
4. **TaskMan**: EdWord's average and peak CPU use over the whole workflow
   go to Fbench as measurements. The script gives them short names
   (`FLOWVALUE EDCPU 23.4 %`) and Fbench's `LABEL` gives them the names
   the report shows (`LABEL EDCPU EdWord CPU, average over the workflow
   (TaskMan)`); `FLOWTITLE` sets the report's heading
5. **Fbench** writes the report, `WORKFLOW.PDF` and `WORKFLOW.TXT`: runs,
   minimum / average / median / maximum time, each step's share, the
   `PLOT` commands a second, the CPU figures, notes, every run as a bar,
   the system, and every step of every run with its time, the run's time
   so far and the cumulative time since the test began.

One `PLOT` per pixel is on purpose: each is a round trip from the script
to FPaint and back, so the spirograph step measures what a STREX command
costs on the machine. FPaint's `PLOT` also takes many points in one
command (`PLOT x y x y ...`), and `UPDATE OFF` holds the redrawing back.

It needs STREX's `REXXD.PRG` running under MultiTOS, XaAES, MagiC or
Geneva, and EdWord 3.4, Fbench 1.4, FView 1.11, FPaint 0.3 and TaskMan 1.1
or later. FPaint writes the watermark with its own text tool, so the font
is the Text window's (`FONT` chooses another).

### How it was tested

On a host build (Linux, the SDK's Unix-socket transport) with the real
STREX port code of Fbench (`fbrexx.c`, its PDF writer too) and FPaint
(`fprexx.c`), and stand-in ports for EdWord, FView and TaskMan, the
script runs through with every file written and the report made. Each
program's own port code is checked against the real mintlib/GEMLib
headers. On the Atari it still needs a run in Hatari (MultiTOS) and under
MagiC.
