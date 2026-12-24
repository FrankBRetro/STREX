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
 * The log keeps the last LOGLINES lines and scrolls back with the
 * window's slider and arrows, or Up/Down (Shift: a page), Clr Home (the
 * oldest) and Shift-Clr Home (the newest; new output is followed again).
 * Two buttons in the bar: Run... (once the script has ended: another
 * script, from the file selector, in the same window, Control-R) and
 * Save log... (the log as a text file, Control-S, at any time).
 *
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 */
#if defined(__MINT__) && defined(RX_GEM)
#include <string.h>
#include <gem.h>
#include <mint/osbind.h>
#include "rexx.h"
#include "rexxst.h"

#define LOGLINES 1000           /* output lines kept, memory permitting  */
#define LINEW   120             /* characters kept per line             */
#define FEWLINES 40             /* the log when there's no memory for it */
#define COLS    64              /* the window's first width, in chars   */
#define ROWS    8               /* ...and output lines                  */
#define KIND    (NAME | CLOSER | MOVER | SIZER | FULLER | UPARROW | DNARROW | VSLIDE)

static RxSession *ses;
static short apid = -1, vh = -1, wh = -1;
static short cw = 8, ch = 16;           /* character cell               */
static short barcol = 1;                /* the bar's colour             */
static GRECT desk, work;
static int fulled;

static char few[FEWLINES][LINEW + 1];
static char (*lines)[LINEW + 1] = few;
static int nlines = FEWLINES;           /* lines the log can hold        */
static int first, nl;                   /* oldest line, lines in use    */
static int back;                        /* lines scrolled back from the newest (0: following) */
static short sl_size = -1, sl_pos = -1; /* the slider as last set        */
static int col;                         /* characters in the last line  */

static long pdone, ptotal, line_now, line_all;
static int have_progress;
static char ptext[72];
static char title[48];

static int dirty_text, dirty_bar, quit, finished, quiet;
static int mode;                        /* 0 bar and log, 1 bar, 2 hidden    */
static GRECT shown;                     /* where it was, while hidden        */
static long last_draw, last_top, polls;
static int end_shown, want_run;
static char note[72];                   /* in the bar instead, until the next thing happens */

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

/* a name to show (titles, the bar): long names cut to max characters,
 * ending in "..." */
static char *short_name(char *d, const char *s, int max)
{
    long n = (long)strlen(s);
    if (n <= max) return scat(d, s, max);
    d = scat(d, s, max - 3);
    return scat(d, "...", 3);
}

static char *line_at(int k) { return lines[(first + k) % nlines]; }

static void new_line(void)
{
    if (nl < nlines) nl++;
    else first = (first + 1) % nlines;
    line_at(nl - 1)[0] = 0;
    col = 0;
    if (back) back++;                   /* scrolled back: the view stays put */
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

/* the log's rows in the window, and the first line shown */
static short log_rows(void)
{
    short r = (short)((work.g_h - bar_h() - 4) / ch);
    return r > 0 ? r : 0;
}

static int log_from(void)
{
    int rows = log_rows(), f;
    if (back > nl - rows) back = nl - rows;
    if (back < 0) back = 0;
    f = nl - rows - back;
    return f > 0 ? f : 0;
}

/* the window's slider, from where the log is */
static void set_slider(void)
{
    short size, pos;
    int rows = log_rows();
    if (wh < 0 || mode == 2) return;
    if (nl <= rows || rows <= 0) { size = 1000; pos = 1000; }
    else {
        size = (short)((long)rows * 1000 / nl);
        if (size < 1) size = 1;
        pos = (short)((long)log_from() * 1000 / (nl - rows));
    }
    if (size != sl_size) wind_set(wh, WF_VSLSIZE, size, 0, 0, 0);
    if (pos != sl_pos) wind_set(wh, WF_VSLIDE, pos, 0, 0, 0);
    sl_size = size;
    sl_pos = pos;
}

/* the bar's buttons: 0 Run..., 1 Save log... */
static const char *const btn_text[2] = { "Run...", "Save log..." };

static void btn_rect(int i, GRECT *r)
{
    short w1 = (short)((strlen(btn_text[1]) + 2) * cw), w0 = (short)((strlen(btn_text[0]) + 2) * cw);
    r->g_y = (short)(work.g_y + 2);
    r->g_h = (short)(ch + 2);
    r->g_w = i ? w1 : w0;
    r->g_x = (short)(work.g_x + work.g_w - cw / 2 - w1 - (i ? 0 : w0 + cw));
}

static int btn_on(int i) { return i ? nl > 0 : finished && !quiet; }

static void draw_btn(int i)
{
    GRECT r;
    btn_rect(i, &r);
    fill_rect(r.g_x, r.g_y, r.g_w, r.g_h, 0);
    frame(r.g_x, r.g_y, r.g_w, r.g_h);
    if (!btn_on(i)) vst_effects(vh, 2);             /* greyed: not now */
    text((short)(r.g_x + cw), (short)(r.g_y + 1), btn_text[i]);
    vst_effects(vh, 0);
}

/* everything in the work area, clipped to clip */
static void paint(const GRECT *clip)
{
    short p[4], y, bx, bw, bh, rows, k, from;
    long pc;
    char buf[100], *e;
    GRECT b0;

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
    if (note[0]) { buf[0] = 0; scat(buf, note, 72); }
    btn_rect(0, &b0);
    k = (short)((b0.g_x - work.g_x - cw) / cw);    /* what fits left of the buttons */
    if (k < 0) k = 0;
    if (k < (short)sizeof buf) buf[k] = 0;
    text((short)(work.g_x + cw / 2), (short)(work.g_y + 3), buf);
    if (b0.g_x > work.g_x + 4 * cw) { draw_btn(0); draw_btn(1); }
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
    rows = log_rows();
    from = (short)log_from();
    for (k = from; k < nl && k < from + rows; k++) {
        text((short)(work.g_x + cw / 2), (short)(y + 2 + (k - from) * ch), line_at(k));
    }
    vs_clip(vh, 0, p);
}

/* the window's visible rectangles within area; 0 if the screen was busy
 * (another program's menu or dialog has it: a script that drives the
 * mouse may be in the middle of choosing from it, so RX doesn't wait) */
static int draw(const GRECT *area)
{
    GRECT r, a = *area;
    if (wh < 0 || mode == 2) return 1;
    if (!rc_intersect(&work, &a)) return 1;
    if (aes_global[1] != 1) {                   /* multitasking: don't wait */
        if (!wind_update(BEG_UPDATE | 0x100)) return 0;
    } else wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, 0);
    wind_get(wh, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w > 0 && r.g_h > 0) {
        if (rc_intersect(&a, &r) && rc_intersect(&desk, &r)) paint(&r);
        wind_get(wh, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    graf_mouse(M_ON, 0);
    wind_update(END_UPDATE);
    return 1;
}

/* back on top, if another window has covered it (the script running) */
static void keep_top(int now)
{
    short h, d;
    if (wh < 0 || finished || mode == 2) return;
    /* a script driving the mouse clicks other programs' windows and menus:
     * the window stays where it is */
    if (plat_mouse_used) return;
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
    int ok;
    if (!dirty_text && !dirty_bar) return;
    if (dirty_text) ok = draw(&work);
    else {
        GRECT b;
        b.g_x = work.g_x; b.g_y = work.g_y; b.g_w = work.g_w; b.g_h = bar_h();
        ok = draw(&b);
    }
    if (!ok) { last_draw = plat_ms(); return; }     /* again later */
    if (dirty_text) set_slider();
    dirty_text = dirty_bar = 0;
    last_draw = plat_ms();
}

/* scroll the log to b lines back from the newest */
static void scroll_to(int b)
{
    int was = log_from();
    back = b;
    if (log_from() == was) return;
    dirty_text = 1;
    flush();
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
        if (!draw(&r)) dirty_text = 1;          /* the whole window, later */
        break;
    case WM_TOPPED:
        wind_set(wh, WF_TOP, 0, 0, 0, 0);
        break;
    case WM_ARROWED:
        d = log_rows() > 1 ? (short)(log_rows() - 1) : 1;
        switch (m[4]) {
        case WA_UPPAGE: scroll_to(back + d); break;
        case WA_DNPAGE: scroll_to(back - d); break;
        case WA_UPLINE: scroll_to(back + 1); break;
        case WA_DNLINE: scroll_to(back - 1); break;
        }
        break;
    case WM_VSLID:
        if (nl > log_rows()) scroll_to((int)((long)(nl - log_rows()) * (1000 - m[4]) / 1000));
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
        if (!draw(&work)) dirty_text = 1;
        set_slider();
        break;
    case WM_SIZED:
    case WM_MOVED:
        wind_calc(WC_BORDER, KIND, 0, 0, (short)(24 * cw), (short)(bar_h() + 3 * ch), &d, &d, &mw, &mh);
        wind_set(wh, WF_CURRXYWH, m[4], m[5], m[6] < mw ? mw : m[6], m[7] < mh ? mh : m[7]);
        fulled = 0;
        set_work();
        if (m[0] == WM_SIZED) { if (!draw(&work)) dirty_text = 1; set_slider(); }
        break;
    }
}

static void save_log(void);

static void clear_note(void)
{
    if (note[0]) { note[0] = 0; dirty_bar = 1; flush(); }
}

/* Run...: another script, once this one has ended */
static void ask_run(void)
{
    if (!btn_on(0)) return;
    want_run = 1;
    quit = 1;
}

static void key(short k, short ks)
{
    short page = log_rows() > 1 ? (short)(log_rows() - 1) : 1;
    int shift = ks & 3;
    clear_note();
    switch ((k >> 8) & 0xff) {                         /* the arrows and Clr Home */
    case 0x48: scroll_to(back + (shift ? page : 1)); return;
    case 0x50: scroll_to(back - (shift ? page : 1)); return;
    case 0x47: scroll_to(shift ? 0 : nl); return;
    }
    if ((k & 0xff) == 3) ses->brk[0] = 1;              /* Control-C */
    else if ((k & 0xff) == 0x13) save_log();           /* Control-S */
    else if ((k & 0xff) == 0x12) ask_run();            /* Control-R */
    else if (finished && ((k & 0xff) == 13 || (k & 0xff) == 27 || k == 0x6100))
        quit = 1;                                      /* Return, Esc, Undo */
}

static void click(short mx, short my)
{
    GRECT r;
    int i;
    if (wh < 0 || mode == 2 || wind_find(mx, my) != wh) return;
    clear_note();
    for (i = 0; i < 2; i++) {
        btn_rect(i, &r);
        if (mx >= r.g_x && mx < r.g_x + r.g_w && my >= r.g_y && my < r.g_y + r.g_h) {
            if (i == 0) ask_run();
            else save_log();
            return;
        }
    }
}

/* events for up to ms (0: just what's waiting; <0: until one comes) */
static void events(long ms)
{
    short m[8], d, k, ks, mx, my, ev;
    do {
        ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_BUTTON | (ms >= 0 ? MU_TIMER : 0),
                        1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                        m, ms > 0 ? ms : 0L, &mx, &my, &d, &ks, &k, &d);
        if (ev & MU_MESAG) message(m);
        if (ev & MU_KEYBD) key(k, ks);
        if (ev & MU_BUTTON) click(mx, my);
        ms = 0;
    } while ((ev & (MU_MESAG | MU_KEYBD | MU_BUTTON)) && !quit);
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
    if (note[0]) { note[0] = 0; dirty_bar = 1; }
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
    /* 256 each: the AES may give long names (see rxg_start) */
    char dir[256], file[256], answer[52];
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
    /* a whole path is 126 characters at most (GEMDOS's limit) */
    n = (long)(strlen(dir) + strlen(file));
    if (n >= size || n > 126) {
        form_alert(1, "[3][The script's name and folder|are too long together.][ OK ]");
        return 0;
    }
    scat(scat(path, dir, size), file, 255);
    ask_line("Arguments for the script (or none):", answer);
    args[0] = 0;
    scat(args, answer, asize - 1);
    /* the title: the script's name */
    e = title;
    e = scat(e, " RX: ", 5);
    scat(short_name(e, file, 30), " ", 1);
    wind_set_str(wh, WF_NAME, title);
    events(0);
    return 1;
}

/* Save log...: the log as a text file (CR LF lines), named in the file
 * selector; RX.LOG in the current folder to start with */
static void save_log(void)
{
    static char dir[256], file[256] = "RX.LOG";      /* long names too */
    char path[300], *e;
    short button = 0, ok;
    long fh, n;
    int k;

    if (wh < 0 || !nl) return;
    flush();
    if (!dir[0]) {
        dir[0] = (char)('A' + Dgetdrv());
        dir[1] = ':';
        if (Dgetpath(dir + 2, 0) < 0) dir[2] = 0;
        n = (long)strlen(dir);
        if (n < 3 || dir[n - 1] != '\\') dir[n++] = '\\';
        scat(dir + n, "*.LOG", 6);
    }
    if (aes_global[0] >= 0x0140)
        ok = fsel_exinput(dir, file, &button, "Save RX's log as");
    else
        ok = fsel_input(dir, file, &button);
    if (!ok || !button || !file[0]) return;
    scat(path, dir, 255);
    e = path + strlen(path);
    while (e > path && e[-1] != '\\' && e[-1] != ':') e--;
    *e = 0;
    if ((long)(strlen(path) + strlen(file)) > 126) {
        form_alert(1, "[3][The log's name and folder|are too long together.][ OK ]");
        return;
    }
    scat(e, file, 255);
    fh = Fcreate(path, 0);
    ok = fh >= 0;
    for (k = 0; ok && k < nl; k++) {
        n = (long)strlen(line_at(k));
        if ((n && Fwrite((short)fh, n, line_at(k)) != n) || Fwrite((short)fh, 2L, "\r\n") != 2) ok = 0;
    }
    if (fh >= 0 && Fclose((short)fh) < 0) ok = 0;
    if (!ok) {
        form_alert(1, "[3][RX couldn't save the log.|The disk may be full or|write protected.][ OK ]");
        return;
    }
    e = scat(note, "Log saved: ", 12);
    e = short_name(e, file, 30);
    e = scat(e, " (", 2);
    e = lcat(e, nl);
    scat(e, nl == 1 ? " line)" : " lines)", 8);
    dirty_bar = 1;
    flush();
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
    int n;
    const char *b;

    ses = s;
    quiet = q;
    apid = appl_init();
    if (apid < 0) return -1;
    /* AES 4 and later: RX takes long file names from the file selector,
     * and quits on AP_TERM (0x0001: a shutdown may close it).  Never on
     * older AESes: TOS 1.04 and 2.06 would try to start a program. */
    if (aes_global[0] >= 0x0400) shel_write(9, 0x0101, 0, NULL, NULL);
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
    /* the log: as many lines as there's memory for */
    for (n = LOGLINES; n > FEWLINES; n /= 2) {
        char (*l)[LINEW + 1] = (char (*)[LINEW + 1])Malloc((long)n * (LINEW + 1));
        if ((long)l > 0) { lines = l; nlines = n; break; }
    }
    set_slider();
    plat_conout = con_out;
    plat_conin = con_in;
    plat_wait = wait_ms;
    rxg_hook(s);
    events(0);
    return 0;
}

/* the interpreter's hooks into a session (a new one for each script) */
void rxg_hook(RxSession *s)
{
    ses = s;
    s->poll = poll;
    s->progress = progress;
    s->window = win_mode;
}

/* the bar and title say how the script ended */
static void show_end(int rc)
{
    char *e;
    if (end_shown) return;
    end_shown = 1;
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
}

/* the script has ended: wait for Run... (1: another script in path and
 * args, to run in this window) or for the window to be closed (0) */
int rxg_next(int rc, char *path, long size, char *args, long asize)
{
    const char *nm;
    if (wh < 0 || quiet || rc < 0) return 0;
    show_end(rc);
    for (;;) {
        while (!quit) { events(dirty_text || dirty_bar ? 200 : -1); flush(); }
        if (!want_run) return 0;
        want_run = quit = 0;
        if (!rxg_choose(path, size, args, asize)) continue;
        /* a fresh start, the log going on under a heading */
        finished = have_progress = end_shown = 0;
        plat_mouse_used = 0;
        pdone = ptotal = line_now = line_all = 0;
        ptext[0] = note[0] = 0;
        back = 0;
        nm = title + 5;                         /* " RX: name " */
        con_out(col ? "\n\n---- " : "\n---- ", col ? 8 : 6);
        con_out(nm, (long)strlen(nm));
        con_out("----\n", 5);
        dirty_bar = 1;
        flush();
        keep_top(1);
        return 1;
    }
}

/* the script has ended: show how, and wait to be closed (unless -q) */
void rxg_end(int rc)
{
    if (wh < 0) { rxs_client_exit(); return; }
    if (rc < 0) { quiet = 1; rc = 0; }          /* nothing was run: just go */
    show_end(rc);
    while (!quiet && !quit) { events(dirty_text || dirty_bar ? 200 : -1); flush(); }
    if (mode != 2) wind_close(wh);
    wind_delete(wh);
    if (lines != few) Mfree(lines);
    v_clsvwk(vh);
    plat_conout = 0;
    plat_conin = 0;
    plat_wait = 0;
    rxs_client_exit();                  /* appl_exit() */
}

#endif
