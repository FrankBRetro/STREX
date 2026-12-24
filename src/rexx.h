/*
 * STREX - an ARexx-compatible REXX interpreter for Atari ST/STE/TT/Falcon
 * running TOS, MiNT or MultiTOS.
 *
 * Copyright (c) 2026 Francis C Bullen
 * Released under the MIT licence - see LICENSE.
 *
 * rexx.h - shared definitions for the interpreter core.
 *
 * Design notes
 *  - The core is fully re-entrant: every piece of state lives in an Rx
 *    (one per running program) or an RxSession (shared by all programs
 *    in one process).  No writable globals, so the later REXXD resident
 *    process can run many scripts in one copy of the code.
 *  - Every allocation made for a program goes through rx_alloc() and is
 *    linked into that program's block list.  When the program ends the
 *    whole list is freed (ARexx-style automatic resource tracking), and
 *    an optional per-program byte limit keeps runaway scripts from
 *    eating a 4 MB machine.
 *  - Arithmetic is decimal and done in software (no FPU, no float
 *    library), with a fast path for small whole numbers.
 */
#ifndef STREX_REXX_H
#define STREX_REXX_H

#include <stddef.h>
#include <setjmp.h>

#define RX_NAME        "STREX"
#define RX_VERSION     "V0.12"
#define RX_DEFEXT      "REX"          /* 8.3 friendly default extension */
#define RX_MAXDIGITS   100            /* NUMERIC DIGITS upper limit      */
#define RX_DEFDIGITS   9
#define RX_MAXNEST     64             /* subexpression nesting limit     */
#define RX_MAXCALL     250            /* internal call depth limit       */
#define RX_MAXARGS     15             /* built-in / external arg limit   */

/* ------------------------------------------------------------------ */
/* Strings                                                              */
/* ------------------------------------------------------------------ */
typedef struct Str {
    long len;
    long ref;
    char d[1];                  /* len bytes then a NUL                 */
} Str;

/* ------------------------------------------------------------------ */
/* Program representation                                               */
/* ------------------------------------------------------------------ */
enum { T_SYM = 1, T_STR, T_OP, T_LP, T_RP, T_COMMA };
#define TF_SPACE  1             /* whitespace before this token         */
#define TF_CONST  2             /* symbol starts with digit or '.'      */

enum {
    OP_NONE = 0,
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_IDIV, OP_REM, OP_POW,
    OP_CAT,
    OP_EQ, OP_NE, OP_GT, OP_GE, OP_LT, OP_LE,
    OP_SEQ, OP_SNE, OP_SGT, OP_SGE, OP_SLT, OP_SLE,
    OP_AND, OP_OR, OP_XOR, OP_NOT
};

typedef struct Tok {
    long off;                   /* offset of text in prog->pool         */
    unsigned short len;         /* text length, or OP_ code for T_OP    */
    unsigned char type;
    unsigned char flags;
} Tok;

enum { CL_LABEL = 1, CL_ASSIGN, CL_INSTR, CL_CMD };

enum {
    KW_NONE = 0,
    KW_ADDRESS, KW_ARG, KW_BREAK, KW_CALL, KW_DO, KW_DROP, KW_ECHO,
    KW_ELSE, KW_END, KW_EXIT, KW_IF, KW_INTERPRET, KW_ITERATE, KW_LEAVE,
    KW_NOP, KW_NUMERIC, KW_OPTIONS, KW_OTHERWISE, KW_PARSE, KW_PROCEDURE,
    KW_PULL, KW_PUSH, KW_QUEUE, KW_RETURN, KW_SAY, KW_SELECT, KW_SHELL,
    KW_SIGNAL, KW_THEN, KW_TRACE, KW_UPPER, KW_WHEN
};

typedef struct Clause {
    long tok, ntok;             /* token range                          */
    long line;                  /* source line of first token           */
    long s0, s1;                /* source text range (for tracing)      */
    long next;                  /* clause after this whole statement    */
    long aux, aux2;             /* structure links (END, THEN, ELSE...) */
    unsigned char kind, kw;
} Clause;

typedef struct Label {
    long off;
    long len;
    long cl;
} Label;

typedef struct Prog {
    char   *src;   long srclen;
    char   *pool;  long poollen, poolcap;
    Tok    *toks;  long ntoks, tokcap;
    Clause *cl;    long ncl, clcap;
    Label  *labels; long nlabels, labcap;
    long    nlines;
} Prog;

/* ------------------------------------------------------------------ */
/* Variables                                                            */
/* ------------------------------------------------------------------ */
typedef struct Var {
    struct Var *next;
    struct VarTab *alias;       /* exposed: real variable lives there   */
    Str *val;                   /* NULL = dropped / uninitialised       */
    unsigned long hash;
    long nlen;
    char name[1];
} Var;

typedef struct VarTab {
    Var **b;
    long nb, count;
} VarTab;

/* ------------------------------------------------------------------ */
/* Session (shared by all programs in one process)                      */
/* ------------------------------------------------------------------ */
typedef struct RxLine { struct RxLine *next; long len; char d[1]; } RxLine;
typedef struct RxClip { struct RxClip *next; char *name; char *val; long vlen; } RxClip;
typedef struct RxLib  { struct RxLib *next; char *name; long pri, off, ver; } RxLib;

struct Rx;

/* Host command hook.  Return 0 if the environment exists (rc and
 * optional result filled in; *res must be malloc()ed), -1 if the host
 * environment is unknown (gives error 13). */
typedef int (*RxHostFn)(struct Rx *rx, const char *env,
                        const char *cmd, long cmdlen, int wantres,
                        long *rc, char **res, long *reslen);

typedef struct RxSession {
    RxLine *qhead, *qtail;      /* PUSH/QUEUE stack                     */
    long    qcount;
    RxClip *clips;              /* Clip List                            */
    RxLib  *libs;               /* Library List (names only for now)    */
    RxHostFn host;
    void   *hostdata;
    volatile int halt;          /* external HALT request                */
    volatile int brk[4];        /* BREAK_C .. BREAK_F                   */
    long    memlimit;           /* per-program heap cap, 0 = none       */
    long    stacklimit;         /* C stack bytes usable for nesting      */
    char   *stackbase;          /* set by the outermost program run      */
    const char *rexxpath;       /* search path for external programs    */
    /* a front end's hooks (RX.PRG's window), or 0: poll at every clause
     * with the line reached and the program's last line; progress from
     * PROGRESS(done, total, text) */
    void  (*poll)(struct RxSession *s, long line, long lines);
    void  (*progress)(struct RxSession *s, long done, long total, const char *text, long textlen);
    /* RXWINDOW(mode): SHOW, BAR or HIDE; returns the mode before */
    const char *(*window)(struct RxSession *s, const char *mode);
} RxSession;

/* ------------------------------------------------------------------ */
/* Per-program state                                                    */
/* ------------------------------------------------------------------ */
typedef struct Blk { struct Blk *prev, *next; long size; } Blk;

/* Buffered file on a GEMDOS handle (POSIX fd on host builds). */
typedef struct PFile {
    long h;                     /* handle, -1 when closed               */
    int  tty, init;             /* console input uses Cconrs            */
    int  rpos, rlen;            /* read buffer state                    */
    char buf[256];
} PFile;

enum { PF_SET = 0, PF_CUR = 1, PF_END = 2 };

#if defined(__MINT__) || defined(__atarist__)
#define RX_EOL "\r\n"
#else
#define RX_EOL "\n"
#endif

typedef struct RxFile {
    struct RxFile *next;
    Str  *name;
    PFile *fp;                  /* &own, or the shared stdin/stdout     */
    int   eof, mode, std;
    PFile own;
} RxFile;

/* trace settings */
enum { TR_OFF = 0, TR_NORMAL, TR_ERRORS, TR_COMMANDS, TR_LABELS,
       TR_ALL, TR_RESULTS, TR_INTER, TR_SCAN };

/* conditions (also bit numbers in Frame.sigon) */
enum { C_BREAK_C = 0, C_BREAK_D, C_BREAK_E, C_BREAK_F, C_ERROR, C_HALT,
       C_IOERR, C_NOVALUE, C_SYNTAX, C_NCOND };

typedef struct Frame {
    struct Frame *up;
    VarTab *vars;
    int    ownvars;             /* PROCEDURE created vars                */
    int    procdone;
    int    internal;            /* internal routine activation           */
    int    calltype;            /* 0 command, 1 function, 2 CALL         */
    Str  **args;
    int    nargs;
    int    digits, fuzz, form;  /* form: 0 scientific, 1 engineering     */
    int    trace, tinter, tinhibit;
    long   tskip;
    Str   *addr, *paddr;
    unsigned sigon;
    long   failat;
    Str   *prompt;
    int    results;
} Frame;

typedef struct Rx {
    RxSession *ses;
    struct Rx *parent;
    /* memory */
    Blk  *blocks;
    long  used, peak, limit;
    /* program */
    Prog *prog;
    Frame *fr;
    jmp_buf *jb;
    /* error / unwinding state */
    int   errcode;              /* ARexx error number                    */
    long  errline;              /* line for errors found while scanning  */
    int   cond;                 /* condition being raised, -1 none       */
    int   exiting;              /* EXIT in progress                      */
    int   terminating;          /* untrapped error in progress           */
    Str  *ret;                  /* EXIT / RETURN value                   */
    int   hasret;
    const char *ctlname;        /* LEAVE/ITERATE name                    */
    long  ctllen;
    long  sigtarget;            /* SIGNAL target clause                  */
    int   depth, exprdepth, ctldepth;
    int   indebug;              /* executing interactive trace input     */
    /* current position */
    Prog *cprog;
    long  cclause;
    /* invocation */
    Str  *called, *resolved;
    int   invtype;              /* 0 command, 1 function                 */
    int   wantres;
    /* misc */
    RxFile *files;
    unsigned long seed;
    long  t0;                   /* TIME('E') base, ms                    */
    int   tset;
    int   rc;                   /* final return code                     */
} Rx;

/* status codes returned by the executor */
enum { S_NORM = 0, S_LEAVE, S_ITER, S_BREAK, S_RETURN, S_EXIT, S_SIGNAL };

/* ------------------------------------------------------------------ */
/* rxmem.c                                                              */
/* ------------------------------------------------------------------ */
void *rx_alloc(Rx *rx, long n);
void *rx_realloc(Rx *rx, void *p, long n);
void  rx_free(Rx *rx, void *p);
void  rx_freeall(Rx *rx);
Str  *str_new(Rx *rx, const char *s, long len);
Str  *str_alloc(Rx *rx, long len);
Str  *str_cstr(Rx *rx, const char *s);
Str  *str_long(Rx *rx, long v);
Str  *str_ref(Str *s);
void  str_unref(Rx *rx, Str *s);
Str  *str_cat(Rx *rx, Str *a, Str *b, int blank);
Str  *str_upper(Rx *rx, Str *s);
int   str_eqc(Str *s, const char *c);
long  rx_ltoa(long v, char *buf);

/* ------------------------------------------------------------------ */
/* rxlex.c                                                              */
/* ------------------------------------------------------------------ */
Prog *rx_compile(Rx *rx, const char *src, long len, long baseline);
void  rx_prog_free(Rx *rx, Prog *p);
long  rx_find_label(Prog *p, const char *name, long len);
const char *rx_kwname(int kw);
int   rx_x2c(const char *in, long n, char *out, long *outn, int bin);
#define TOKTXT(p, t)  ((p)->pool + (t)->off)

/* ------------------------------------------------------------------ */
/* rxnum.c                                                              */
/* ------------------------------------------------------------------ */
int   rx_isnum(Rx *rx, Str *s);
int   rx_getlong(Str *s, long *v);          /* plain whole number      */
long  rx_whole(Rx *rx, Str *s, int err);    /* whole number or error   */
Str  *rx_arith(Rx *rx, int op, Str *a, Str *b);
Str  *rx_prefix(Rx *rx, int op, Str *a);
int   rx_numcmp(Rx *rx, Str *a, Str *b, int *res);   /* 1 if numeric   */
int   rx_bool(Rx *rx, Str *s);
Str  *rx_normnum(Rx *rx, Str *s);           /* +s                      */
Str  *rx_format(Rx *rx, Str *n, long before, long after);
Str  *rx_trunc(Rx *rx, Str *n, long dec);
Str  *rx_randu(Rx *rx);

/* ------------------------------------------------------------------ */
/* rxvar.c                                                              */
/* ------------------------------------------------------------------ */
VarTab *vt_new(Rx *rx, long nb);
void    vt_free(Rx *rx, VarTab *t);
Str    *var_get(Rx *rx, VarTab *t, const char *n, long len);
void    var_set(Rx *rx, VarTab *t, const char *n, long len, Str *v);
void    var_drop(Rx *rx, VarTab *t, const char *n, long len);
void    var_expose(Rx *rx, VarTab *nt, VarTab *old, const char *n, long len);
Str    *var_derive(Rx *rx, const char *n, long len);  /* compound name */
int     rx_issymbol(const char *s, long len);
void    rx_setvar(Rx *rx, const char *n, Str *v);     /* simple name   */
void    rx_dropvar(Rx *rx, const char *n);
Str    *rx_lookup(Rx *rx, const char *n, long len, int *found);

/* ------------------------------------------------------------------ */
/* rxexpr.c                                                             */
/* ------------------------------------------------------------------ */
Str  *rx_eval(Rx *rx, Prog *p, long *pos, long end, const char *const *stop);
Str  *rx_evalall(Rx *rx, Prog *p, long pos, long end);
Str  *rx_symval(Rx *rx, Prog *p, Tok *t);
Str  *rx_function(Rx *rx, const char *name, long nlen, int literal,
                  Str **args, int nargs, int needvalue);
int   rx_kwmatch(Prog *p, Tok *t, const char *kw);
int   rx_compare(Rx *rx, int op, Str *a, Str *b);

/* ------------------------------------------------------------------ */
/* rxexec.c                                                             */
/* ------------------------------------------------------------------ */
#ifdef __GNUC__
#define RX_NORETURN __attribute__((noreturn))
#define RX_NOINLINE __attribute__((noinline))
#else
#define RX_NORETURN
#define RX_NOINLINE
#endif
void  rx_error(Rx *rx, int code) RX_NORETURN;
void  rx_stackcheck(Rx *rx);
void  rx_raise(Rx *rx, int cond) RX_NORETURN;
const char *rx_errtext(int code);
int   rx_severity(int code);
Str  *rx_call_internal(Rx *rx, long label, Str **args, int nargs, int calltype);
long  rx_exec_routine(Rx *rx, long start);
int   rx_run(Rx *rx, Prog *p, Str **args, int nargs);
void  rx_trace_val(Rx *rx, const char *pfx, Str *v);
int   rx_tracing(Rx *rx, int level);
Str  *rx_traceopt(Rx *rx, Frame *f);
void  rx_settrace(Rx *rx, Frame *f, Str *opt, int fromfunc);
void  rx_queue_add(Rx *rx, Str *s, int lifo);
Str  *rx_pull_line(Rx *rx, int useq);
Str  *rx_addr_default(Rx *rx);
void  rx_say(Rx *rx, const char *s, long len);
void  rx_out(Rx *rx, const char *s, long len);   /* trace stream        */

/* ------------------------------------------------------------------ */
/* rxbif.c                                                              */
/* ------------------------------------------------------------------ */
typedef Str *(*BifFn)(Rx *rx, int argc, Str **argv);
BifFn rx_find_bif(const char *name, long len);
void  rx_close_files(Rx *rx);
RxFile *rx_file_find(Rx *rx, const char *name, long len);

/* ------------------------------------------------------------------ */
/* rxplat.c - platform layer                                            */
/* ------------------------------------------------------------------ */
long  plat_ms(void);                          /* monotonic ms        */
void  plat_tod(int *h, int *m, int *s, long *us);
void  plat_date(int *y, int *mo, int *d, int *wd);
const char *plat_cpu(void);
const char *plat_fpu(void);
const char *plat_video(void);
const char *plat_freq(void);
long  plat_freemem(void);
int   plat_chdir(const char *dir);
char *plat_getcwd(char *buf, long size);
long  plat_pid(void);
int   plat_exists(const char *name);
void  plat_sleep(long ms);                     /* without busy waiting */
int   plat_mkdir(const char *name);            /* 0 made, -1 not      */
int   plat_mouse(int *x, int *y, int *b);      /* where it is, buttons 1 left 2 right; 0 none */
int   plat_mouse_set(int x, int y, int b);     /* move there, then those buttons; 0 none */
extern int plat_mouse_used;                     /* a script has driven the mouse */
PFile *plat_stdin(void);
PFile *plat_stdout(void);
void  plat_puts(const char *s);                /* to stdout           */
/* a front end's console (RX.PRG's window), or 0: stdout's writes, a line
 * for stdin (with its newline), and waiting (DELAY) */
extern long (*plat_conout)(const char *p, long n);
extern long (*plat_conin)(char *buf, long size);
extern void (*plat_wait)(long ms);
#ifdef RX_GEM
int  rxg_start(RxSession *s, const char *name, int quiet);   /* rxgem.c */
void rxg_end(int rc);
int  rxg_next(int rc, char *path, long size, char *args, long asize);
void rxg_hook(RxSession *s);
int  rxg_choose(char *path, long size, char *args, long asize);
#endif
void  plat_onint(void (*fn)(void));            /* Control-C handler   */
int   pf_open(PFile *f, const char *name, int mode);  /* 'R' 'W' 'A' */
void  pf_close(PFile *f);
int   pf_getc(PFile *f);                       /* -1 at end of file   */
long  pf_read(PFile *f, char *p, long n);
long  pf_gets(PFile *f, char *buf, long size); /* like fgets; 0 = EOF */
long  pf_write(PFile *f, const char *p, long n);
long  pf_seek(PFile *f, long off, int whence); /* new position or -1  */
int   rx_default_host(Rx *rx, const char *env, const char *cmd, long cmdlen,
                      int wantres, long *rc, char **res, long *reslen);

/* ------------------------------------------------------------------ */
/* API used by front ends (rxmain.c, later REXXD)                       */
/* ------------------------------------------------------------------ */
void  rx_session_init(RxSession *s);
void  rx_session_free(RxSession *s);
Rx   *rx_new(RxSession *ses, Rx *parent);
void  rx_delete(Rx *rx);
/* run a program file; args: NULL-terminated, result copied to *res   */
int   rx_run_file(RxSession *ses, Rx *parent, const char *name, int invtype,
                  Str **args, int nargs, int wantres, char **res, long *reslen,
                  const char *host, int *ok);
int   rx_run_string(RxSession *ses, const char *src, long len,
                    const char *arg, const char *host);
char *rx_find_program(RxSession *ses, const char *name, char *buf, long bufsize);

#endif
