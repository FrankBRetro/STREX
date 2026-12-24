/*
 * STREX - rxplat.c: platform layer and the default host environments.
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * Atari builds (m68k-atari-mint-gcc) talk to GEMDOS, BIOS and XBIOS
 * directly: no stdio, no time.h, no system(), no signal().  The core
 * then needs only string functions, malloc, setjmp and getenv from the
 * C library, which keeps RX.TTP and REXXD small on a 4 MB machine (and
 * leaves the door open to linking against libcmini instead of mintlib).
 *
 * Host builds (Linux, macOS) exist so the interpreter can be tested
 * quickly off the ST; they report "HOST" in PARSE VERSION.
 *
 * Host environments:
 *   COMMAND  - run a program (through $SHELL -c if SHELL is set)
 *   REXX     - run another REXX program: first word is the program,
 *              the rest is its argument string
 *   anything else - a program's port, found through REXXD (rxsdk.c)
 */
#include <stdlib.h>
#include <string.h>
#include "rexx.h"
#include "rexxst.h"

#if defined(__MINT__)
#include <mint/osbind.h>
#include <mint/mintbind.h>
#include <mint/basepage.h>
#include <time.h>
#define ATARI 1
#else
#include <stdio.h>
#include <signal.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#endif

/* ------------------------------------------------------------------ */
/* Atari helpers: cookie jar, system variables                          */
/* ------------------------------------------------------------------ */
#ifdef ATARI
/* The only writable globals in the core: scratch for Supexec(), and the
 * small time-of-day cache below.  Both are safe to share between
 * scripts in one process. */
static long cookie_val;
static long cookie_id;
static long hz200;
static int sync50;

static long read_cookie(void)
{
    long *jar = *(long **)0x5a0L;
    cookie_val = -1;
    if (!jar) return 0;
    while (jar[0]) {
        if (jar[0] == cookie_id) { cookie_val = jar[1]; return 0; }
        jar += 2;
    }
    return 0;
}

static long get_cookie(long id, long *val)
{
    cookie_id = id;
    Supexec(read_cookie);
    *val = cookie_val;
    return cookie_val != -1;
}

static long read_sync(void)
{
    sync50 = (*(volatile unsigned char *)0xffff820aL & 2) != 0;
    return 0;
}

static long read_hz(void)
{
    hz200 = *(volatile long *)0x4baL;
    return 0;
}

static long ticks(void)
{
    Supexec(read_hz);
    return hz200;
}
#endif

/* ------------------------------------------------------------------ */
/* Time                                                                 */
/* ------------------------------------------------------------------ */

long plat_ms(void)
{
#ifdef ATARI
    return ticks() * 5L;
#else
    struct timeval tv;
    gettimeofday(&tv, 0);
    return (long)(tv.tv_sec % 1000000L) * 1000L + (long)(tv.tv_usec / 1000);
#endif
}

#ifdef ATARI
/* GEMDOS keeps local time in 2-second steps.  To give whole seconds we
 * note the 200 Hz tick at which the GEMDOS time last changed: until a
 * change has been seen the odd second is unknown and the even one is
 * reported. */
static unsigned tod_last = 0xffff;
static long tod_tick;
static int tod_known;

static void tod_read(unsigned *t, long *el)
{
    unsigned now = (unsigned)Tgettime();
    long tk = ticks();
    if (now != tod_last) {
        if (tod_last != 0xffff) tod_known = 1;
        tod_last = now;
        tod_tick = tk;
    }
    *t = now;
    *el = tod_known ? tk - tod_tick : -1;
}
#endif

int plat_mkdir(const char *name)
{
#ifdef ATARI
    return Dcreate(name) == 0 ? 0 : -1;
#else
    return mkdir(name, 0777) == 0 ? 0 : -1;
#endif
}

/* ------------------------------------------------------------------ */
/* The mouse, for scripts that test programs (MOUSE, MOUSECLICK)          */
/* ------------------------------------------------------------------ */
/* Moves and clicks go in where the keyboard processor's mouse packets
 * do (Kbdvbase()->mousevec), so every AES and VDI sees them as the real
 * mouse: relative packets, header %111110LR, until the pointer (line-A's
 * GCURX/GCURY) is where it was asked to go. */
int plat_mouse_used;
#ifdef ATARI
static long mla;                        /* line-A variables              */
static void (*mvec)(void *);
static unsigned char mpkt[3];
static short mnow[3];                   /* x, y, buttons (1 left 2 right) */

static long la_init(void)
{
    register long a0 __asm__("a0");
    __asm__ volatile (".dc.w 0xa000" : "=r"(a0) : : "d0", "d1", "d2", "a1", "a2", "memory");
    mla = a0;
    return 0;
}

static long mouse_read(void)
{
    mnow[0] = *(volatile short *)(mla - 0x25a);     /* GCURX    */
    mnow[1] = *(volatile short *)(mla - 0x258);     /* GCURY    */
    mnow[2] = *(volatile short *)(mla - 0x254);     /* MOUSE_BT */
    return 0;
}

/* one packet, as the keyboard interrupt gives it: A0 and the stack hold
 * its address; the handler may use d0-d3/a0-a3 */
static long mouse_send(void)
{
    __asm__ volatile (
        "move.w  %%sr,-(%%sp)\n\t"
        "ori.w   #0x0700,%%sr\n\t"
        "move.l  %0,%%a0\n\t"
        "move.l  %%a0,-(%%sp)\n\t"
        "jsr     (%1)\n\t"
        "addq.l  #4,%%sp\n\t"
        "move.w  (%%sp)+,%%sr"
        : : "g"(mpkt), "a"(mvec)
        : "d0", "d1", "d2", "d3", "a0", "a1", "a2", "a3", "memory", "cc");
    return 0;
}

static int mouse_init(void)
{
    if (!mvec) {
        _KBDVECS *k = Kbdvbase();
        if (!k || !k->mousevec) return 0;
        mvec = k->mousevec;
        Supexec(la_init);
    }
    return mla != 0;
}

static void packet(int b, int dx, int dy)
{
    mpkt[0] = (unsigned char)(0xf8 | (b & 1 ? 2 : 0) | (b & 2 ? 1 : 0));
    mpkt[1] = (unsigned char)(signed char)dx;
    mpkt[2] = (unsigned char)(signed char)dy;
    Supexec(mouse_send);
}
#endif

int plat_mouse(int *x, int *y, int *b)
{
#ifdef ATARI
    if (!mouse_init()) return 0;
    Supexec(mouse_read);
    *x = mnow[0]; *y = mnow[1]; *b = mnow[2] & 3;
    return 1;
#else
    *x = *y = *b = 0;
    return 0;
#endif
}

/* to x, y with the buttons as they are, then the buttons b */
int plat_mouse_set(int x, int y, int b)
{
#ifdef ATARI
    int i, dx, dy, held, ox, oy;
    if (!mouse_init()) return 0;
    plat_mouse_used = 1;
    Supexec(mouse_read);
    held = mnow[2] & 3;
    for (i = 0; i < 64; i++) {
        dx = x - mnow[0];
        dy = y - mnow[1];
        if (!dx && !dy) break;
        /* steps of at most 100: a mouse accelerator can't overshoot much,
         * and the rest is put right on the next round */
        if (dx > 100) dx = 100; else if (dx < -100) dx = -100;
        if (dy > 100) dy = 100; else if (dy < -100) dy = -100;
        ox = mnow[0]; oy = mnow[1];
        packet(held, dx, dy);
        Supexec(mouse_read);
        if (mnow[0] == ox && mnow[1] == oy) break;      /* didn't move: off the screen */
    }
    if (b != held) packet(b, 0, 0);
    return 1;
#else
    (void)x; (void)y; (void)b;
    return 0;
#endif
}

void plat_sleep(long ms)
{
    if (plat_wait) { plat_wait(ms); return; }
#ifdef ATARI
    /* MiNT and MagiC: Fselect with no files is a sleep; plain TOS: wait */
    if (ms <= 0) return;
    if (Fselect((unsigned short)(ms > 60000L ? 60000L : ms), 0L, 0L, 0L) == -32L) {
        long end = ticks() + (ms + 4) / 5;
        while (ticks() < end) ;
    }
#else
    if (ms > 0) usleep((useconds_t)ms * 1000);
#endif
}

void plat_tod(int *h, int *m, int *s, long *us)
{
#ifdef ATARI
    unsigned t;
    long el;
    tod_read(&t, &el);
    *h = (int)((t >> 11) & 31);
    *m = (int)((t >> 5) & 63);
    *s = (int)((t & 31) * 2);
    if (el >= 200 && el < 400) (*s)++;
    if (*s > 59) *s = 59;
    if (*m > 59) *m = 59;               /* a clock that can't be: in range */
    if (*h > 23) *h = 23;
    if (el < 0) el = ticks();
    *us = (el % 200) * 5000L;
#else
    struct timeval tv;
    struct tm *tm;
    time_t t;
    gettimeofday(&tv, 0);
    t = tv.tv_sec;
    tm = localtime(&t);
    *h = tm->tm_hour;
    *m = tm->tm_min;
    *s = tm->tm_sec;
    *us = (long)tv.tv_usec;
#endif
}

#ifdef ATARI
/* days in month mo of year y */
static int month_days(int y, int mo)
{
    static const char md[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (mo == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return md[mo - 1];
}
#endif

void plat_date(int *y, int *mo, int *d, int *wd)
{
#ifdef ATARI
    unsigned t = (unsigned)Tgetdate() & 0xffffU;
    long a, yy, mm, days;
    *y = (int)(((t >> 9) & 127) + 1980);
    *mo = (int)((t >> 5) & 15);
    *d = (int)(t & 31);
    /* GEMDOS gave a date that can't be (a clock with TOS 2.06's year
     * 2000 trouble, say): the C library's, which MiNT keeps itself;
     * failing that, the nearest real date, so that the month names
     * and the day counts are never read out of range */
    if (*mo < 1 || *mo > 12 || *d < 1 || *d > month_days(*y, *mo)) {
        time_t now = time(0);
        struct tm *tm = now != (time_t)-1 ? localtime(&now) : 0;
        if (tm && tm->tm_mon >= 0 && tm->tm_mon <= 11 && tm->tm_mday >= 1 && tm->tm_mday <= 31) {
            *y = tm->tm_year + 1900;
            *mo = tm->tm_mon + 1;
            *d = tm->tm_mday;
        } else {
            if (*mo < 1) *mo = 1;
            if (*mo > 12) *mo = 12;
            if (*d < 1) *d = 1;
            if (*d > month_days(*y, *mo)) *d = month_days(*y, *mo);
        }
    }
    /* day of week from days since 1 Jan 1970 (a Thursday) */
    yy = *y; mm = *mo;
    a = mm <= 2;
    yy -= a;
    days = 365L * yy + yy / 4 - yy / 100 + yy / 400
         + (153L * (mm + (a ? 9 : -3)) + 2) / 5 + *d - 719469L;
    *wd = (int)((days + 4) % 7);
#else
    time_t t = time(0);
    struct tm *tm = localtime(&t);
    *y = tm->tm_year + 1900;
    *mo = tm->tm_mon + 1;
    *d = tm->tm_mday;
    *wd = tm->tm_wday;
#endif
}

/* ------------------------------------------------------------------ */
/* Machine                                                              */
/* ------------------------------------------------------------------ */

const char *plat_cpu(void)
{
#ifdef ATARI
    long v;
    if (!get_cookie(0x5f435055L /* _CPU */, &v)) return "68000";
    switch (v) {
    case 10: return "68010";
    case 20: return "68020";
    case 30: return "68030";
    case 40: return "68040";
    case 60: return "68060";
    }
    return "68000";
#else
    return "HOST";
#endif
}

const char *plat_fpu(void)
{
#ifdef ATARI
    long v;
    if (!get_cookie(0x5f465055L /* _FPU */, &v)) return "NONE";
    v = (v >> 16) & 0xffff;
    if (v & 0x0008) return "68060";
    if (v & 0x0004) return "68882";
    if (v & 0x0006) return "68881";
    if (v & 0x0010) return "68040";
    if (v & 0x0001) return "SFP004";
    return "NONE";
#else
    return "NONE";
#endif
}

const char *plat_video(void)
{
#ifdef ATARI
    Supexec(read_sync);
    return sync50 ? "PAL" : "NTSC";
#else
    return "PAL";
#endif
}

const char *plat_freq(void)
{
#ifdef ATARI
    Supexec(read_sync);
    return sync50 ? "50HZ" : "60HZ";
#else
    return "50HZ";
#endif
}

long plat_freemem(void)
{
#ifdef ATARI
    return (long)Malloc(-1L);
#else
    return 16L * 1024 * 1024;
#endif
}

long plat_pid(void)
{
#ifdef ATARI
    long p = Pgetpid();            /* -32 (EINVFN) on plain TOS */
    return p >= 0 ? p : ((long)_base & 0x7fffffffL);
#else
    return (long)getpid();
#endif
}

/* ------------------------------------------------------------------ */
/* Directories                                                          */
/* ------------------------------------------------------------------ */

int plat_chdir(const char *dir)
{
#ifdef ATARI
    if (dir[0] && dir[1] == ':') {
        int c = (unsigned char)dir[0];
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c < 'A' || c > 'Z') return -1;
        Dsetdrv(c - 'A');
        dir += 2;
        if (!*dir) return 0;
    }
    return Dsetpath(dir) == 0 ? 0 : -1;
#else
    return chdir(dir);
#endif
}

char *plat_getcwd(char *buf, long size)
{
#ifdef ATARI
    if (size < 132) return 0;           /* Dgetpath needs 128 bytes */
    buf[0] = (char)('A' + Dgetdrv());
    buf[1] = ':';
    buf[2] = 0;
    /* MiNT (and MagiC) bound the copy; TOS returns EINVFN */
    if (Dgetcwd(buf + 2, 0, (int)(size - 2)) < 0 && Dgetpath(buf + 2, 0) < 0)
        return 0;
    if (!buf[2]) { buf[2] = '\\'; buf[3] = 0; }
    return buf;
#else
    return getcwd(buf, (size_t)size);
#endif
}

int plat_exists(const char *name)
{
#ifdef ATARI
    return Fattrib(name, 0, 0) >= 0;
#else
    struct stat st;
    return stat(name, &st) == 0;
#endif
}

/* ------------------------------------------------------------------ */
/* Files                                                                */
/* ------------------------------------------------------------------ */

static PFile std_in  = { 0, 0, 0, 0, 0, { 0 } };
static PFile std_out = { 1, 0, 0, 0, 0, { 0 } };

long (*plat_conout)(const char *p, long n);
long (*plat_conin)(char *buf, long size);
void (*plat_wait)(long ms);

#ifdef ATARI
static int is_tty(long h)
{
    long dummy, old;
    int r;
    if (Fcntl((short)h, (long)&dummy, 0x5406 /* TIOCGPGRP */) >= 0) return 1;
    /* plain TOS: a character device cannot seek */
    old = Fseek(0L, (short)h, 1);
    r = Fseek(1L, (short)h, 1) == 0;
    Fseek(old < 0 ? 0 : old, (short)h, 0);
    return r;
}
#endif

PFile *plat_stdin(void)
{
    if (!std_in.init) {
        std_in.init = 1;
#ifdef ATARI
        std_in.tty = plat_conin ? 1 : is_tty(0);
#endif
    }
    return &std_in;
}

PFile *plat_stdout(void) { return &std_out; }

int pf_open(PFile *f, const char *name, int mode)
{
    long h;
    memset(f, 0, sizeof(*f));
#ifdef ATARI
    if (mode == 'R') h = Fopen(name, 0);
    else if (mode == 'W') h = Fcreate(name, 0);
    else {
        h = Fopen(name, 1);
        if (h < 0) h = Fcreate(name, 0);
        else Fseek(0L, (short)h, 2);
    }
#else
    if (mode == 'R') h = open(name, O_RDONLY);
    else if (mode == 'W') h = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    else h = open(name, O_WRONLY | O_CREAT | O_APPEND, 0666);
#endif
    if (h < 0) { f->h = -1; return -1; }
    f->h = h;
    f->init = 1;
    return 0;
}

void pf_close(PFile *f)
{
    if (f->h < 0 || f == &std_in || f == &std_out) return;
#ifdef ATARI
    Fclose((short)f->h);
#else
    close((int)f->h);
#endif
    f->h = -1;
}

static long raw_read(long h, char *p, long n)
{
#ifdef ATARI
    return Fread((short)h, n, p);
#else
    long r = (long)read((int)h, p, (size_t)n);
    return r;
#endif
}

/* refill the read buffer; returns bytes available, 0 at end of file */
static long fill(PFile *f)
{
    long n;
    f->rpos = f->rlen = 0;
    if (f == &std_in && plat_conin) {
        n = plat_conin(f->buf, (long)sizeof(f->buf));
        if (n <= 0) return 0;
        f->rlen = (int)n;
        return n;
    }
    if (f->h < 0) return 0;
#ifdef ATARI
    if (f->tty) {
        /* console: Cconrs gives line editing; it leaves the cursor at
         * the end of the line, so move to the next one ourselves.
         * A line holding only ^D or ^Z is end of file. */
        unsigned char lb[2 + 200];
        lb[0] = 200;
        lb[1] = 0;
        Cconrs((char *)lb);
        (void)Cconws("\r\n");
        n = lb[1];
        if (n == 1 && (lb[2] == 4 || lb[2] == 26)) return 0;
        memcpy(f->buf, lb + 2, (size_t)n);
        f->buf[n++] = '\n';
        f->rlen = (int)n;
        return n;
    }
#endif
    n = raw_read(f->h, f->buf, (long)sizeof(f->buf));
    if (n <= 0) return 0;
    f->rlen = (int)n;
    return n;
}

int pf_getc(PFile *f)
{
    if (f->rpos >= f->rlen && !fill(f)) return -1;
    return (unsigned char)f->buf[f->rpos++];
}

long pf_read(PFile *f, char *p, long n)
{
    long got = 0;
    while (got < n) {
        long k;
        if (f->rpos >= f->rlen) {
            /* big reads from a file go straight into the caller's buffer */
            if (!f->tty && n - got >= (long)sizeof(f->buf)) {
                k = f->h < 0 ? 0 : raw_read(f->h, p + got, n - got);
                if (k <= 0) break;
                got += k;
                continue;
            }
            if (!fill(f)) break;
        }
        k = f->rlen - f->rpos;
        if (k > n - got) k = n - got;
        memcpy(p + got, f->buf + f->rpos, (size_t)k);
        f->rpos += (int)k;
        got += k;
    }
    return got;
}

long pf_gets(PFile *f, char *buf, long size)
{
    long n = 0;
    int c;
    while (n < size - 1) {
        c = pf_getc(f);
        if (c < 0) break;
        buf[n++] = (char)c;
        if (c == '\n') break;
    }
    buf[n] = 0;
    return n;
}

long pf_write(PFile *f, const char *p, long n)
{
    long r;
    if (f->h < 0 || f == &std_in) return 0;
    if (n <= 0) return 0;
    if (f == &std_out && plat_conout) return plat_conout(p, n);
#ifdef ATARI
    r = Fwrite((short)f->h, n, p);
#else
    r = (long)write((int)f->h, p, (size_t)n);
#endif
    return r < 0 ? 0 : r;
}

long pf_seek(PFile *f, long off, int whence)
{
    long r;
    if (f->h < 0 || f->tty) return -1;
    if (whence == PF_CUR) off -= f->rlen - f->rpos;   /* unread buffer */
    f->rpos = f->rlen = 0;
#ifdef ATARI
    r = Fseek(off, (short)f->h, whence);
#else
    r = (long)lseek((int)f->h, (off_t)off, whence == PF_SET ? SEEK_SET :
                    whence == PF_CUR ? SEEK_CUR : SEEK_END);
#endif
    return r < 0 ? -1 : r;
}

void plat_puts(const char *s)
{
    pf_write(&std_out, s, (long)strlen(s));
}

/* ------------------------------------------------------------------ */
/* Control-C                                                            */
/* ------------------------------------------------------------------ */

static void (*int_fn)(void);

#ifdef ATARI
static void on_int(long sig)
{
    (void)sig;
    if (int_fn) int_fn();
}
#else
static void on_int(int sig)
{
    (void)sig;
    if (int_fn) int_fn();
    signal(SIGINT, on_int);
}
#endif

void plat_onint(void (*fn)(void))
{
    int_fn = fn;
#ifdef ATARI
    /* MiNT and MagiC deliver SIGINT; plain TOS just ends the program */
    Psignal(2 /* SIGINT */, (long)on_int);
#else
    signal(SIGINT, on_int);
#endif
}

/* ------------------------------------------------------------------ */
/* COMMAND host: run a program                                          */
/* ------------------------------------------------------------------ */
#ifdef ATARI

static int try_prog(char *out, long size, const char *dir, long dlen,
                    const char *name, long nlen)
{
    static const char *const ext[] = { "", ".TTP", ".PRG", ".TOS", ".APP" };
    int i;
    if (dlen + nlen + 6 > size) return 0;
    for (i = 0; i < 5; i++) {
        long n = 0;
        if (dlen) {
            memcpy(out, dir, (size_t)dlen);
            n = dlen;
            if (out[n - 1] != '\\' && out[n - 1] != '/' && out[n - 1] != ':')
                out[n++] = '\\';
        }
        memcpy(out + n, name, (size_t)nlen);
        strcpy(out + n + nlen, ext[i]);
        if (Fattrib(out, 0, 0) >= 0 && !(Fattrib(out, 0, 0) & 0x10)) return 1;
    }
    return 0;
}

/* find a program as given, then along PATH (';' or ',' separated) */
static int find_prog(char *out, long size, const char *name, long nlen)
{
    const char *p, *e;
    if (try_prog(out, size, 0, 0, name, nlen)) return 1;
    if (memchr(name, '\\', (size_t)nlen) || memchr(name, '/', (size_t)nlen) ||
        memchr(name, ':', (size_t)nlen)) return 0;
    p = getenv("PATH");
    while (p && *p) {
        for (e = p; *e && *e != ';' && *e != ','; e++) ;
        if (e > p && try_prog(out, size, p, (long)(e - p), name, nlen)) return 1;
        p = *e ? e + 1 : e;
    }
    return 0;
}

/* Run prog with an argument string.  Up to 124 bytes go in the command
 * tail; longer strings use the Atari ARGV environment convention. */
static long run_prog(const char *prog, const char *args, long alen)
{
    char tail[128];
    char *env = 0;
    long r;
    if (alen <= 124) {
        tail[0] = (char)alen;
        memcpy(tail + 1, args, (size_t)alen);
        tail[alen + 1] = 0;
    } else {
        const char *pe = _base->p_env, *q;
        long elen = 0, i, n;
        int quote = 0, inword = 0;
        for (q = pe; q && *q; q += strlen(q) + 1)
            if (strncmp(q, "ARGV=", 5)) elen += (long)strlen(q) + 1;
        env = (char *)malloc((size_t)(elen + 6 + strlen(prog) + 1 + alen + 2));
        if (!env) return -39;               /* ENSMEM */
        n = 0;
        for (q = pe; q && *q; q += strlen(q) + 1)
            if (strncmp(q, "ARGV=", 5)) { strcpy(env + n, q); n += (long)strlen(q) + 1; }
        memcpy(env + n, "ARGV=", 6);
        n += 6;
        strcpy(env + n, prog);
        n += (long)strlen(prog) + 1;
        for (i = 0; i < alen; i++) {
            char c = args[i];
            if (c == '"') { quote = !quote; inword = 1; continue; }
            if (c == ' ' && !quote) {
                if (inword) { env[n++] = 0; inword = 0; }
                continue;
            }
            env[n++] = c;
            inword = 1;
        }
        if (inword) env[n++] = 0;
        env[n] = 0;
        tail[0] = 127;
        tail[1] = 0;
    }
    r = Pexec(0, prog, tail, env);
    free(env);
    return r;
}
#endif

static int eqi(const char *a, const char *b)
{
    while (*a && *b) {
        int x = (unsigned char)*a++, y = (unsigned char)*b++;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 0;
    }
    return *a == *b;
}

/* RUN prog [args]: start a program without waiting (GEM programs beside
 * the others); rc 0 started, 10 not */
static long run_background(const char *cmd, long cmdlen)
{
    char prog[256], *args;
    long i = 0, n;
    int r;
    while (i < cmdlen && cmd[i] == ' ') i++;
    n = i;
    while (i < cmdlen && cmd[i] != ' ') i++;
    if (i == n || i - n > 255) return 10;
#ifdef ATARI
    if (!find_prog(prog, sizeof(prog), cmd + n, i - n)) return 10;
#else
    memcpy(prog, cmd + n, (size_t)(i - n));
    prog[i - n] = 0;
#endif
    while (i < cmdlen && cmd[i] == ' ') i++;
    args = (char *)malloc((size_t)(cmdlen - i) + 1);
    if (!args) return 10;
    memcpy(args, cmd + i, (size_t)(cmdlen - i));
    args[cmdlen - i] = 0;
    r = rxs_launch(prog, args);
    free(args);
    return r == 0 ? 0 : 10;
}

static long run_command(const char *cmd, long cmdlen)
{
    {   /* RUN: in the background */
        long i = 0;
        while (i < cmdlen && cmd[i] == ' ') i++;
        if (cmdlen - i > 4 && (cmd[i] == 'R' || cmd[i] == 'r') && (cmd[i + 1] == 'U' || cmd[i + 1] == 'u') &&
            (cmd[i + 2] == 'N' || cmd[i + 2] == 'n') && cmd[i + 3] == ' ')
            return run_background(cmd + i + 4, cmdlen - i - 4);
    }
#ifdef ATARI
    char prog[256];
    const char *sh = getenv("SHELL");
    long i = 0, n;
    if (sh && *sh) {
        char *a = (char *)malloc((size_t)cmdlen + 4);
        long r;
        if (!a) return -39;
        memcpy(a, "-c ", 3);
        memcpy(a + 3, cmd, (size_t)cmdlen);
        r = run_prog(sh, a, cmdlen + 3);
        free(a);
        return r;
    }
    while (i < cmdlen && cmd[i] == ' ') i++;
    n = i;
    while (i < cmdlen && cmd[i] != ' ') i++;
    if (i == n || !find_prog(prog, sizeof(prog), cmd + n, i - n)) return -33;  /* EFILNF */
    if (i < cmdlen) i++;
    return run_prog(prog, cmd + i, cmdlen - i);
#else
    char *buf = (char *)malloc((size_t)cmdlen + 1);
    int r;
    if (!buf) return -1;
    memcpy(buf, cmd, (size_t)cmdlen);
    buf[cmdlen] = 0;
    r = system(buf);
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
    free(buf);
    return r;
#endif
}

int rx_default_host(Rx *rx, const char *env, const char *cmd, long cmdlen,
                    int wantres, long *rc, char **res, long *reslen)
{
    *res = 0;
    *reslen = 0;
    if (eqi(env, "COMMAND")) {
        *rc = run_command(cmd, cmdlen);
        return 0;
    }
    if (eqi(env, "REXX")) {
        char name[256], path[512];
        long i = 0, n = 0;
        Str *arg[1];
        int ok, r;
        while (i < cmdlen && cmd[i] == ' ') i++;
        while (i < cmdlen && cmd[i] != ' ' && n < 255) name[n++] = cmd[i++];
        name[n] = 0;
        if (i < cmdlen) i++;
        if (!n || !rx_find_program(rx->ses, name, path, sizeof(path))) { *rc = 5; return 0; }
        arg[0] = str_new(rx, cmd + i, cmdlen - i);
        r = rx_run_file(rx->ses, rx, path, 0, arg, 1, wantres, res, reslen, "REXX", &ok);
        str_unref(rx, arg[0]);
        *rc = ok ? r : (r > 0 ? r : 10);
        return 0;
    }
    /* a program's port, through REXXD */
    switch (rxs_send(env, cmd, cmdlen, wantres, rc, res, reslen, &rx->ses->brk[0])) {
    case RXS_NOPORT: return -1;                 /* error 13 */
    case RXS_BREAK:
    case RXS_NOMEM:  *rc = RXS_RC_FATAL; break;
    }
    return 0;
}
