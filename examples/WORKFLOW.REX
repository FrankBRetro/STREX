/* WORKFLOW.REX - STREX proof of concept: five programs working together,
   timed by Fbench, with EdWord's CPU and memory use sampled by TaskMan.
   Run with RX.PRG, it shows its progress in RX's window.

     RX WORKFLOW [runs] [picture] [folder]

   runs     how many times the workflow is repeated (default 1)
   picture  a picture for FView to convert (any it reads: GIF, PNG,
            JPEG, IFF, IMG, Degas...); without one, or with -, FPaint
            draws one
   folder   where the files go (default C:\STREXPOC\)

   1  starts Fbench (if it isn't running) to time the steps
   2  starts EdWord, FView, FPaint and TaskMan
   then, each run:
   3  EdWord: a new document with a heading and some paragraphs of text
      (put in with one TEXT command)
   4  FView: opens the picture
   5  FView: converts it (half the size, 16 colours)
   6  FView: exports it to an IMG file
      FPaint: opens it and puts a text watermark on it
   7  EdWord: inserts that picture into the document
   8  FPaint: a spirograph, worked out here in REXX and plotted a
      pixel at a time (one PLOT command each), with the watermark too,
      saved as an IMG
   9  EdWord: inserts the spirograph
   10 EdWord: saves and closes the document; the last run's document
      is printed first (PRINT NOW LOW: with XGDOS, a numbered PDF file)
   and after the last run:
   11 TaskMan: EdWord's CPU and memory use over the whole workflow, and
      all the memory in use (TaskMan's windows are iconified meanwhile)
   12 Fbench: the report, as PDF and text
   13 the programs the script started are quit, but FView, which opens
      the report (the PDF) to be read

   When memory gets tight (less than lowmem free), FView and FPaint are
   quit after each use and started again when they're next needed.

   Needs STREX's REXXD running under MultiTOS, XaAES, MagiC or Geneva.
   Change the paths below to where the programs are.                    */

prog.FBENCH  = 'C:\APPS\FBENCH\FBENCH.PRG'
prog.EDWORD  = 'C:\APPS\EDWORD\EDWORD.PRG'
prog.FVIEW   = 'C:\APPS\FVIEW\FVIEW.PRG'
prog.FPAINT  = 'C:\APPS\FPAINT\FPAINT.PRG'
prog.TASKMAN = 'C:\APPS\TASKMAN\TASKMAN.APP'
spiros = '96 60 54;105 30 50;75 45 40;80 50 60;100 40 30'   /* ring, wheel, pen */
mark = 'STREX'                                              /* the watermark */
lowmem = 1024 * 1024        /* less free than this: FView, FPaint quit after use */
rate = 1000                 /* TaskMan samples every second meanwhile */
logview = 'SHOW'            /* RX.PRG's window: SHOW (bar and log), BAR or HIDE */
prtdpi = 'LOW'              /* the print: LOW (the screen's, quickest), a dpi, or 0 (the printer's) */

parse arg runs pic folder .
if runs = '' then runs = 1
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
call rxwindow logview                           /* nothing under RX.TTP */
logf = 'WFLOG'                                  /* the log: STREXPOC\WORKFLOW.LOG */
if ~open(logf, folder'WORKFLOW.LOG', 'W') then logf = ''
call log 'STREX workflow proof of concept,' runs 'runs, files in' folder
done = 0; total = runs * 11 + 3                 /* steps, for PROGRESS() */
tight = 0
started. = 0                                    /* the programs this script started */
call progress 0, total, 'Starting the programs'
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
'LABEL RUNMEM Memory in use at the end of each run (TaskMan)'
'LABEL EDMEM EdWord memory, average (TaskMan)'
'LABEL EDMEMPEAK EdWord memory, highest sample (TaskMan)'
'LABEL ALLMEM All memory in use, average (TaskMan)'
'LABEL ALLMEMPEAK All memory in use, highest sample (TaskMan)'
address 'TASKMAN.1'
'RATE'; oldrate = result
'RATE' rate                             /* not too often: it costs time too */
'WATCH EDWORD'
taskman = (rc = 0)
if ~taskman then say 'TaskMan has no CPU figures here: going on without them.'
'ICONIFY'                               /* its windows out of the way meanwhile */

address 'FPAINT.1' 'FONTSIZE 8'         /* the watermark's size */

/* the picture for FView: one drawn in FPaint if none was given */
if pic = '' then do
    pic = folder'SOURCE.IFF'
    call source_picture pic
end
done = 1; call progress done, total, 'Ready'

/* ---- the runs -------------------------------------------------------- */
pixels = 0
nl = '0a'x
body = 'This document was written by a script running in STREX, the',
       'Atari''s ARexx. Each run, EdWord starts a new document and takes',
       'all of this text in a single command; FView opens a picture, makes',
       'it half the size in sixteen colours and saves it as a GEM IMG file;',
       'FPaint puts a watermark on it, then draws a spirograph one PLOT',
       'command at a time; and EdWord places both pictures on the page',
       'before the document is saved.' || nl ||,
       'Fbench times every step and writes the report at the end. TaskMan',
       'watches EdWord all the while, sampling its processor time and its',
       'memory, and all the memory in use, so the report shows what the',
       'whole workflow cost the machine. When memory runs short, FView and',
       'FPaint are quit after each use and started again when needed.' || nl
do run = 1 to runs
    call log 'Run' run 'of' runs
    address 'FBENCH.1' 'FLOWSTART'
    if ~tight then do                           /* sticks once it's tight */
        tight = storage() < lowmem
        if tight then do
            call log 'Memory is tight ('storage() % 1024 'KB free): FView and FPaint will be quit after each use.'
            address 'FBENCH.1' 'FLOWNOTE From run' run 'memory was tight ('storage() % 1024 'KB free):',
                'FView and FPaint were quit after each use and started again when needed (in the step times).'
        end
    end

    /* 3: a new document with a heading and some text, all in one go */
    call doing 'EdWord: new document with text'
    address 'EDWORD.1'
    'NEW'
    'FONTSIZE 18'
    'TEXT STREX workflow test, run' run 'of' runs || nl
    'FONTSIZE 14'
    'TEXT' body || date() time() || nl
    call step 'EdWord: new document with text'

    /* 4 and 5: FView opens and converts the picture */
    call doing 'FView: open the picture'
    call need 'FVIEW'
    address 'FVIEW.1'
    'OPEN' pic
    if rc > 0 then call fail 'FView could not open' pic
    fvwin = result
    call step 'FView: open the picture'
    call doing 'FView: convert (50%, 16 colours)'
    'RESIZE 50% SMOOTH'
    if rc > 0 then call fail 'FView could not resize the picture'
    'REDUCE 16'
    if rc > 0 then call fail 'FView could not reduce the colours'
    call step 'FView: convert (50%, 16 colours)'

    /* 6: exported to a file */
    call doing 'FView: export as IMG'
    fvpic = folder'FVPIC'run'.IMG'
    'SAVE' fvpic
    if rc > 0 then call fail 'FView could not save' fvpic
    'CLOSE'
    call done_with 'FVIEW'
    call step 'FView: export as IMG'

    /* ... on to FPaint for a watermark */
    call doing 'FPaint: watermark on the FView picture'
    call need 'FPAINT'
    address 'FPAINT.1'
    'OPEN' fvpic
    if rc > 0 then call fail 'FPaint could not open' fvpic
    call watermark
    'SAVE' fvpic
    if rc > 0 then call fail 'FPaint could not save' fvpic
    'CLOSE FORCE'
    call step 'FPaint: watermark on the FView picture'

    /* 7: into the document */
    call doing 'EdWord: insert the FView picture'
    address 'EDWORD.1'
    'PICTURE' fvpic
    if rc > 0 then call fail 'EdWord could not insert' fvpic
    'PICTURESIZE 70'
    'PICTUREWRAP BOX'
    call step 'EdWord: insert the FView picture'

    /* 8: a spirograph in FPaint */
    call doing 'FPaint: spirograph, a PLOT for each pixel'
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
    call doing 'FPaint: watermark on the spirograph'
    address 'FPAINT.1'
    call watermark
    call step 'FPaint: watermark on the spirograph'
    call doing 'FPaint: save as IMG'
    spic = folder'SPIRO'run'.IMG'
    'SAVE' spic
    if rc > 0 then call fail 'FPaint could not save' spic
    'CLOSE FORCE'
    call done_with 'FPAINT'
    call step 'FPaint: save as IMG'

    /* 9: into the document */
    call doing 'EdWord: insert the spirograph'
    address 'EDWORD.1'
    'PICTURE' spic
    if rc > 0 then call fail 'EdWord could not insert' spic
    'PICTURESIZE 45'
    'PICTUREPOS 140 30'
    'PICTUREWRAP SHAPE'
    call step 'EdWord: insert the spirograph'

    /* 10: saved and closed */
    if run = runs then call doing 'EdWord: save'
    else call doing 'EdWord: save and close'
    doc = folder'DOC'run'.EWR'
    'SAVEAS' doc
    if rc > 0 then call fail 'EdWord could not save' doc
    if run = runs then do                       /* the final document, printed */
        call step 'EdWord: save'
        call doing 'EdWord: print the final document'
        'PRINT NOW' prtdpi
        if rc > 0 then do
            call log 'EdWord could not print (is there a GDOS printer?): going on.'
            address 'FBENCH.1' 'FLOWNOTE EdWord could not print the final document (no GDOS printer?).'
            address 'EDWORD.1'
        end
        else address 'FBENCH.1' 'FLOWNOTE The final document,' doc', was printed (PRINT NOW' prtdpi').'
        address 'EDWORD.1'
        'CLOSE'
        call step 'EdWord: print the final document, and close'
    end
    else do
        'CLOSE'
        call step 'EdWord: save and close'
    end

    address 'FBENCH.1' 'FLOWSTOP'
    call log 'Run' run':' result 'ms ('n 'pixels)'
    if taskman then do
        address 'TASKMAN.1' 'CPU'
        parse var result cpu .
        address 'FBENCH.1' 'FLOWVALUE RUNCPU' cpu '%'
    end
    address 'TASKMAN.1' 'MEM'
    if rc = 0 then do
        parse var result used .
        address 'FBENCH.1' 'FLOWVALUE RUNMEM' used '%'
    end
end
call progress total - 1, total, 'Fbench: writing the report ...'
call log 'Fbench: writing the report ...'

/* ---- 11: EdWord's CPU use ------------------------------------------- */
address 'FBENCH.1'
if taskman then do
    address 'TASKMAN.1' 'UNWATCH EDWORD'
    parse var result samples avg peak all mavg mpeak uavg upeak .
    address 'TASKMAN.1' 'RATE' oldrate
    'FLOWVALUE EDCPU' avg '%'
    'FLOWVALUE EDPEAK' peak '%'
    'FLOWVALUE ALLCPU' all '%'
    'FLOWNOTE TaskMan sampled EdWord' samples 'times (every' rate 'ms): CPU average' avg'%, peak' peak'%.'
    if upeak <> '' then do                      /* TaskMan 1.2 and later */
        'FLOWVALUE EDMEM' mavg 'KB'
        'FLOWVALUE EDMEMPEAK' mpeak 'KB'
        'FLOWVALUE ALLMEM' uavg '%'
        'FLOWVALUE ALLMEMPEAK' upeak '%'
        'FLOWNOTE EdWord used' mavg 'KB of memory on average, at most' mpeak 'KB; all memory in use:',
            uavg'% on average, at most' upeak'%.'
    end
end
else 'FLOWNOTE TaskMan had no CPU figures on this system.'
address 'TASKMAN.1' 'UNICONIFY'         /* its windows back */
address 'FBENCH.1'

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
call log nruns 'runs: fastest' fmin 'ms, average' favg 'ms, slowest' fmax 'ms.'
if pdf = 0 then call log 'Report:' folder'WORKFLOW.PDF (and WORKFLOW.TXT)'
else call log 'Report:' folder'WORKFLOW.TXT'

/* ---- 13: tidy up, and the report on the screen --------------------------- */
call progress total, total, 'Done: the report in FView'
call log 'Closing the programs the script started'
if started.TASKMAN then address 'TASKMAN.1' 'QUIT'
if started.FPAINT then address 'FPAINT.1' 'QUIT FORCE'
if started.EDWORD then address 'EDWORD.1' 'QUIT FORCE'
if started.FBENCH then address 'FBENCH.1' 'QUIT'
report = folder'WORKFLOW.TXT'
if pdf = 0 then report = folder'WORKFLOW.PDF'
call need 'FVIEW'
address 'FVIEW.1'
'OPEN' report
if rc = 0 then 'ACTIVATE'
else call log 'FView could not open' report
if logf <> '' then call close logf
exit 0

/* ======================================================================= */

/* a program's port, starting the program if need be; 1 if it is there */
start: procedure expose prog. logf started.
parse arg name
port = name'.1'
if show('P', port) then return 1
call log 'Starting' prog.name '...'
address command 'RUN' prog.name
if rc > 0 then do
    call log 'Could not start' prog.name '- change the path at the top of WORKFLOW.REX.'
    return 0
end
do 30 while ~show('P', port); call delay 50; end
if show('P', port) then do
    started.name = 1
    return 1
end
call log name 'did not open its port' port '(is REXXD running?).'
return 0

/* the step since the last mark, for Fbench; returns its ms */
step: procedure expose done total run runs logf
parse arg what
address 'FBENCH.1' 'FLOWSTEP' what
ms = result
done = done + 1
call progress done, total, 'Run' run 'of' runs':' what '- done'
call log '      done in' ms 'ms'
return ms

/* what's being done now: the program doing it to the front, to be
   watched, and the step on RX.PRG's bar (its window stays on top, over
   that program's) and in the log */
doing: procedure expose done total run runs logf
parse arg what
parse var what who ':' .
select
    when who = 'EdWord' then address 'EDWORD.1' 'ACTIVATE'
    when who = 'FView' then address 'FVIEW.1' 'ACTIVATE'
    when who = 'FPaint' then address 'FPAINT.1' 'ACTIVATE'
    otherwise nop
end
call progress done, total, 'Run' run 'of' runs':' what '...'
call log '  ' what '...'
return

/* a line in RX's window (or console) and in WORKFLOW.LOG, with the time */
log: procedure expose logf
parse arg line
line = time() line
say line
if logf <> '' then call writeln logf, line
return

/* FView or FPaint for the next step: started again if it was quit */
need: procedure expose prog. logf started.
parse arg name
if ~start(name) then call fail name 'would not start again'
if name = 'FPAINT' then address 'FPAINT.1' 'FONTSIZE 8'   /* the watermark's */
return

/* when memory is tight, FView or FPaint goes once its step is over */
done_with: procedure expose tight
parse arg name
if ~tight then return
if name = 'FPAINT' then address 'FPAINT.1' 'QUIT FORCE'
else address 'FVIEW.1' 'QUIT'
do 30 while show('P', name'.1'); call delay 10; end
return

fail:
parse arg why
call log 'Stopped:' why
address 'FBENCH.1' 'FLOWNOTE Stopped in run' run':' why
address 'FBENCH.1' 'FLOWREPORT' folder'WORKFLOW.TXT'
address 'TASKMAN.1' 'UNICONIFY'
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
