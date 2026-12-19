/* WORKFLOW.REX - STREX proof of concept: five programs working together,
   timed by Fbench, with EdWord's CPU use sampled by TaskMan.

     RX WORKFLOW [runs] [picture] [folder]

   runs     how many times the workflow is repeated (default 5)
   picture  a picture for FView to convert (any it reads: GIF, PNG,
            JPEG, IFF, IMG, Degas...); without one, or with -, FPaint
            draws one
   folder   where the files go (default C:\STREXPOC\)

   1  starts Fbench (if it isn't running) to time the steps
   2  starts EdWord, FView, FPaint and TaskMan
   then, each run:
   3  EdWord: a new document with some text
   4  FView: opens the picture
   5  FView: converts it (half the size, 16 colours)
   6  FView: exports it to an IMG file
      FPaint: opens it and puts a text watermark on it
   7  EdWord: inserts that picture into the document
   8  FPaint: a spirograph, worked out here in REXX and plotted a
      pixel at a time (one PLOT command each), with the watermark too,
      saved as an IMG
   9  EdWord: inserts the spirograph
   10 EdWord: saves and closes the document
   and after the last run:
   11 TaskMan: EdWord's CPU use over the whole workflow
   12 Fbench: the report, as PDF and text

   Needs STREX's REXXD running under MultiTOS, XaAES, MagiC or Geneva.
   Change the paths below to where the programs are.                    */

prog.FBENCH  = 'C:\FBENCH\FBENCH.PRG'
prog.EDWORD  = 'C:\EDWORD\EDWORD.PRG'
prog.FVIEW   = 'C:\FVIEW\FVIEW.PRG'
prog.FPAINT  = 'C:\FPAINT\FPAINT.PRG'
prog.TASKMAN = 'C:\TASKMAN\TASKMAN.APP'
spiros = '96 60 54;105 30 50;75 45 40;80 50 60;100 40 30'   /* ring, wheel, pen */
mark = 'STREX'                                              /* the watermark */

parse arg runs pic folder .
if runs = '' then runs = 5
if pic = '-' then pic = ''
if folder = '' then folder = 'C:\STREXPOC\'
if right(folder, 1) ~= '\' & right(folder, 1) ~= '/' then folder = folder'\'
if ~datatype(runs, 'W') | runs < 1 then do
    say 'RX WORKFLOW [runs] [picture] [folder]'
    exit 5
end
options results
options failat 11                       /* we check RC ourselves */
call makedir folder

/* ---- 1 and 2: the programs ----------------------------------------- */
say 'STREX workflow proof of concept,' runs 'runs, files in' folder
do i = 1 to 5
    name = word('FBENCH EDWORD FVIEW FPAINT TASKMAN', i)
    if ~start(name) then exit 10
end

address 'FBENCH.1'
'VERSION'; fbver = result
'FLOW EdWord + FView + FPaint workflow,' runs 'runs (STREX proof of concept)'
'FLOWTITLE STREX workflow automation test'
/* short names in the script, labels in the report */
'LABEL PLOTS FPaint: PLOT commands a second'
'LABEL RUNCPU All programs CPU at the end of each run (TaskMan)'
'LABEL EDCPU EdWord CPU, average over the workflow (TaskMan)'
'LABEL EDPEAK EdWord CPU, highest sample (TaskMan)'
'LABEL ALLCPU All programs CPU, average (TaskMan)'
address 'TASKMAN.1'
'RATE'; oldrate = result
'RATE 250'                              /* four samples a second */
'WATCH EDWORD'
taskman = (rc = 0)
if ~taskman then say 'TaskMan has no CPU figures here: going on without them.'

address 'FPAINT.1' 'FONTSIZE 8'         /* the watermark's size */

/* the picture for FView: one drawn in FPaint if none was given */
if pic = '' then do
    pic = folder'SOURCE.IFF'
    call source_picture pic
end

/* ---- the runs -------------------------------------------------------- */
pixels = 0
do run = 1 to runs
    address 'FBENCH.1' 'FLOWSTART'

    /* 3: a new document with some text */
    address 'EDWORD.1'
    'NEW'
    'TEXT STREX workflow test, run' run 'of' runs
    'NEWLINE'
    'TEXT This document was written by a script. FView converted the'
    'TEXT " first picture and FPaint drew the spirograph, a pixel at a time;"'
    'TEXT " Fbench timed every step and TaskMan watched EdWord."'
    'NEWLINE'
    'TEXT' date() time()
    'NEWLINE'
    call step 'EdWord: new document with text'

    /* 4 and 5: FView opens and converts the picture */
    address 'FVIEW.1'
    'OPEN' pic
    if rc > 0 then call fail 'FView could not open' pic
    fvwin = result
    call step 'FView: open the picture'
    'RESIZE 50% SMOOTH'
    if rc > 0 then call fail 'FView could not resize the picture'
    'REDUCE 16'
    if rc > 0 then call fail 'FView could not reduce the colours'
    call step 'FView: convert (50%, 16 colours)'

    /* 6: exported to a file */
    fvpic = folder'FVPIC'run'.IMG'
    'SAVE' fvpic
    if rc > 0 then call fail 'FView could not save' fvpic
    'CLOSE'
    call step 'FView: export as IMG'

    /* ... on to FPaint for a watermark */
    address 'FPAINT.1'
    'OPEN' fvpic
    if rc > 0 then call fail 'FPaint could not open' fvpic
    call watermark
    'SAVE' fvpic
    if rc > 0 then call fail 'FPaint could not save' fvpic
    'CLOSE FORCE'
    call step 'FPaint: watermark on the FView picture'

    /* 7: into the document */
    address 'EDWORD.1'
    'PICTURE' fvpic
    if rc > 0 then call fail 'EdWord could not insert' fvpic
    'PICTURESIZE 70'
    'PICTUREWRAP BOX'
    call step 'EdWord: insert the FView picture'

    /* 8: a spirograph in FPaint */
    k = 1 + (run - 1) // 5
    parse value spiro_set(k) with bigr smallr pend
    address 'FPAINT.1'
    'NEW 160 160 16'
    if rc > 0 then call fail 'FPaint could not make a picture'
    call palette run
    n = spiro(bigr, smallr, pend, 160)
    pixels = pixels + n
    ms = step('FPaint: spirograph, a PLOT for each pixel')
    if ms > 0 then address 'FBENCH.1' 'FLOWVALUE PLOTS' n * 1000 % ms '/s'
    address 'FPAINT.1'
    call watermark
    call step 'FPaint: watermark on the spirograph'
    spic = folder'SPIRO'run'.IMG'
    'SAVE' spic
    if rc > 0 then call fail 'FPaint could not save' spic
    'CLOSE FORCE'
    call step 'FPaint: save as IMG'

    /* 9: into the document */
    address 'EDWORD.1'
    'PICTURE' spic
    if rc > 0 then call fail 'EdWord could not insert' spic
    'PICTURESIZE 45'
    'PICTUREPOS 140 30'
    'PICTUREWRAP SHAPE'
    call step 'EdWord: insert the spirograph'

    /* 10: saved and closed */
    doc = folder'DOC'run'.EWR'
    'SAVEAS' doc
    if rc > 0 then call fail 'EdWord could not save' doc
    'CLOSE'
    call step 'EdWord: save and close'

    address 'FBENCH.1' 'FLOWSTOP'
    say 'Run' run':' result 'ms ('n 'pixels)'
    if taskman then do
        address 'TASKMAN.1' 'CPU'
        parse var result total .
        address 'FBENCH.1' 'FLOWVALUE RUNCPU' total '%'
    end
end

/* ---- 11: EdWord's CPU use ------------------------------------------- */
address 'FBENCH.1'
if taskman then do
    address 'TASKMAN.1' 'UNWATCH EDWORD'
    parse var result samples avg peak all .
    address 'TASKMAN.1' 'RATE' oldrate
    'FLOWVALUE EDCPU' avg '%'
    'FLOWVALUE EDPEAK' peak '%'
    'FLOWVALUE ALLCPU' all '%'
    'FLOWNOTE TaskMan sampled EdWord' samples 'times (every 250 ms): average' avg'%, peak' peak'%.'
end
else 'FLOWNOTE TaskMan had no CPU figures on this system.'

/* ---- 12: the report ----------------------------------------------------- */
'FLOWNOTE' pixels 'spirograph pixels in all, each a PLOT command from the script to FPaint.'
'FLOWNOTE Picture converted by FView:' pic
'FLOWNOTE Documents, pictures and this report are in' folder
'FLOWNOTE Run by RX WORKFLOW (STREX) with' fbver
'FLOWINFO'
parse var result nruns fmin favg fmax .
'FLOWREPORT' folder'WORKFLOW.PDF'
pdf = rc
'FLOWREPORT' folder'WORKFLOW.TXT'
say nruns 'runs: fastest' fmin 'ms, average' favg 'ms, slowest' fmax 'ms.'
if pdf = 0 then say 'Report:' folder'WORKFLOW.PDF (and WORKFLOW.TXT)'
else say 'Report:' folder'WORKFLOW.TXT'
exit 0

/* ======================================================================= */

/* a program's port, starting the program if need be; 1 if it is there */
start: procedure expose prog.
parse arg name
port = name'.1'
if show('P', port) then return 1
say 'Starting' prog.name '...'
address command 'RUN' prog.name
if rc > 0 then do
    say 'Could not start' prog.name '- change the path at the top of WORKFLOW.REX.'
    return 0
end
do 30 while ~show('P', port); call delay 50; end
if show('P', port) then return 1
say name 'did not open its port' port '(is REXXD running?).'
return 0

/* the step since the last mark, for Fbench; returns its ms */
step: procedure
parse arg what
address 'FBENCH.1' 'FLOWSTEP' what
return result

fail:
parse arg why
say why
address 'FBENCH.1' 'FLOWNOTE Stopped in run' run':' why
address 'FBENCH.1' 'FLOWREPORT' folder'WORKFLOW.TXT'
exit 10

spiro_set: procedure expose spiros
parse arg k
s = spiros
do k - 1; parse var s . ';' s; end
parse var s set ';' .
return set

/* FPaint's colours for a run: black, and fifteen shades of one hue */
palette:
parse arg hue
'RGB 0 0 0 0'
do c = 1 to 15
    v = 80 + c * 11
    select
        when hue // 3 = 1 then 'RGB' c v 255 - c * 8 255
        when hue // 3 = 2 then 'RGB' c 255 v 60 + c * 6
        otherwise 'RGB' c 90 + c * 6 255 v
    end
end
'CLEAR 0'
return

/* the spirograph of ring R, wheel r, pen d in a size x size picture, a
   turn of the wheel in each colour, one PLOT per pixel; returns how many */
spiro: procedure
parse arg bigr, smallr, pend, size
numeric digits 12
g = gcd(bigr, smallr)
turns = smallr % g                      /* turns round the ring until it closes */
steps = 360                             /* points per turn */
a = 2 * pi() / steps
k = (bigr - smallr) / smallr
parse value sincos(a) with sa ca
parse value sincos(k * a) with sb cb
ux = 1; uy = 0; vx = 1; vy = 0          /* (cos t, sin t) and (cos kt, sin kt) */
scale = (size / 2 - 2) / (bigr - smallr + pend)
c = size / 2
n = 0
do turn = 1 to turns
    'PEN' 1 + (turn - 1) * 3 // 15
    do i = 1 to steps
        x = c + scale * ((bigr - smallr) * ux + pend * vx)
        y = c + scale * ((bigr - smallr) * uy - pend * vy)
        'PLOT' format(x,, 0) format(y,, 0)
        n = n + 1
        t = ux * ca - uy * sa; uy = ux * sa + uy * ca; ux = t
        t = vx * cb - vy * sb; vy = vx * sb + vy * cb; vx = t
    end
end
return n

/* the watermark, bottom right in FPaint's picture: in its lightest
   colour, every other pixel so the picture shows through */
watermark:
'INFO'
parse var result pw ph .
'NEAREST 255 255 255'
'PEN' result
'TEXTSIZE' mark
if rc > 0 then call fail 'FPaint could not write the watermark'
parse var result tw th .
'TEXT' pw - tw - 3 ph - th - 2 'STIPPLE' mark
return

/* a picture for FView when none was given: circles and boxes in FPaint */
source_picture:
parse arg out
address 'FPAINT.1'
'NEW 320 200 16'
'RGB 0 20 20 60'
do c = 1 to 15; 'RGB' c c * 16 255 - c * 12 128 + c * 8; end
'CLEAR 0'
do c = 15 to 1 by -1
    'PEN' c
    'CIRCLE 160 100' c * 6 'FILL'
end
do c = 1 to 8
    'PEN' 16 - c
    'BOX' c * 12 c * 8 320 - c * 12 200 - c * 8
end
'SAVE' out
'CLOSE FORCE'
return

gcd: procedure
parse arg a, b
do while b > 0; parse value b a // b with a b; end
return a

pi: return 3.14159265358979

/* "sine cosine" of x radians, from their series (ARexx has no SIN/COS) */
sincos: procedure
parse arg x
numeric digits 12
x = x // (2 * pi())
s = x; c = 1; ts = x; tc = 1
do i = 1 to 14
    ts = -ts * x * x / ((2 * i) * (2 * i + 1))
    tc = -tc * x * x / ((2 * i - 1) * (2 * i))
    s = s + ts; c = c + tc
end
return s c
