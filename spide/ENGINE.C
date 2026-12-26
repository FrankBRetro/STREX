/* Runs a script: RXMAIN.C of the folder above, with this program's window behind the interpreter's hooks.
 * Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see ../LICENSE) */
#define __MINT__ 1
#include <port.h>
#include <portform.h>
#define main old_main
#include "../src/rxmain.c"
#undef main
#include "ENGINE.H"

static long last;
static int running;

static long say(const char *p, long n)
{
    out_text(p, n);
    return n;
}

static void look(void)                          /* the clock costs a Supexec, events a call of the AES */
{
    long now = plat_ms();
    if (now - last >= 40 || now < last)
    {
        last = now;
        if (!out_alive())
        {
            ses.brk[0] = 1;
        }
    }
}

static long ask(char *buf, long size)
{
    char a[80];
    long n;
    a[0] = 0;
    if (!out_question(a, sizeof a))
    {
        ses.brk[0] = 1;
    }
    n = strlen(a);
    n = n > size - 2 ? size - 2 : n;
    memcpy(buf, a, n);
    buf[n++] = '\n';
    out_text(buf, n);
    return n;
}

static void rest(long ms)
{
    long end = plat_ms() + ms;
    while (!ses.brk[0])
    {
        long left = end - plat_ms();
        if (left <= 0)
        {
            break;
        }
        evnt_timer(left > 20 ? 20 : left);
        if (!out_alive())
        {
            ses.brk[0] = 1;
        }
    }
}

static void clause(RxSession *s, long line, long lines)
{
    static int often;
    (void)s;
    if (!(++often & 63))
    {
        out_at(line, lines);
        look();
    }
}

static void progress(RxSession *s, long done, long total, const char *text, long n)
{
    char b[80];
    (void)s;
    n = !text ? 0 : n > 79 ? 79 : n;
    memcpy(b, text ? text : "", n);
    b[n] = 0;
    out_progress(done, total, b);
    look();
}

static const char *window(RxSession *s, const char *mode)
{
    static const char *const names[] = { "SHOW", "BAR", "HIDE" };
    (void)s;
    return names[out_window(!mode ? -1 : !strcmp(mode, "HIDE") ? 2 : !strcmp(mode, "BAR") ? 1 : 0)];
}

/* messages that come while the kit waits for an answer: the forms' have been dealt with (portform.h) */
static void others(short *msg)
{
    (void)msg;
}

int engine_run(const char *path, const char *args, const char *host, long kbytes)
{
    int rc;
    rxs_client_attach(aes_info(2), others);
    plat_conout = say;
    plat_conin = ask;
    plat_wait = rest;
    rx_session_init(&ses);
    ses.memlimit = kbytes * 1024;
    ses.stacklimit = 440 * 1024L;               /* of the 512 KB in the Makefile */
    ses.poll = clause;
    ses.progress = progress;
    ses.window = window;
    running = 1;
    rc = run_one(NULL, path, args, 0, NULL, 0, *host ? host : NULL);
    running = 0;
    rx_session_free(&ses);
    return rc;
}

void engine_stop(void)
{
    if (running)
    {
        ses.brk[0] = 1;
    }
}

long engine_ms(void)
{
    return plat_ms();
}

void engine_end(void)                           /* the AES connection is the forms' */
{
    engine_stop();
}
