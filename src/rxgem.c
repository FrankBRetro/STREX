/*
 * STREX - rxgem.c: RX.PRG's window (RX as a GEM program).  The script's
 * output (SAY, TRACE, error messages) scrolls in a GEM window under a progress bar; PULL and
 * other console reads ask in a small dialog.  The bar shows what the
 * script last gave PROGRESS(done, total, text), or, until it does, the
 * line it has reached.  The window opens along the bottom of the screen
 * and stays on top while the script runs (it comes back to the front at
 * each new stage, and twice a second if it has been covered), so it can
 * be watched over the programs the script drives.  The window's closer (or Control-C in it) stops
 * the script, as Control-C does for RX.TTP.  When the script ends the
 * window stays open with its return code until it is closed (RX -q:
 * closes by itself when the script ends).
 *
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 */
#if defined(__MINT__) && defined(RX_GEM)
#include <string.h>
#include <gem.h>
#include <mint/osbind.h>
#include "rexx.h"
#include "rexxst.h"

#define NLINES  160             /* output lines kept                    */
#define LINEW   120             /* characters kept per line             */
#define COLS    64              /* the window's first width, in chars   */
#define ROWS    8               /* ...and output lines                  */
#define KIND    (NAME | CLOSER | MOVER | SIZER | FULLER)

static RxSession *ses;
static short apid = -1, vh = -1, wh = -1;
static short cw = 8, ch = 16;           /* character cell               */
static short barcol = 1;                /* the bar's colour             */
static GRECT desk, work;
static int fulled;

static char lines[NLINES][LINEW + 1];
static int first, nl;                   /* oldest line, lines in use    */
static int col;                         /* characters in the last line  */

static long pdone, ptotal, line_now, line_all;
static int have_progress;
static char ptext[72];
static char title[48];

static int dirty_text, dirty_bar, quit, finished, quiet;
static int mode;                        /* 0 bar and log, 1 bar, 2 hidden    */
static GRECT shown;                     /* where it was, while hidden        */
static long last_draw, last_top, polls;

/* ---- small helpers -------------------------------------------------- */

static char *lcat(char *d, long v)      /* append a number */
{
    char t[12];
    int n = 0;
    if (v < 0) { *d++ = '-'; v = -v; }
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
    while (n) *d++ = t[--n];
    *d = 0;
    return d;
}

static char *scat(char *d, const char *s, long max)
{
    while (*s && max-- > 0) *d++ = *s++;
    *d = 0;
    return d;
}

static char *line_at(int k) { return lines[(first + k) % NLINES]; }

static void new_line(void)
{
    if (nl < NLINES) nl++;
    else first = (first + 1) % NLINES;
    line_at(nl - 1)[0] = 0;
    col = 0;
}

/* ---- drawing ---------------------------------------------------------- */

static short bar_h(void) { return (short)(2 * ch + 12); }

static void fill_rect(short x, short y, short w, short h, short colour)
{
    short p[4];
    if (w <= 0 || h <= 0) return;
    p[0] = x; p[1] = y; p[2] = (short)(x + w - 1); p[3] = (short)(y + h - 1);
    vsf_interior(vh, FIS_SOLID);
    vsf_color(vh, colour);
    vsf_perimeter(vh, 0);
    vr_recfl(vh, p);
}

static void frame(short x, short y, short w, short h)
{
    short p[10];
    p[0] = x; p[1] = y; p[2] = (short)(x + w - 1); p[3] = y;
    p[4] = p[2]; p[5] = (short)(y + h - 1); p[6] = x; p[7] = p[5];
    p[8] = x; p[9] = y;
    vsl_color(vh, 1);
    v_pline(vh, 5, p);
}

static void text(short x, short y, const char *s)
{
    if (*s) v_gtext(vh, x, y, (char *)s);
}

/* everything in the work area, clipped to clip */
static void paint(const GRECT *clip)
{
    short p[4], y, bx, bw, bh, rows, k, from;
    long pc;
    char buf[100], *e;

    p[0] = clip->g_x; p[1] = clip->g_y;
    p[2] = (short)(clip->g_x + clip->g_w - 1); p[3] = (short)(clip->g_y + clip->g_h - 1);
    vs_clip(vh, 1, p);

    /* the bar: what the script is doing, then how far it has got */
    bh = bar_h();
    fill_rect(work.g_x, work.g_y, work.g_w, bh, 0);
    if (have_progress) {
        pc = ptotal > 0 ? (pdone > 2000000L ? pdone / (ptotal / 100 + 1) : pdone * 100 / ptotal) : 0;
        if (pc > 100) pc = 100;
        e = lcat(buf, pc);
        e = scat(e, "%  ", 4);
        scat(e, ptext, (long)sizeof(ptext));
    } else {
        pc = line_all > 0 ? line_now * 100 / line_all : 0;
        if (pc > 100) pc = 100;
        e = scat(buf, finished ? "Line " : "Running: line ", 20);
        e = lcat(e, line_now);
        e = scat(e, " of ", 4);
        lcat(e, line_all);
    }
    text((short)(work.g_x + cw / 2), (short)(work.g_y + 3), buf);
    bx = (short)(work.g_x + cw / 2);
    bw = (short)(work.g_w - cw);
    y = (short)(work.g_y + ch + 6);
    frame(bx, y, bw, ch);
    fill_rect((short)(bx + 1), (short)(y + 1), (short)((long)(bw - 2) * pc / 100), (short)(ch - 2), barcol);
    fill_rect((short)(bx + 1 + (long)(bw - 2) * pc / 100), (short)(y + 1),
              (short)(bw - 2 - (long)(bw - 2) * pc / 100), (short)(ch - 2), 0);

    /* a rule, then the last lines of output that fit */
    fill_rect(work.g_x, (short)(work.g_y + bh), work.g_w, 1, 1);
    y = (short)(work.g_y + bh + 1);
    fill_rect(work.g_x, y, work.g_w, (short)(work.g_h - bh - 1), 0);
    rows = (short)((work.g_h - bh - 4) / ch);
    from = (short)(nl > rows ? nl - rows : 0);
    for (k = from; k < nl; k++) {
        text((short)(work.g_x + cw / 2), (short)(y + 2 + (k - from) * ch), line_at(k));
    }
    vs_clip(vh, 0, p);
}

/* the window's visible rectangles within area */
static void draw(const GRECT *area)
{
    GRECT r, a = *area;
    if (wh < 0 || mode == 2) return;
    if (!rc_intersect(&work, &a)) return;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, 0);
    wind_get(wh, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w > 0 && r.g_h > 0) {
        if (rc_intersect(&a, &r) && rc_intersect(&desk, &r)) paint(&r);
        wind_get(wh, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    graf_mouse(M_ON, 0);
    wind_update(END_UPDATE);
}

/* back on top, if another window has covered it (the script running) */
static void keep_top(int now)
{
    short h, d;
    if (wh < 0 || finished || mode == 2) return;
    /* all done (PROGRESS(n, n)): the script may want something else in
     * front now, a report, say */
    if (!now && have_progress && ptotal > 0 && pdone >= ptotal) return;
    if (!now && plat_ms() - last_top < 500) return;
    last_top = plat_ms();
    wind_get(0, WF_TOP, &h, &d, &d, &d);
    if (h != wh) wind_set(wh, WF_TOP, 0, 0, 0, 0);
}

static void flush(void)
{
    if (!dirty_text && !dirty_bar) return;
    if (dirty_text) draw(&work);
    else {
        GRECT b;
        b.g_x = work.g_x; b.g_y = work.g_y; b.g_w = work.g_w; b.g_h = bar_h();
        draw(&b);
    }
    dirty_text = dirty_bar = 0;
    last_draw = plat_ms();
}

static void set_work(void)
{
    wind_get(wh, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
}

/* ---- messages -------------------------------------------------------- */

static void message(short *m)
{
    GRECT r;
    short mw, mh, d;

    if (m[0] == AP_TERM) { ses->brk[0] = 1; quit = 1; return; }
    if (m[3] != wh) return;
    switch (m[0]) {
    case WM_REDRAW:
        r.g_x = m[4]; r.g_y = m[5]; r.g_w = m[6]; r.g_h = m[7];
        draw(&r);
        break;
    case WM_TOPPED:
        wind_set(wh, WF_TOP, 0, 0, 0, 0);
        break;
    case WM_CLOSED:                     /* stop the script, and go */
        ses->brk[0] = 1;
        quit = 1;
        break;
    case WM_FULLED:
        if (fulled) wind_get(wh, WF_PREVXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
        else wind_get(wh, WF_FULLXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
        fulled = !fulled;
        wind_set(wh, WF_CURRXYWH, r.g_x, r.g_y, r.g_w, r.g_h);
        set_work();
        draw(&work);
        break;
    case WM_SIZED:
    case WM_MOVED:
        wind_calc(WC_BORDER, KIND, 0, 0, (short)(24 * cw), (short)(bar_h() + 3 * ch), &d, &d, &mw, &mh);
        wind_set(wh, WF_CURRXYWH, m[4], m[5], m[6] < mw ? mw : m[6], m[7] < mh ? mh : m[7]);
        fulled = 0;
        set_work();
        if (m[0] == WM_SIZED) draw(&work);
        break;
    }
}

static void key(short k)
{
    if ((k & 0xff) == 3) ses->brk[0] = 1;              /* Control-C */
    else if (finished && ((k & 0xff) == 13 || (k & 0xff) == 27 || k == 0x6100))
        quit = 1;                                      /* Return, Esc, Undo */
}

/* events for up to ms (0: just what's waiting; <0: until one comes) */
static void events(long ms)
{
    short m[8], d, k, ev;
    do {
        ev = evnt_multi(MU_MESAG | MU_KEYBD | (ms >= 0 ? MU_TIMER : 0),
                        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                        m, ms > 0 ? ms : 0L, &d, &d, &d, &d, &k, &d);
        if (ev & MU_MESAG) message(m);
        if (ev & MU_KEYBD) key(k);
        ms = 0;
    } while ((ev & (MU_MESAG | MU_KEYBD)) && !quit);
}

/* ---- the interpreter's hooks ------------------------------------------ */

static long con_out(const char *p, long n)
{
    long i;
    for (i = 0; i < n; i++) {
        char c = p[i];
        if (!nl) new_line();
        if (c == '\n') new_line();
        else if (c == '\r') ;
        else if (c == '\t') {
            do { if (col < LINEW) line_at(nl - 1)[col++] = ' '; } while (col % 8 && col < LINEW);
            line_at(nl - 1)[col] = 0;
        } else if (col < LINEW) {
            line_at(nl - 1)[col++] = (unsigned char)c < ' ' ? '.' : c;
            line_at(nl - 1)[col] = 0;
        }
    }
    dirty_text = 1;
    if (plat_ms() - last_draw > 250) flush();
    return n;
}

/* a line typed in a small dialog: prompt above, up to 50 characters */
static void ask_line(const char *prompt, char *answer)
{
    static char tmpl[] = "__________________________________________________";
    static char valid[] = "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX";
    char pr[52];
    TEDINFO ted;
    OBJECT t[4];
    short x, y, w, h;

    pr[0] = 0;
    scat(pr, prompt, 50);
    answer[0] = 0;
    memset(&ted, 0, sizeof ted);
    ted.te_ptext = answer; ted.te_ptmplt = tmpl; ted.te_pvalid = valid;
    ted.te_font = IBM; ted.te_just = TE_LEFT; ted.te_color = 0x1180;
    ted.te_txtlen = 51; ted.te_tmplen = 51;
    memset(t, 0, sizeof t);
    t[0].ob_next = -1; t[0].ob_head = 1; t[0].ob_tail = 3; t[0].ob_type = G_BOX;
    t[0].ob_state = OS_OUTLINED; t[0].ob_spec.index = 0x21100L;
    t[0].ob_width = (short)(54 * cw); t[0].ob_height = (short)(7 * ch);
    t[1].ob_next = 2; t[1].ob_head = t[1].ob_tail = -1; t[1].ob_type = G_STRING;
    t[1].ob_spec.free_string = pr;
    t[1].ob_x = (short)(2 * cw); t[1].ob_y = ch; t[1].ob_width = (short)(50 * cw); t[1].ob_height = ch;
    t[2].ob_next = 3; t[2].ob_head = t[2].ob_tail = -1; t[2].ob_type = G_FTEXT;
    t[2].ob_flags = OF_EDITABLE; t[2].ob_spec.tedinfo = &ted;
    t[2].ob_x = (short)(2 * cw); t[2].ob_y = (short)(3 * ch); t[2].ob_width = (short)(50 * cw); t[2].ob_height = ch;
    t[3].ob_next = 0; t[3].ob_head = t[3].ob_tail = -1; t[3].ob_type = G_BUTTON;
    t[3].ob_flags = OF_SELECTABLE | OF_DEFAULT | OF_EXIT | OF_LASTOB;
    t[3].ob_spec.free_string = "OK";
    t[3].ob_x = (short)(44 * cw); t[3].ob_y = (short)(5 * ch); t[3].ob_width = (short)(8 * cw); t[3].ob_height = ch;
    form_center(t, &x, &y, &w, &h);
    wind_update(BEG_UPDATE);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
    objc_draw(t, 0, 8, x, y, w, h);
    form_do(t, 2);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
    wind_update(END_UPDATE);
}

/* a line for PULL: the dialog, with the last line of output (the
 * question, usually) above the field */
static long con_in(char *buf, long size)
{
    char answer[52], prompt[52];
    short k;
    long n;

    flush();
    prompt[0] = 0;
    for (k = (short)(nl - 1); k >= 0 && !prompt[0]; k--) scat(prompt, line_at(k), 50);
    if (!prompt[0]) scat(prompt, "The script asks:", 50);
    ask_line(prompt, answer);
    n = (long)strlen(answer);
    if (n > size - 2) n = size - 2;
    memcpy(buf, answer, (size_t)n);
    buf[n++] = '\n';
    con_out(buf, n);                    /* the answer shows in the output */
    return n;
}

/* RX.PRG with no command line: a script from the file selector (in the
 * current folder, RX's own when the desktop started it), then its
 * arguments in a dialog.  1 chosen, 0 cancelled. */
int rxg_choose(char *path, long size, char *args, long asize)
{
    char dir[256], file[16], answer[52];
    short button = 0, ok;
    long n;
    char *e;

    if (wh < 0) return 0;
    dir[0] = (char)('A' + Dgetdrv());
    dir[1] = ':';
    if (Dgetpath(dir + 2, 0) < 0) dir[2] = 0;
    n = (long)strlen(dir);
    if (n < 3 || dir[n - 1] != '\\') dir[n++] = '\\';
    scat(dir + n, "*.REX", 6);
    file[0] = 0;
    if (aes_global[0] >= 0x0140)
        ok = fsel_exinput(dir, file, &button, "Which script should RX run?");
    else
        ok = fsel_input(dir, file, &button);
    if (!ok || !button || !file[0]) return 0;
    e = dir + strlen(dir);
    while (e > dir && e[-1] != '\\' && e[-1] != ':') e--;     /* the folder */
    *e = 0;
    if ((long)(strlen(dir) + strlen(file)) >= size) return 0;
    scat(scat(path, dir, size), file, 16);
    ask_line("Arguments for the script (or none):", answer);
    args[0] = 0;
    scat(args, answer, asize - 1);
    /* the title: the script's name */
    e = title;
    e = scat(e, " RX: ", 5);
    scat(scat(e, file, 16), " ", 1);
    wind_set_str(wh, WF_NAME, title);
    events(0);
    return 1;
}

static void wait_ms(long ms)            /* DELAY(): wait, still answering */
{
    long end = plat_ms() + ms;
    flush();
    while (!ses->brk[0] && !quit) {
        long left = end - plat_ms();
        if (left <= 0) break;
        events(left > 100 ? 100 : left);
    }
}

static void poll(RxSession *s, long line, long lines_all)
{
    (void)s;
    if (!have_progress && (line != line_now || lines_all != line_all)) dirty_bar = 1;
    line_now = line;
    line_all = lines_all;
    if (++polls & 63) return;           /* the clock is a Supexec() away */
    if (plat_ms() - last_draw > 200) flush();
    keep_top(0);
    events(0);
}

static void progress(RxSession *s, long done, long total, const char *t, long tlen)
{
    (void)s;
    have_progress = 1;
    pdone = done;
    ptotal = total;
    if (t) {
        if (tlen > (long)sizeof(ptext) - 1) tlen = (long)sizeof(ptext) - 1;
        if (memcmp(ptext, t, (size_t)tlen) || ptext[tlen]) {
            /* a new stage: the window to the front, where it can be
             * seen over the programs the script is driving */
            keep_top(1);
            dirty_text = 1;
        }
        memcpy(ptext, t, (size_t)tlen);
        ptext[tlen] = 0;
    }
    dirty_bar = 1;
    if (plat_ms() - last_draw > 100) flush();
}

/* RXWINDOW(): the bar and the log, the bar alone, or no window; the
 * window keeps its bottom edge where it was */
static void set_size(int rows)
{
    GRECT c;
    short d, w, h;
    wind_get(wh, WF_CURRXYWH, &c.g_x, &c.g_y, &c.g_w, &c.g_h);
    wind_calc(WC_BORDER, KIND, 0, 0, work.g_w, (short)(bar_h() + (rows ? 4 + rows * ch : 0)), &d, &d, &w, &h);
    wind_set(wh, WF_CURRXYWH, c.g_x, (short)(c.g_y + c.g_h - h), c.g_w, h);
    set_work();
    fulled = 0;
}

static const char *win_mode(RxSession *s, const char *m)
{
    static const char *const names[] = { "SHOW", "BAR", "HIDE" };
    int was = mode, want;
    (void)s;
    if (!m || wh < 0) return names[was];
    want = !strcmp(m, "HIDE") ? 2 : !strcmp(m, "BAR") ? 1 : 0;
    if (want == was) return names[was];
    if (was == 2) {                     /* back from hidden */
        wind_open(wh, shown.g_x, shown.g_y, shown.g_w, shown.g_h);
        mode = 0;
        set_work();
    }
    if (want == 2) {
        wind_get(wh, WF_CURRXYWH, &shown.g_x, &shown.g_y, &shown.g_w, &shown.g_h);
        wind_close(wh);
    } else if (want == 1) set_size(0);
    else if (was == 1) set_size(ROWS);
    mode = want;
    if (mode != 2) { dirty_text = 1; flush(); }
    events(0);
    return names[was];
}

/* ---- start and end ------------------------------------------------------ */

/* the window, titled with the script's name; 0 ok, -1 no AES */
int rxg_start(RxSession *s, const char *name, int q)
{
    short wi[11], wo[57], d, x, y, w, h, i;
    const char *b;

    ses = s;
    quiet = q;
    apid = appl_init();
    if (apid < 0) return -1;
    rxs_client_attach(apid, message);
    graf_mouse(ARROW, 0);
    vh = graf_handle(&cw, &ch, &d, &d);
    for (i = 0; i < 10; i++) wi[i] = 1;
    wi[10] = 2;
    v_opnvwk(wi, &vh, wo);
    if (vh <= 0) { appl_exit(); apid = -1; return -1; }
    barcol = wo[13] >= 4 ? 3 : 1;           /* green where there's colour */
    vst_alignment(vh, 0, 5, &d, &d);        /* text from its top left */
    vswr_mode(vh, MD_REPLACE);
    vst_color(vh, 1);
    vsl_type(vh, 1);
    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);

    b = name ? name : "";
    for (i = 0; b[i]; i++) if (b[i] == '\\' || b[i] == '/' || b[i] == ':') { b += i + 1; i = -1; }
    scat(scat(scat(title, " RX: ", 5), *b ? b : "STREX", 30), " ", 1);

    wind_calc(WC_BORDER, KIND, 0, 0, (short)(COLS * cw), (short)(bar_h() + 4 + ROWS * ch), &d, &d, &w, &h);
    if (w > desk.g_w) w = desk.g_w;
    if (h > desk.g_h) h = desk.g_h;
    x = (short)(desk.g_x + (desk.g_w - w) / 2);    /* along the bottom */
    y = (short)(desk.g_y + desk.g_h - h);
    wh = wind_create(KIND, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    if (wh < 0) { v_clsvwk(vh); appl_exit(); apid = -1; return -1; }
    wind_set_str(wh, WF_NAME, title);
    wind_open(wh, x, y, w, h);
    set_work();
    plat_conout = con_out;
    plat_conin = con_in;
    plat_wait = wait_ms;
    s->poll = poll;
    s->progress = progress;
    s->window = win_mode;
    events(0);
    return 0;
}

/* the script has ended: show how, and wait to be closed (unless -q) */
void rxg_end(int rc)
{
    char *e;
    if (wh < 0) { rxs_client_exit(); return; }
    if (rc < 0) { quiet = 1; rc = 0; }          /* nothing was run: just go */
    if (mode == 2 && !quiet) win_mode(ses, "SHOW");     /* to show how it went */
    finished = 1;
    if (!have_progress) line_now = line_all;
    e = scat(ptext, rc == 0 ? "Finished" : "Stopped", 10);
    e = scat(e, ", return code ", 16);
    lcat(e, rc);
    if (have_progress && rc == 0) pdone = ptotal = 1;
    have_progress = 1;
    e = scat(title + strlen(title), rc == 0 ? "- done " : "- stopped ", 12);
    wind_set_str(wh, WF_NAME, title);
    dirty_bar = 1;
    flush();
    while (!quiet && !quit) events(-1);
    if (mode != 2) wind_close(wh);
    wind_delete(wh);
    v_clsvwk(vh);
    plat_conout = 0;
    plat_conin = 0;
    plat_wait = 0;
    rxs_client_exit();                  /* appl_exit() */
}

#endif
