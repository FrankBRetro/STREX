/*
 * STREX - rxmain.c: the RX command (RX.TTP on the Atari; RX.PRG is the
 * same with a GEM window for the output and a progress bar, rxgem.c).
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 *   rx [-m kbytes] [-p host] program [argument string...]
 *   rx [-m kbytes] [-p host] -e "source" [argument string...]
 *
 * The program is searched for as given, then with .REX, in the current
 * directory and then along REXXPATH (default C:\REXX on the Atari).
 * Everything after the program name becomes the single argument string,
 * as with ARexx's RX.  The exit status is the program's return code.
 *
 *   -m kbytes  cap the program's heap (default 256 KB on the Atari,
 *              unlimited elsewhere; 0 = unlimited)
 *   -p host    initial host address (default REXX)
 *   -q         RX.PRG: close the window when the program ends
 *
 * RX.PRG with no program: a script from the file selector, and its
 * arguments from a dialog.  When a script ends, RX.PRG's Run... button
 * runs another in the same window, in a fresh session.
 */
#include <stdlib.h>
#include <string.h>
#include "rexx.h"
#include "rexxst.h"

#if defined(__MINT__)
long _stksize = 96L * 1024;             /* C stack for nested calls        */
#define DEFLIMIT (256L * 1024)
#define STACKUSE (80L * 1024)           /* leave 16 KB for leaf routines   */
#else
#define DEFLIMIT 0L
#define STACKUSE (6L * 1024 * 1024)
#endif

static RxSession ses;

static long rx_atol(const char *s)
{
    long v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
    return v;
}

static void on_int(void)
{
    ses.brk[0] = 1;
}

static void usage(void)
{
    plat_puts(RX_NAME " " RX_VERSION " - ARexx compatible interpreter for Atari ST/MiNT" RX_EOL
              "Copyright (c) 2026 Francis C Bullen. MIT licence." RX_EOL
              "usage: rx [-m kbytes] [-p host] [-q] program [args]" RX_EOL
              "       rx [-m kbytes] [-p host] [-q] -e \"source\" [args]" RX_EOL);
}

/* the end: RX.PRG's window shows how it went; then the AES is let go */
static int finish(int rc)
{
#ifdef RX_GEM
    /* -1: nothing was run (the file selector cancelled): the window goes
     * at once */
    rxg_end(rc);
#else
    rxs_client_exit();
#endif
    return rc < 0 ? 0 : rc;
}

static char *join(int argc, char **argv, int from)
{
    long n = 1;
    int i;
    char *s;
    for (i = from; i < argc; i++) n += (long)strlen(argv[i]) + 1;
    s = (char *)malloc((size_t)n);
    if (!s) return 0;
    s[0] = 0;
    for (i = from; i < argc; i++) {
        if (i > from) strcat(s, " ");
        strcat(s, argv[i]);
    }
    return s;
}

/* one script (or -e source); the session is freed by the caller */
static int run_one(const char *src, const char *pname, const char *given,
                   int argc, char **argv, int i, const char *host)
{
    int rc;
    char path[512];
    char *arg;

    if (src) {
        arg = join(argc, argv, i);
        rc = rx_run_string(&ses, src, (long)strlen(src), arg && *arg ? arg : 0, host);
        free(arg);
    } else {
        Str *a[1];
        Rx *tmp;
        int ok;
        volatile int n = 0;
        if (!rx_find_program(&ses, pname, path, sizeof(path))) {
            plat_puts("+++ Error 1: Program not found: ");
            plat_puts(pname);
            plat_puts(RX_EOL);
            return 5;
        }
        if (given) {
            arg = (char *)malloc(strlen(given) + 1);
            if (arg) strcpy(arg, given);
        } else arg = join(argc, argv, i + 1);
        /* the argument string is passed through a scratch Rx so that it
         * lives in tracked memory like every other string */
        tmp = rx_new(&ses, 0);
        {
            jmp_buf jb;
            tmp->jb = &jb;
            if (setjmp(jb)) { rx_delete(tmp); free(arg); return 20; }
            if (arg && *arg) { a[0] = str_cstr(tmp, arg); n = 1; }
            tmp->jb = 0;
        }
        rc = rx_run_file(&ses, 0, path, 0, a, n, 0, 0, 0, host, &ok);
        rx_delete(tmp);
        free(arg);
    }
    return rc;
}

int main(int argc, char **argv)
{
    int i = 1, rc, quiet = 0;
    const char *volatile host = 0;
    const char *pname = 0, *given = 0;
    const char *src = 0;
    long memlimit;
#ifdef RX_GEM
    static char chosen[256], cargs[64];
#endif

    rx_session_init(&ses);
    ses.memlimit = DEFLIMIT;
    ses.stacklimit = STACKUSE;
    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        if (!strcmp(argv[i], "-m") && i + 1 < argc) { ses.memlimit = rx_atol(argv[i + 1]) * 1024L; i += 2; }
        else if (!strcmp(argv[i], "-p") && i + 1 < argc) { host = argv[i + 1]; i += 2; }
        else if (!strcmp(argv[i], "-e") && i + 1 < argc) { src = argv[i + 1]; i += 2; break; }
        else if (!strcmp(argv[i], "-q")) { quiet = 1; i++; }
        else if (!strcmp(argv[i], "--")) { i++; break; }
        else break;
    }
    memlimit = ses.memlimit;
#ifdef RX_GEM
    /* no AES: on without the window, as RX.TTP */
    rxg_start(&ses, src ? "-e" : i < argc ? argv[i] : 0, quiet);
#endif
    (void)quiet;
    (void)memlimit;
    if (i < argc && argv[i][0] == '-' && argv[i][1] && !src) { usage(); return finish(20); }
    if (i < argc) pname = argv[i];
#ifdef RX_GEM
    if (!src && !pname) {                       /* the file selector */
        if (!rxg_choose(chosen, (long)sizeof chosen, cargs, (long)sizeof cargs)) {
            rx_session_free(&ses);
            return finish(-1);                  /* cancelled: just go */
        }
        pname = chosen;
        given = cargs;
    }
#endif
    if (!src && !pname) { usage(); return finish(20); }
    plat_onint(on_int);

    for (;;) {
        rc = run_one(src, pname, given, argc, argv, i, host);
        rx_session_free(&ses);
#ifdef RX_GEM
        /* Run... in the window: another script, in a fresh session */
        if (rxg_next(rc, chosen, (long)sizeof chosen, cargs, (long)sizeof cargs)) {
            rx_session_init(&ses);
            ses.memlimit = memlimit;
            ses.stacklimit = STACKUSE;
            rxg_hook(&ses);
            src = 0;
            pname = chosen;
            given = cargs;
            continue;
        }
#endif
        return finish(rc);
    }
}
