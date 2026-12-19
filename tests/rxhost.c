/*
 * STREX - tests/rxhost.c: a host program for the IPC tests (host builds).
 * Copyright (c) 2026 Francis C Bullen. MIT licence (see LICENSE).
 * Opens port RXTEST.n, prints its name, and answers:
 *   ECHO text   result: text          ADD a b   result: a+b
 *   FAIL        rc 10                 LONG n    result: n x's
 *   SLOW text   answered later (rxs_defer / rxs_reply): result "later text"
 *   QUIT        rc 0, then exits      anything else: rc 20
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/rexxst.h"

static int quit;
static void *slow_ticket;
static char slow_text[64];

static long cmd(void *user, char *c, RxsResult *res)
{
    char buf[64];
    (void)user;
    if (!strncmp(c, "ECHO ", 5)) { rxs_set_result(res, c + 5, -1); return 0; }
    if (!strncmp(c, "ADD ", 4)) {
        long a = 0, b = 0;
        sscanf(c + 4, "%ld %ld", &a, &b);
        sprintf(buf, "%ld", a + b);
        rxs_set_result(res, buf, -1);
        return 0;
    }
    if (!strcmp(c, "FAIL")) return RXS_RC_ERROR;
    if (!strncmp(c, "LONG ", 5)) {
        long n = atol(c + 5);
        char *s = (char *)malloc((size_t)n + 1);
        memset(s, 'x', (size_t)n);
        rxs_set_result(res, s, n);
        free(s);
        return 0;
    }
    if (!strncmp(c, "SLOW ", 5)) {
        slow_ticket = rxs_defer(res);
        if (!slow_ticket) return RXS_RC_WARN;
        snprintf(slow_text, sizeof slow_text, "later %s", c + 5);
        return RXS_DEFERRED;
    }
    if (!strcmp(c, "QUIT")) { quit = 1; return 0; }
    return RXS_RC_FATAL;
}

int main(void)
{
    RxsPort *p = rxs_open("RxTest", 0, cmd, 0);
    if (!p || !rxs_name(p)[0]) { fprintf(stderr, "rxhost: no port\n"); return 1; }
    printf("%s\n", rxs_name(p));
    fflush(stdout);
    while (!quit) {
        rxs_poll(p, slow_ticket ? 200 : 1000);
        if (slow_ticket) { rxs_reply(p, slow_ticket, 0, slow_text, -1); slow_ticket = 0; }
    }
    rxs_close(p);
    return 0;
}
