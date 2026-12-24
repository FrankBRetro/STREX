/*
 * STREX - rexxd.c: REXXD, the resident process (STREX's RexxMast).
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * Phase 2, part 1: the port registry.  Programs register a base name
 * ("EDWORD") and get the first free unit ("EDWORD.1"); scripts look a
 * port up to find which program has it.  Commands then go straight from
 * the script to the program (see rexxst.h), so REXXD is not in the way
 * of every command and stays small.
 *
 * Atari: a GEM program with no window (REXXD.PRG; run it from the AUTO
 * start-up of MultiTOS/XaAES/MagiC, e.g. GEM.CNF "run C:\STREX\REXXD.PRG"
 * or MagiC's START folder).  When it starts it tells every running
 * program (RXS_HELLO), so programs started before it register then.
 *
 * Host builds: a Unix socket server in $STREX_DIR (default
 * /tmp/strex-<uid>); a registration lasts as long as its connection.
 */
#include <stdlib.h>
#include <string.h>
#include "rexxst.h"

#define MAXPORTS 32

typedef struct Port {
    char  base[9];
    short unit;                 /* 0: free slot                          */
    short apid;                 /* Atari: the host's ap_id               */
    int   fd;                   /* host builds: registration connection  */
    int   up;                   /* host builds: socket ready             */
} Port;

static Port ports[MAXPORTS];

static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

static void port_name(const Port *p, char *buf)
{
    char *s = buf;
    strcpy(s, p->base);
    s += strlen(s);
    *s++ = '.';
    if (p->unit >= 10) *s++ = (char)('0' + p->unit / 10);
    *s++ = (char)('0' + p->unit % 10);
    *s = 0;
}

static int same(const char *a, const char *b)
{
    while (*a && *b) if (up((unsigned char)*a++) != up((unsigned char)*b++)) return 0;
    return *a == *b;
}

/* a new port for base; returns it, or NULL when full */
static Port *add_port(const char *name)
{
    int i, u, used;
    Port *free_slot = 0;
    char base[9];
    for (i = 0; i < 8 && name[i]; i++) base[i] = name[i];      /* 8 at most */
    base[i] = 0;
    for (i = 0; i < MAXPORTS; i++) if (!ports[i].unit && !free_slot) free_slot = &ports[i];
    if (!free_slot) return 0;
    /* port names are 10 characters at most: an 8 character base, .1 to .9 */
    for (u = 1; u < (strlen(base) >= 8 ? 10 : 100); u++) {
        for (used = 0, i = 0; i < MAXPORTS; i++)
            if (ports[i].unit == u && same(ports[i].base, base)) used = 1;
        if (!used) break;
    }
    if (u == (strlen(base) >= 8 ? 10 : 100)) return 0;
    memset(free_slot, 0, sizeof(Port));
    for (i = 0; i < 8 && base[i]; i++) free_slot->base[i] = (char)up((unsigned char)base[i]);
    free_slot->unit = (short)u;
    free_slot->fd = -1;
    return free_slot;
}

static Port *find_port(const char *name)
{
    char buf[RXS_NAMEMAX + 4];
    int i;
    for (i = 0; i < MAXPORTS; i++)
        if (ports[i].unit) {
            port_name(&ports[i], buf);
            if (same(buf, name)) return &ports[i];
        }
    return 0;
}

/* ===================================================================== */
#if defined(__MINT__) || defined(__atarist__)
/* ===================================================================== */
#include <mint/osbind.h>
#include <mint/mintbind.h>
#include <gem.h>

static short me;

static int alive(short apid)
{
    if (aes_global[0] < 0x400) return 1;
    return appl_find((char *)(0xFFFE0000UL | (unsigned short)apid)) >= 0;
}

/* forget ports of programs that ended without unregistering */
static void purge(void)
{
    int i;
    for (i = 0; i < MAXPORTS; i++)
        if (ports[i].unit && !alive(ports[i].apid)) ports[i].unit = 0;
}

static void answer(short to, short type, short w3, const char *name)
{
    short m[8];
    memset(m, 0, sizeof m);
    m[0] = type;
    m[1] = me;
    m[3] = w3;
    strncpy((char *)(m + 4), name, 8);
    appl_write(to, 16, m);
}

static void name_of(const short *msg, char *buf)
{
    memcpy(buf, msg + 3, 10);
    buf[10] = 0;
}

/* RXS_HELLO to every running program (AES 4: appl_search) */
static void hello_all(void)
{
    char name[10];
    short type, id, mode = 0;
    if (aes_global[0] < 0x400) return;
    while (appl_search(mode, name, &type, &id)) {
        mode = 1;
        if (id != me) {
            short m[8];
            memset(m, 0, sizeof m);
            m[0] = RXS_HELLO;
            m[1] = me;
            appl_write(id, 16, m);
        }
    }
}

static long jar_hit;
static long jar_look(void)
{
    long *jar = *(long **)0x5a0L;
    jar_hit = 0;
    if (jar) for (; jar[0]; jar += 2) if (jar[0] == 0x4D694E54L /* MiNT */) { jar_hit = 1; break; }
    return 0;
}
static int mint_here(void) { Supexec(jar_look); return (int)jar_hit; }

int main(void)
{
    short msg[8];
    char name[RXS_NAMEMAX + 4];
    me = appl_init();
    if (me < 0) return 1;
    if (appl_find("REXXD   ") != me) { appl_exit(); return 0; }    /* already running */
    /* MiNT: a little above the other programs, so lookups are answered at
     * once however busy the machine is (STREX_BOOST, default 2, 0 not) */
    {
        const char *e = getenv("STREX_BOOST");
        int b = e && *e ? atoi(e) : 2;
        if (b > 20) b = 20;
        if (b > 0 && mint_here()) (void)Prenice(Pgetpid(), -b);
    }
    if (aes_global[1] != 1) {
        static char title[] = "  STREX REXXD";
        menu_register(me, title);
    }
    hello_all();
    for (;;) {
        Port *p;
        evnt_mesag(msg);
        switch (msg[0]) {
        case RXS_REGISTER:
            name_of(msg, name);
            purge();
            p = name[0] ? add_port(name) : 0;
            if (p) p->apid = msg[1];
            answer(msg[1], RXS_REGISTERED, p ? p->unit : -1, name);
            break;
        case RXS_UNREGISTER:
            name_of(msg, name);
            p = find_port(name);
            if (p && p->apid == msg[1]) p->unit = 0;
            break;
        case RXS_LOOKUP:
            name_of(msg, name);
            p = find_port(name);
            if (p && !alive(p->apid)) { p->unit = 0; p = 0; }
            answer(msg[1], RXS_PORT, p ? p->apid : -1, name);
            break;
        case AP_TERM:
            appl_exit();
            return 0;
        }
    }
}

/* ===================================================================== */
#else
/* ===================================================================== */
#include <stdio.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/un.h>

#define MAXCONN 64

static char path[110];
static void on_term(int sig) { (void)sig; unlink(path); _exit(0); }

int main(void)
{
    struct sockaddr_un a;
    char dir[150];
    const char *e = getenv("STREX_DIR");
    int lfd, conn[MAXCONN], nconn = 0, i;
    if (e && *e) snprintf(dir, sizeof dir, "%s", e);
    else snprintf(dir, sizeof dir, "/tmp/strex-%ld", (long)getuid());
    mkdir(dir, 0700);
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(dir) + 7 > sizeof a.sun_path) { fprintf(stderr, "rexxd: STREX_DIR too long\n"); return 1; }
    strcpy(a.sun_path, dir);
    strcat(a.sun_path, "/REXXD");
    strcpy(path, a.sun_path);
    lfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (lfd < 0) return 1;
    /* another REXXD answering?  then leave it be */
    if (connect(lfd, (struct sockaddr *)&a, sizeof a) == 0) { close(lfd); return 0; }
    close(lfd);
    unlink(path);
    lfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (lfd < 0 || bind(lfd, (struct sockaddr *)&a, sizeof a) < 0 || listen(lfd, 16) < 0) {
        perror("rexxd");
        return 1;
    }
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
    signal(SIGPIPE, SIG_IGN);
    for (;;) {
        fd_set fs;
        int max = lfd;
        FD_ZERO(&fs);
        FD_SET(lfd, &fs);
        for (i = 0; i < nconn; i++) { FD_SET(conn[i], &fs); if (conn[i] > max) max = conn[i]; }
        if (select(max + 1, &fs, 0, 0, 0) < 0) { if (errno == EINTR) continue; return 1; }
        if (FD_ISSET(lfd, &fs)) {
            int fd = accept(lfd, 0, 0);
            if (fd >= 0) { if (nconn < MAXCONN) conn[nconn++] = fd; else close(fd); }
        }
        for (i = 0; i < nconn; i++) {
            char line[80], name[RXS_NAMEMAX + 4];
            int fd = conn[i], n = 0, k, keep = 0;
            Port *p;
            if (!FD_ISSET(fd, &fs)) continue;
            /* one short line per read: requests are tiny */
            while (n < (int)sizeof line - 1) {
                k = (int)read(fd, line + n, 1);
                if (k <= 0) { n = -1; break; }
                if (line[n] == '\n') break;
                n++;
            }
            if (n < 0) {                            /* closed: drop its port */
                for (k = 0; k < MAXPORTS; k++) if (ports[k].unit && ports[k].fd == fd) ports[k].unit = 0;
                close(fd);
                conn[i--] = conn[--nconn];
                continue;
            }
            line[n] = 0;
            if (!strncmp(line, "REG ", 4) && (p = add_port(line + 4)) != 0) {
                p->fd = fd;
                port_name(p, name);
                dprintf(fd, "OK %s\n", name);
                keep = 1;
            } else if (!strncmp(line, "REG ", 4)) {
                dprintf(fd, "NO\n");
                keep = 1;
            } else if (!strcmp(line, "UP")) {
                for (k = 0; k < MAXPORTS; k++) if (ports[k].unit && ports[k].fd == fd) ports[k].up = 1;
                keep = 1;
            } else if (!strncmp(line, "LOOK ", 5)) {
                p = find_port(line + 5);
                dprintf(fd, p && p->up ? "OK\n" : "NO\n");
            }
            if (!keep) {
                for (k = 0; k < MAXPORTS; k++) if (ports[k].unit && ports[k].fd == fd) keep = 1;
            }
            if (!keep) { close(fd); conn[i--] = conn[--nconn]; }
        }
    }
}
#endif
