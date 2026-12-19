/*
 * STREX - rxexec.c: instruction execution, PARSE, tracing, conditions,
 * routine calls and program start-up.
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * Execution walks the clause list.  Structured instructions (IF, DO,
 * SELECT) recurse into exec_range() over their bodies; LEAVE, ITERATE,
 * BREAK, RETURN and SIGNAL travel back up as status codes.  Errors,
 * EXIT and asynchronous conditions unwind with longjmp() to the nearest
 * routine level, which either takes the SIGNAL ON trap or passes the
 * unwind on.  Memory left behind by unwinding is reclaimed when the
 * program ends, because every block is tracked.
 */
#include <stdlib.h>
#include <string.h>
#include "rexx.h"

static const char *const errtab[] = {
    "",
    "Program not found",                      /* 1 */
    "Execution halted",
    "Insufficient memory",
    "Invalid character",
    "Unmatched quote",
    "Unterminated comment",
    "Clause too long",
    "Invalid token",
    "Symbol or string too long",
    "Invalid message packet",                 /* 10 */
    "Command string error",
    "Error return from function",
    "Host environment not found",
    "Requested library not found",
    "Function not found",
    "Function did not return value",
    "Wrong number of arguments",
    "Invalid argument to function",
    "Invalid PROCEDURE",
    "Unexpected THEN or WHEN",                /* 20 */
    "Unexpected ELSE or OTHERWISE",
    "Unexpected BREAK, LEAVE, or ITERATE",
    "Invalid statement in SELECT",
    "Missing or multiple THEN",
    "Missing OTHERWISE",
    "Missing or unexpected END",
    "Symbol mismatch",
    "Invalid DO syntax",
    "Incomplete IF or SELECT",
    "Label not found",                        /* 30 */
    "Symbol expected",
    "Symbol or string expected",
    "Invalid keyword",
    "Required keyword missing",
    "Extraneous characters",
    "Keyword conflict",
    "Invalid template",
    "Invalid TRACE request",
    "Uninitialized variable",
    "Invalid variable name",                  /* 40 */
    "Invalid expression",
    "Unbalanced parentheses",
    "Nesting limit exceeded",
    "Invalid expression result",
    "Expression required",
    "Boolean value not 0 or 1",
    "Arithmetic conversion error",
    "Invalid operand"                         /* 48 */
};

static const char *const condnames[] = {
    "BREAK_C", "BREAK_D", "BREAK_E", "BREAK_F", "ERROR", "HALT",
    "IOERR", "NOVALUE", "SYNTAX"
};

const char *rx_errtext(int code)
{
    if (code < 1 || code > 48) return "";
    return errtab[code];
}

int rx_severity(int code)
{
    if (code == 1) return 5;
    if (code == 3) return 20;
    return 10;
}

void rx_error(Rx *rx, int code)
{
    rx->errcode = code;
    rx->cond = C_SYNTAX;
    if (!rx->jb) abort();
    longjmp(*rx->jb, 1);
}

/* Deep recursion (internal calls, nested INTERPRET, parentheses) is
 * stopped with error 43 before the C stack runs out. */
void rx_stackcheck(Rx *rx)
{
    char here;
    RxSession *s = rx->ses;
    if (s->stackbase && s->stacklimit && s->stackbase - &here > s->stacklimit)
        rx_error(rx, 43);
}

void rx_raise(Rx *rx, int cond)
{
    rx->cond = cond;
    longjmp(*rx->jb, 1);
}

static void do_exit(Rx *rx, Str *v) RX_NORETURN;
static void do_exit(Rx *rx, Str *v)
{
    str_unref(rx, rx->ret);
    rx->ret = v;
    rx->hasret = v != 0;
    rx->exiting = 1;
    rx->cond = -1;
    longjmp(*rx->jb, 1);
}

/* ------------------------------------------------------------------ */
/* Output                                                               */
/* ------------------------------------------------------------------ */

void rx_say(Rx *rx, const char *s, long len)
{
    RxFile *f = rx_file_find(rx, "STDOUT", 6);
    PFile *fp = f && f->fp ? f->fp : plat_stdout();
    if (len) pf_write(fp, s, len);
    pf_write(fp, RX_EOL, (long)sizeof(RX_EOL) - 1);
}

void rx_out(Rx *rx, const char *s, long len)
{
    RxFile *f = rx_file_find(rx, "STDERR", 6);
    PFile *fp = f && f->fp ? f->fp : plat_stdout();
    if (!f) {
        RxFile *o = rx_file_find(rx, "STDOUT", 6);
        if (o && o->fp) fp = o->fp;
    }
    pf_write(fp, s, len);
}

static void out_c(Rx *rx, const char *s) { rx_out(rx, s, (long)strlen(s)); }

/* ------------------------------------------------------------------ */
/* Tracing                                                              */
/* ------------------------------------------------------------------ */

int rx_tracing(Rx *rx, int level)
{
    int t;
    if (!rx->fr || rx->indebug) return 0;
    t = rx->fr->trace;
    if (level == TR_INTER) return t == TR_INTER;
    if (level == TR_RESULTS) return t == TR_RESULTS || t == TR_INTER;
    return 0;
}

static void trace_clause(Rx *rx, Prog *p, long i, const char *tag)
{
    Clause *c = &p->cl[i];
    char buf[24];
    long n, k, j;
    int lastsp = 0;
    char line[160];
    long o = 0;
    n = rx_ltoa(c->line, buf);
    for (k = n; k < 6; k++) line[o++] = ' ';
    memcpy(line + o, buf, (size_t)n); o += n;
    memcpy(line + o, tag, 5); o += 5;
    for (k = 0; k < rx->ctldepth && k < 20; k++) line[o++] = ' ';
    rx_out(rx, line, o);
    o = 0;
    for (j = c->s0; j < c->s1; j++) {
        char ch = p->src[j];
        if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
        if (ch == ' ' && lastsp) continue;
        lastsp = ch == ' ';
        line[o++] = ch;
        if (o == (long)sizeof(line)) { rx_out(rx, line, o); o = 0; }
    }
    line[o++] = '\n';
    rx_out(rx, line, o);
}

void rx_trace_val(Rx *rx, const char *pfx, Str *v)
{
    long k;
    char sp[32];
    long o = 0;
    for (k = 0; k < 7 + rx->ctldepth && k < 27; k++) sp[o++] = ' ';
    memcpy(sp + o, pfx, 3); o += 3;
    sp[o++] = ' ';
    sp[o++] = '"';
    rx_out(rx, sp, o);
    rx_out(rx, v->d, v->len);
    rx_out(rx, "\"\n", 2);
}

static int traces_clause(Rx *rx, Clause *c)
{
    int t;
    if (!rx->fr || rx->indebug) return 0;
    t = rx->fr->trace;
    if (t == TR_ALL || t == TR_RESULTS || t == TR_INTER) return 1;
    if (t == TR_LABELS && c->kind == CL_LABEL) return 1;
    if (t == TR_COMMANDS && c->kind == CL_CMD) return 1;
    return 0;
}

static const char trchars[] = "?NECLARIS";

Str *rx_traceopt(Rx *rx, Frame *f)
{
    char b[4];
    int n = 0;
    if (f->tinter) b[n++] = '?';
    if (f->tinhibit) b[n++] = '!';
    b[n++] = f->trace == TR_OFF ? 'O' : trchars[f->trace];
    return str_new(rx, b, n);
}

void rx_settrace(Rx *rx, Frame *f, Str *opt, int fromfunc)
{
    const char *s = opt->d, *e = opt->d + opt->len;
    long v;
    (void)fromfunc;
    while (s < e && *s == ' ') s++;
    while (e > s && e[-1] == ' ') e--;
    while (s < e && (*s == '?' || *s == '!')) {
        if (*s == '?') f->tinter = !f->tinter; else f->tinhibit = !f->tinhibit;
        s++;
    }
    if (s == e) return;
    {
        Str *t = str_new(rx, s, (long)(e - s));
        if (rx_getlong(t, &v)) {
            str_unref(rx, t);
            if (v < 0) f->tskip = -v;
            return;
        }
        str_unref(rx, t);
    }
    switch (*s & 0xDF) {
    case 'A': f->trace = TR_ALL; break;
    case 'C': f->trace = TR_COMMANDS; break;
    case 'E': f->trace = TR_ERRORS; break;
    case 'I': f->trace = TR_INTER; break;
    case 'L': f->trace = TR_LABELS; break;
    case 'N': f->trace = TR_NORMAL; break;
    case 'O': f->trace = TR_OFF; f->tinter = 0; f->tinhibit = 0; break;
    case 'R': f->trace = TR_RESULTS; break;
    case 'S': f->trace = TR_SCAN; break;
    default: rx_error(rx, 38);
    }
}

/* ------------------------------------------------------------------ */
/* Frames                                                               */
/* ------------------------------------------------------------------ */

Str *rx_addr_default(Rx *rx) { return str_new(rx, "REXX", 4); }

static Frame *frame_new(Rx *rx, Frame *up)
{
    Frame *f = (Frame *)rx_alloc(rx, sizeof(Frame));
    if (up) {
        *f = *up;
        str_ref(f->addr);
        str_ref(f->paddr);
        str_ref(f->prompt);
    } else {
        memset(f, 0, sizeof(Frame));
        f->digits = RX_DEFDIGITS;
        f->trace = TR_NORMAL;
        f->addr = rx_addr_default(rx);
        f->paddr = str_ref(f->addr);
    }
    f->up = up;
    f->args = 0;
    f->nargs = 0;
    f->ownvars = 0;
    f->procdone = 0;
    f->internal = 0;
    f->tskip = 0;
    return f;
}

static void frame_free(Rx *rx, Frame *f)
{
    int i;
    str_unref(rx, f->addr);
    str_unref(rx, f->paddr);
    str_unref(rx, f->prompt);
    for (i = 0; i < f->nargs; i++) str_unref(rx, f->args[i]);
    rx_free(rx, f->args);
    if (f->ownvars) vt_free(rx, f->vars);
    rx_free(rx, f);
}

static void set_args(Rx *rx, Frame *f, Str **args, int n)
{
    int i;
    f->nargs = n;
    f->args = n ? (Str **)rx_alloc(rx, n * (long)sizeof(Str *)) : 0;
    for (i = 0; i < n; i++) f->args[i] = str_ref(args[i]);
}

static long cur_line(Rx *rx)
{
    if (rx->cprog && rx->cclause >= 0 && rx->cclause < rx->cprog->ncl)
        return rx->cprog->cl[rx->cclause].line;
    return rx->errline;
}

static void set_sigl(Rx *rx, long line)
{
    Str *v = str_long(rx, line);
    rx_setvar(rx, "SIGL", v);
    str_unref(rx, v);
}

static void set_rc(Rx *rx, long rc)
{
    Str *v = str_long(rx, rc);
    rx_setvar(rx, "RC", v);
    str_unref(rx, v);
}

/* ------------------------------------------------------------------ */
/* Queue (PUSH / QUEUE / PULL)                                          */
/* ------------------------------------------------------------------ */

void rx_queue_add(Rx *rx, Str *s, int lifo)
{
    RxSession *ss = rx->ses;
    RxLine *l = (RxLine *)malloc(offsetof(RxLine, d) + (size_t)s->len + 1);
    if (!l) rx_error(rx, 3);
    l->len = s->len;
    memcpy(l->d, s->d, (size_t)s->len);
    l->d[s->len] = 0;
    if (lifo) {
        l->next = ss->qhead;
        ss->qhead = l;
        if (!ss->qtail) ss->qtail = l;
    } else {
        l->next = 0;
        if (ss->qtail) ss->qtail->next = l; else ss->qhead = l;
        ss->qtail = l;
    }
    ss->qcount++;
}

Str *rx_pull_line(Rx *rx, int useq)
{
    RxSession *ss = rx->ses;
    char buf[256];
    Str *r;
    if (useq && ss->qhead) {
        RxLine *l = ss->qhead;
        ss->qhead = l->next;
        if (!ss->qhead) ss->qtail = 0;
        ss->qcount--;
        r = str_new(rx, l->d, l->len);
        free(l);
        return r;
    }
    if (rx->fr && rx->fr->prompt) {
        pf_write(plat_stdout(), rx->fr->prompt->d, rx->fr->prompt->len);
    }
    r = str_new(rx, "", 0);
    for (;;) {
        long n;
        Str *t;
        if (!pf_gets(plat_stdin(), buf, (long)sizeof(buf))) break;
        n = (long)strlen(buf);
        if (n && buf[n - 1] == '\n') {
            n--;
            if (n && buf[n - 1] == '\r') n--;
            t = str_new(rx, buf, n);
            { Str *c = str_cat(rx, r, t, 0); str_unref(rx, r); str_unref(rx, t); r = c; }
            break;
        }
        t = str_new(rx, buf, n);
        { Str *c = str_cat(rx, r, t, 0); str_unref(rx, r); str_unref(rx, t); r = c; }
    }
    return r;
}

/* ------------------------------------------------------------------ */
/* helpers                                                              */
/* ------------------------------------------------------------------ */

#define TOK(p, i) (&(p)->toks[i])

static int iskw(Prog *p, long i, long end, const char *kw)
{
    return i < end && rx_kwmatch(p, TOK(p, i), kw);
}

static int is_var(Tok *t)
{
    return t->type == T_SYM && !(t->flags & TF_CONST);
}

static void assign_tok(Rx *rx, Prog *p, Tok *t, Str *v)
{
    const char *n = TOKTXT(p, t);
    long len = t->len, i;
    for (i = 0; i < len - 1; i++)
        if (n[i] == '.') {
            Str *dn = var_derive(rx, n, len);
            var_set(rx, rx->fr->vars, dn->d, dn->len, v);
            str_unref(rx, dn);
            return;
        }
    var_set(rx, rx->fr->vars, n, len, v);
}

static void drop_tok(Rx *rx, Prog *p, Tok *t)
{
    const char *n = TOKTXT(p, t);
    long len = t->len, i;
    for (i = 0; i < len - 1; i++)
        if (n[i] == '.') {
            Str *dn = var_derive(rx, n, len);
            var_drop(rx, rx->fr->vars, dn->d, dn->len);
            str_unref(rx, dn);
            return;
        }
    var_drop(rx, rx->fr->vars, n, len);
}

static Str *tokstr(Rx *rx, Prog *p, Tok *t)
{
    return str_new(rx, TOKTXT(p, t), t->len);
}

static long label_or_error(Rx *rx, const char *n, long len)
{
    long l = rx_find_label(rx->prog, n, len);
    if (l < 0) rx_error(rx, 30);
    return l;
}

/* ------------------------------------------------------------------ */
/* Commands                                                             */
/* ------------------------------------------------------------------ */

static int do_command(Rx *rx, Prog *p, long i, Str *env, Str *cmd)
{
    Frame *f = rx->fr;
    long rc = 0, reslen = 0;
    char *res = 0;
    char envz[128];
    long el = env->len < 127 ? env->len : 127;
    int r;

    if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", cmd);
    if (f->trace == TR_COMMANDS && !rx->indebug && p->cl[i].kind != CL_CMD)
        trace_clause(rx, p, i, " *-* ");
    if (f->tinhibit && !rx->indebug) { set_rc(rx, 0); return S_NORM; }
    memcpy(envz, env->d, (size_t)el);
    envz[el] = 0;
    r = rx->ses->host(rx, envz, cmd->d, cmd->len, f->results, &rc, &res, &reslen);
    if (r < 0) rx_error(rx, 13);
    set_rc(rx, rc);
    if (f->results) {
        if (rc == 0 && res) {
            Str *v = str_new(rx, res, reslen);
            rx_setvar(rx, "RESULT", v);
            str_unref(rx, v);
        } else rx_dropvar(rx, "RESULT");
    }
    free(res);
    if (rc != 0 && rc >= f->failat) {
        if (!rx->indebug && (f->trace == TR_ERRORS || f->trace == TR_NORMAL ||
                             f->trace == TR_COMMANDS)) {
            char b[64];
            long n;
            if (f->trace != TR_COMMANDS) trace_clause(rx, p, i, " *-* ");
            strcpy(b, "+++ Command returned ");
            n = (long)strlen(b);
            n += rx_ltoa(rc, b + n);
            b[n++] = '\n';
            rx_out(rx, b, n);
        }
        if ((f->sigon & (1u << C_ERROR)) && !rx->indebug) {
            f->sigon &= ~(1u << C_ERROR);
            set_sigl(rx, p->cl[i].line);
            rx->sigtarget = label_or_error(rx, "ERROR", 5);
            return S_SIGNAL;
        }
    }
    return S_NORM;
}

/* ------------------------------------------------------------------ */
/* PARSE                                                                */
/* ------------------------------------------------------------------ */

enum { PS_ARG = 1, PS_EXTERNAL, PS_NUMERIC, PS_PULL, PS_SOURCE, PS_VALUE,
       PS_VAR, PS_VERSION };

static void parse_assign(Rx *rx, Prog *p, Tok *t, const char *s, long len)
{
    Str *v = str_new(rx, s, len);
    int dot = t->type == T_SYM && t->len == 1 && TOKTXT(p, t)[0] == '.';
    if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, dot ? ">.>" : ">>>", v);
    if (!dot) assign_tok(rx, p, t, v);
    str_unref(rx, v);
}

static void assign_group(Rx *rx, Prog *p, long *tg, int nt, const char *s, long len)
{
    long pos = 0;
    int k;
    for (k = 0; k < nt; k++) {
        if (k == nt - 1) {
            parse_assign(rx, p, TOK(p, tg[k]), s + pos, len - pos);
        } else {
            long ws, we;
            while (pos < len && (s[pos] == ' ' || s[pos] == '\t')) pos++;
            ws = pos;
            while (pos < len && s[pos] != ' ' && s[pos] != '\t') pos++;
            we = pos;
            if (pos < len) pos++;           /* the delimiting blank goes too */
            parse_assign(rx, p, TOK(p, tg[k]), s + ws, we - ws);
        }
    }
}

static long marker_value(Rx *rx, Prog *p, long *k, long te)
{
    Tok *t;
    Str *v;
    long n;
    if (*k >= te) rx_error(rx, 37);
    t = TOK(p, *k);
    if (t->type == T_SYM) { v = rx_symval(rx, p, t); (*k)++; }
    else if (t->type == T_LP && *k + 2 < te && TOK(p, *k + 2)->type == T_RP) {
        v = rx_symval(rx, p, TOK(p, *k + 1));
        *k += 3;
    } else { rx_error(rx, 37); return 0; }
    n = rx_whole(rx, v, 37);
    str_unref(rx, v);
    return n;
}

static void parse_template(Rx *rx, Prog *p, long ts, long te, Str *src)
{
    Str *w = str_new(rx, src->d, src->len);   /* working copy */
    long len = w->len, cur = 0, k = ts;
    long *tg = 0;
    int nt = 0, cap = 0;

    for (;;) {
        Tok *t = k < te ? TOK(p, k) : 0;
        long m = -1;
        int positional = 0;

        if (t && t->type == T_SYM &&
            (!(t->flags & TF_CONST) || (t->len == 1 && TOKTXT(p, t)[0] == '.'))) {
            if (nt >= cap) {
                long *n2;
                cap = cap * 2 + 4;
                n2 = (long *)rx_alloc(rx, cap * (long)sizeof(long));
                if (nt) memcpy(n2, tg, (size_t)nt * sizeof(long));
                rx_free(rx, tg);
                tg = n2;
            }
            tg[nt++] = k++;
            continue;
        }
        if (!t) {
            m = len;
        } else if (t->type == T_STR || (t->type == T_LP)) {
            Str *pat;
            long f;
            if (t->type == T_STR) { pat = tokstr(rx, p, t); k++; }
            else {
                if (k + 2 >= te || TOK(p, k + 2)->type != T_RP || TOK(p, k + 1)->type != T_SYM)
                    rx_error(rx, 37);
                pat = rx_symval(rx, p, TOK(p, k + 1));
                k += 3;
            }
            m = len;
            if (pat->len) {
                for (f = cur; f + pat->len <= len; f++)
                    if (memcmp(w->d + f, pat->d, (size_t)pat->len) == 0) break;
                if (f + pat->len <= len) {
                    m = f;
                    memmove(w->d + f, w->d + f + pat->len, (size_t)(len - f - pat->len));
                    len -= pat->len;
                }
            }
            str_unref(rx, pat);
        } else if (t->type == T_SYM) {           /* constant: absolute */
            long n;
            Str *v = tokstr(rx, p, t);
            n = rx_whole(rx, v, 37);
            str_unref(rx, v);
            k++;
            m = n - 1;
            positional = 1;
        } else if (t->type == T_OP && (t->len == OP_ADD || t->len == OP_SUB || t->len == OP_EQ)) {
            int op = t->len;
            long n;
            k++;
            n = marker_value(rx, p, &k, te);
            if (op == OP_EQ) m = n - 1;
            else if (op == OP_ADD) m = cur + n;
            else m = cur - n;
            positional = 1;
        } else {
            rx_error(rx, 37);
        }
        if (m < 0) m = 0;
        if (m > len) m = len;
        if (nt) {
            if (positional && m <= cur) assign_group(rx, p, tg, nt, w->d + cur, len - cur);
            else assign_group(rx, p, tg, nt, w->d + cur, m - cur);
            nt = 0;
        }
        cur = m;
        if (!t) break;
    }
    rx_free(rx, tg);
    str_unref(rx, w);
}

static Str *parse_source_str(Rx *rx)
{
    Str *a, *b;
    const char *ty = rx->invtype ? "FUNCTION " : "COMMAND ";
    char buf[16];
    a = str_cstr(rx, ty);
    buf[0] = (char)('0' + (rx->wantres ? 1 : 0));
    buf[1] = ' ';
    b = str_new(rx, buf, 2);
    { Str *c = str_cat(rx, a, b, 0); str_unref(rx, a); str_unref(rx, b); a = c; }
    b = rx->called ? str_ref(rx->called) : str_new(rx, "?", 1);
    { Str *c = str_cat(rx, a, b, 0); str_unref(rx, a); str_unref(rx, b); a = c; }
    b = rx->resolved ? str_ref(rx->resolved) : str_new(rx, "?", 1);
    { Str *c = str_cat(rx, a, b, 1); str_unref(rx, a); str_unref(rx, b); a = c; }
    b = str_cstr(rx, RX_DEFEXT);
    { Str *c = str_cat(rx, a, b, 1); str_unref(rx, a); str_unref(rx, b); a = c; }
    b = rx_addr_default(rx);
    { Str *c = str_cat(rx, a, b, 1); str_unref(rx, a); str_unref(rx, b); a = c; }
    return a;
}

static Str *parse_version_str(Rx *rx)
{
    char buf[128];
    strcpy(buf, RX_NAME " " RX_VERSION " ");
    strcat(buf, plat_cpu()); strcat(buf, " ");
    strcat(buf, plat_fpu()); strcat(buf, " ");
    strcat(buf, plat_video()); strcat(buf, " ");
    strcat(buf, plat_freq());
    return str_cstr(rx, buf);
}

static Str *parse_numeric_str(Rx *rx)
{
    char buf[64];
    long n = rx_ltoa(rx->fr->digits, buf);
    buf[n++] = ' ';
    n += rx_ltoa(rx->fr->fuzz, buf + n);
    buf[n] = 0;
    strcat(buf, rx->fr->form ? " ENGINEERING" : " SCIENTIFIC");
    return str_cstr(rx, buf);
}

static void do_parse(Rx *rx, Prog *p, long pos, long end, int src, int upper)
{
    static const char *const withstop[] = { "WITH", 0 };
    Str *value = 0, *s;
    Tok *vartok = 0;
    long tstart[64], tend[64];
    int nt = 0, ti, depth = 0;
    long k, st;

    if (src == PS_VALUE) {
        value = rx_eval(rx, p, &pos, end, withstop);
        if (!value) value = str_new(rx, "", 0);
        if (!iskw(p, pos, end, "WITH")) rx_error(rx, 34);
        pos++;
    } else if (src == PS_VAR) {
        if (pos >= end || !is_var(TOK(p, pos))) rx_error(rx, 31);
        vartok = TOK(p, pos++);
    }
    /* split templates at commas */
    st = pos;
    for (k = pos; k < end; k++) {
        Tok *t = TOK(p, k);
        if (t->type == T_LP) depth++;
        else if (t->type == T_RP) depth--;
        else if (t->type == T_COMMA && depth == 0) {
            if (nt >= 64) rx_error(rx, 37);
            tstart[nt] = st; tend[nt] = k; nt++;
            st = k + 1;
        }
    }
    if (st < end || nt > 0) {
        if (nt >= 64) rx_error(rx, 37);
        tstart[nt] = st; tend[nt] = end; nt++;
    }
    if (nt == 0 && (src == PS_PULL || src == PS_EXTERNAL)) {
        s = rx_pull_line(rx, src == PS_PULL);
        str_unref(rx, s);
    }
    for (ti = 0; ti < nt; ti++) {
        switch (src) {
        case PS_ARG:
            s = (ti < rx->fr->nargs && rx->fr->args[ti]) ? str_ref(rx->fr->args[ti]) : str_new(rx, "", 0);
            break;
        case PS_PULL: s = rx_pull_line(rx, 1); break;
        case PS_EXTERNAL: s = rx_pull_line(rx, 0); break;
        case PS_VAR: s = rx_symval(rx, p, vartok); break;
        case PS_VALUE: s = str_ref(value); break;
        case PS_SOURCE: s = parse_source_str(rx); break;
        case PS_VERSION: s = parse_version_str(rx); break;
        default: s = parse_numeric_str(rx); break;
        }
        if (upper) { Str *u = str_upper(rx, s); str_unref(rx, s); s = u; }
        parse_template(rx, p, tstart[ti], tend[ti], s);
        str_unref(rx, s);
    }
    str_unref(rx, value);
}

/* ------------------------------------------------------------------ */
/* Statement execution                                                  */
/* ------------------------------------------------------------------ */

static int exec_range(Rx *rx, Prog *p, long from, long to);
static int exec_stmt(Rx *rx, Prog *p, long i, long *next);

static void check_async(Rx *rx)
{
    RxSession *s = rx->ses;
    int k;
    if (s->poll) s->poll(s, cur_line(rx), rx->cprog ? rx->cprog->nlines : 0);
    if (s->halt) {
        s->halt = 0;
        if (rx->fr->sigon & (1u << C_HALT)) rx_raise(rx, C_HALT);
        rx_error(rx, 2);
    }
    for (k = 0; k < 4; k++) if (s->brk[k]) {
        s->brk[k] = 0;
        if (rx->fr->sigon & (1u << k)) rx_raise(rx, k);
        if (k == 0) rx_error(rx, 2);
    }
}

static int match_ctl(Rx *rx, Prog *p, Tok *ctl)
{
    if (!rx->ctlname) return 1;
    if (!ctl) return 0;
    return ctl->len == rx->ctllen && memcmp(TOKTXT(p, ctl), rx->ctlname, (size_t)rx->ctllen) == 0;
}

static Str *num_or_err(Rx *rx, Str *v)
{
    Str *n;
    if (!rx_isnum(rx, v)) rx_error(rx, 47);
    n = rx_normnum(rx, v);
    str_unref(rx, v);
    return n;
}

static int exec_do(Rx *rx, Prog *p, long i, long *next)
{
    static const char *const dostop[] = { "TO", "BY", "FOR", "WHILE", "UNTIL", 0 };
    static const char *const cntstop[] = { "WHILE", "UNTIL", 0 };
    Clause *c = &p->cl[i];
    long a = c->tok + 1, end = c->tok + c->ntok, endidx = c->aux;
    Clause *ec = &p->cl[endidx];
    Tok *ctl = 0;
    Str *to = 0, *by = 0, *v;
    long forc = -1, cnt = -1, iter = 0, condpos = -1;
    int iterative = 0, forever = 0, haswhile = 0, st, dir;

    if (a < end && is_var(TOK(p, a)) && a + 1 < end &&
        TOK(p, a + 1)->type == T_OP && TOK(p, a + 1)->len == OP_EQ) {
        long pos = a + 2;
        ctl = TOK(p, a);
        v = rx_eval(rx, p, &pos, end, dostop);
        if (!v) rx_error(rx, 28);
        v = num_or_err(rx, v);
        if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
        a = pos;
        iterative = 1;
        while (a < end) {
            Tok *t = TOK(p, a);
            if (rx_kwmatch(p, t, "TO")) {
                if (to) rx_error(rx, 36);
                a++; to = rx_eval(rx, p, &a, end, dostop); if (!to) rx_error(rx, 28);
                to = num_or_err(rx, to);
            } else if (rx_kwmatch(p, t, "BY")) {
                if (by) rx_error(rx, 36);
                a++; by = rx_eval(rx, p, &a, end, dostop); if (!by) rx_error(rx, 28);
                by = num_or_err(rx, by);
            } else if (rx_kwmatch(p, t, "FOR")) {
                Str *fv;
                if (forc >= 0) rx_error(rx, 36);
                a++; fv = rx_eval(rx, p, &a, end, dostop); if (!fv) rx_error(rx, 28);
                forc = rx_whole(rx, fv, 47);
                str_unref(rx, fv);
                if (forc < 0) rx_error(rx, 47);
            } else break;
        }
        assign_tok(rx, p, ctl, v);
        str_unref(rx, v);
        if (!by) by = str_new(rx, "1", 1);
    } else if (a < end && rx_kwmatch(p, TOK(p, a), "FOREVER")) {
        iterative = forever = 1;
        a++;
    } else if (a < end && !rx_kwmatch(p, TOK(p, a), "WHILE") && !rx_kwmatch(p, TOK(p, a), "UNTIL")) {
        long pos = a;
        Str *cv = rx_eval(rx, p, &pos, end, cntstop);
        if (!cv) rx_error(rx, 28);
        cnt = rx_whole(rx, cv, 47);
        str_unref(rx, cv);
        if (cnt < 0) rx_error(rx, 47);
        a = pos;
        iterative = 1;
    }
    if (a < end) {
        if (rx_kwmatch(p, TOK(p, a), "WHILE")) haswhile = 1;
        else if (!rx_kwmatch(p, TOK(p, a), "UNTIL")) rx_error(rx, 28);
        condpos = a + 1;
        if (condpos >= end) rx_error(rx, 45);
        iterative = 1;
    }
    (void)forever;
    /* END name check */
    if (ec->ntok > 1) {
        Tok *et = TOK(p, ec->tok + 1);
        if (!ctl || ec->ntok > 2 || !is_var(et) || et->len != ctl->len ||
            memcmp(TOKTXT(p, et), TOKTXT(p, ctl), et->len) != 0)
            rx_error(rx, 27);
    }
    *next = endidx + 1;
    {
        long bv;
        Str *zero;
        if (by && !rx_getlong(by, &bv)) {
            zero = str_new(rx, "0", 1);
            bv = rx_compare(rx, OP_LT, by, zero) ? -1 : 1;
            str_unref(rx, zero);
        }
        dir = (by && bv < 0) ? -1 : 1;
    }

    for (;;) {
        check_async(rx);
        if (ctl && to) {
            Str *cv = rx_symval(rx, p, ctl);
            if (dir > 0 ? rx_compare(rx, OP_GT, cv, to) : rx_compare(rx, OP_LT, cv, to)) {
                str_unref(rx, cv);
                break;
            }
            str_unref(rx, cv);
        }
        if (forc >= 0 && iter >= forc) break;
        if (cnt >= 0 && iter >= cnt) break;
        if (condpos >= 0 && haswhile) {
            Str *cv = rx_evalall(rx, p, condpos, end);
            int b;
            if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", cv);
            b = rx_bool(rx, cv);
            str_unref(rx, cv);
            if (!b) break;
        }
        rx->ctldepth++;
        st = exec_range(rx, p, i + 1, endidx);
        rx->ctldepth--;
        if (st == S_BREAK) break;
        if (st == S_LEAVE || st == S_ITER) {
            if (!iterative || !match_ctl(rx, p, ctl)) { str_unref(rx, to); str_unref(rx, by); return st; }
            rx->ctlname = 0;
            if (st == S_LEAVE) break;
        } else if (st != S_NORM) {
            str_unref(rx, to); str_unref(rx, by);
            return st;
        }
        if (!iterative) break;
        if (condpos >= 0 && !haswhile) {
            Str *cv = rx_evalall(rx, p, condpos, end);
            int b;
            if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", cv);
            b = rx_bool(rx, cv);
            str_unref(rx, cv);
            if (b) break;
        }
        if (ctl) {
            Str *cv = rx_symval(rx, p, ctl);
            Str *nv = rx_arith(rx, OP_ADD, cv, by);
            str_unref(rx, cv);
            assign_tok(rx, p, ctl, nv);
            str_unref(rx, nv);
        }
        iter++;
    }
    str_unref(rx, to);
    str_unref(rx, by);
    return S_NORM;
}

static int exec_select(Rx *rx, Prog *p, long i, long *next)
{
    Clause *c = &p->cl[i];
    long j = i + 1, dummy;
    int st;
    *next = c->aux + 1;
    rx->ctldepth++;
    while (j < p->ncl && p->cl[j].kind == CL_INSTR && p->cl[j].kw == KW_WHEN) {
        Clause *w = &p->cl[j];
        Str *v;
        int b;
        if (traces_clause(rx, w)) trace_clause(rx, p, j, " *-* ");
        v = rx_evalall(rx, p, w->tok + 1, w->tok + w->ntok);
        if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
        b = rx_bool(rx, v);
        str_unref(rx, v);
        if (b) {
            if (traces_clause(rx, &p->cl[j + 1])) trace_clause(rx, p, j + 1, " *-* ");
            st = exec_stmt(rx, p, j + 2, &dummy);
            rx->ctldepth--;
            return st;
        }
        j = w->next;
    }
    if (j < p->ncl && p->cl[j].kind == CL_INSTR && p->cl[j].kw == KW_OTHERWISE) {
        if (traces_clause(rx, &p->cl[j])) trace_clause(rx, p, j, " *-* ");
        st = exec_range(rx, p, j + 1, c->aux);
        rx->ctldepth--;
        return st;
    }
    rx->cclause = i;
    rx_error(rx, 25);
    return S_NORM;
}

static int exec_if(Rx *rx, Prog *p, long i)
{
    Clause *c = &p->cl[i];
    Str *v;
    int b, st = S_NORM;
    long dummy;
    v = rx_evalall(rx, p, c->tok + 1, c->tok + c->ntok);
    if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
    b = rx_bool(rx, v);
    str_unref(rx, v);
    rx->ctldepth++;
    if (b) {
        if (traces_clause(rx, &p->cl[c->aux])) trace_clause(rx, p, c->aux, " *-* ");
        st = exec_stmt(rx, p, c->aux + 1, &dummy);
    } else if (c->aux2 >= 0) {
        if (traces_clause(rx, &p->cl[c->aux2])) trace_clause(rx, p, c->aux2, " *-* ");
        st = exec_stmt(rx, p, c->aux2 + 1, &dummy);
    }
    rx->ctldepth--;
    return st;
}

static void exec_procedure(Rx *rx, Prog *p, Clause *c)
{
    Frame *f = rx->fr;
    VarTab *old = f->vars, *nt;
    long k, end = c->tok + c->ntok;
    if (!f->internal || f->procdone) rx_error(rx, 19);
    nt = vt_new(rx, 32);
    f->vars = nt;
    f->ownvars = 1;
    f->procdone = 1;
    k = c->tok + 1;
    if (k < end) {
        if (!rx_kwmatch(p, TOK(p, k), "EXPOSE")) rx_error(rx, 33);
        for (k++; k < end; k++) {
            Tok *t = TOK(p, k);
            const char *n = TOKTXT(p, t);
            long i, len = t->len;
            int compound = 0;
            if (!is_var(t)) rx_error(rx, 31);
            for (i = 0; i < len - 1; i++) if (n[i] == '.') compound = 1;
            if (compound) {
                Str *dn = var_derive(rx, n, len);
                var_expose(rx, nt, old, dn->d, dn->len);
                str_unref(rx, dn);
            } else var_expose(rx, nt, old, n, len);
        }
    }
}

static int exec_signal(Rx *rx, Prog *p, Clause *c)
{
    long a = c->tok + 1, end = c->tok + c->ntok;
    Str *name;
    long target;
    if (a >= end) rx_error(rx, 32);
    if (a + 1 < end && (rx_kwmatch(p, TOK(p, a), "ON") || rx_kwmatch(p, TOK(p, a), "OFF"))) {
        int on = rx_kwmatch(p, TOK(p, a), "ON"), k;
        Tok *t = TOK(p, a + 1);
        if (a + 2 != end || t->type != T_SYM) rx_error(rx, 33);
        for (k = 0; k < C_NCOND; k++)
            if (rx_kwmatch(p, t, condnames[k])) break;
        if (k == C_NCOND) rx_error(rx, 33);
        if (on) rx->fr->sigon |= 1u << k; else rx->fr->sigon &= ~(1u << k);
        return S_NORM;
    }
    if (rx_kwmatch(p, TOK(p, a), "VALUE") && a + 1 < end)
        name = rx_evalall(rx, p, a + 1, end);
    else if ((TOK(p, a)->type == T_SYM || TOK(p, a)->type == T_STR) && a + 1 == end)
        name = tokstr(rx, p, TOK(p, a));
    else
        name = rx_evalall(rx, p, a, end);
    target = rx_find_label(rx->prog, name->d, name->len);
    str_unref(rx, name);
    if (target < 0) rx_error(rx, 30);
    set_sigl(rx, c->line);
    rx->sigtarget = target;
    return S_SIGNAL;
}

static void exec_numeric(Rx *rx, Prog *p, Clause *c)
{
    long a = c->tok + 1, end = c->tok + c->ntok, n;
    Frame *f = rx->fr;
    Str *v;
    if (a >= end) rx_error(rx, 34);
    if (iskw(p, a, end, "DIGITS")) {
        if (a + 1 == end) { f->digits = RX_DEFDIGITS; if (f->fuzz >= f->digits) f->fuzz = 0; return; }
        v = rx_evalall(rx, p, a + 1, end);
        n = rx_whole(rx, v, 18);
        str_unref(rx, v);
        if (n < 1 || n > RX_MAXDIGITS || n <= f->fuzz) rx_error(rx, 18);
        f->digits = (int)n;
    } else if (iskw(p, a, end, "FUZZ")) {
        if (a + 1 == end) { f->fuzz = 0; return; }
        v = rx_evalall(rx, p, a + 1, end);
        n = rx_whole(rx, v, 18);
        str_unref(rx, v);
        if (n < 0 || n >= f->digits) rx_error(rx, 18);
        f->fuzz = (int)n;
    } else if (iskw(p, a, end, "FORM")) {
        a++;
        if (a == end) { f->form = 0; return; }
        if (iskw(p, a, end, "SCIENTIFIC") && a + 1 == end) f->form = 0;
        else if (iskw(p, a, end, "ENGINEERING") && a + 1 == end) f->form = 1;
        else {
            if (iskw(p, a, end, "VALUE")) a++;
            v = rx_evalall(rx, p, a, end);
            if (v->len && (v->d[0] & 0xDF) == 'S') f->form = 0;
            else if (v->len && (v->d[0] & 0xDF) == 'E') f->form = 1;
            else rx_error(rx, 33);
            str_unref(rx, v);
        }
    } else rx_error(rx, 33);
}

static void exec_options(Rx *rx, Prog *p, Clause *c)
{
    long a = c->tok + 1, end = c->tok + c->ntok;
    Frame *f = rx->fr;
    Str *v;
    if (a >= end) {
        f->failat = 0;
        str_unref(rx, f->prompt); f->prompt = 0;
        f->results = 0;
        return;
    }
    if (iskw(p, a, end, "FAILAT")) {
        v = rx_evalall(rx, p, a + 1, end);
        f->failat = rx_whole(rx, v, 18);
        str_unref(rx, v);
    } else if (iskw(p, a, end, "PROMPT")) {
        v = a + 1 < end ? rx_evalall(rx, p, a + 1, end) : 0;
        str_unref(rx, f->prompt);
        f->prompt = v;
    } else if (iskw(p, a, end, "RESULTS")) {
        f->results = 1;
    } else if (iskw(p, a, end, "NO") && iskw(p, a + 1, end, "RESULTS")) {
        f->results = 0;
    }
    /* other options are ignored, as the REXX standard allows */
}

static int exec_call(Rx *rx, Prog *p, Clause *c)
{
    long a = c->tok + 1, end = c->tok + c->ntok, pos;
    Tok *t;
    Str **args = 0, *r;
    int n = 0, cap = 0, k;
    if (a >= end) rx_error(rx, 32);
    t = TOK(p, a);
    if (t->type != T_SYM && t->type != T_STR) rx_error(rx, 32);
    pos = a + 1;
    if (pos < end) for (;;) {
        Str *v = 0;
        if (TOK(p, pos)->type != T_COMMA) v = rx_eval(rx, p, &pos, end, 0);
        if (n >= cap) {
            Str **na;
            cap = cap * 2 + 4;
            na = (Str **)rx_alloc(rx, cap * (long)sizeof(Str *));
            if (n) memcpy(na, args, (size_t)n * sizeof(Str *));
            rx_free(rx, args);
            args = na;
        }
        args[n++] = v;
        if (pos >= end) break;
        if (TOK(p, pos)->type != T_COMMA) rx_error(rx, TOK(p, pos)->type == T_RP ? 42 : 35);
        pos++;
        if (pos >= end) {
            if (n >= cap) {
                Str **na;
                cap = cap * 2 + 4;
                na = (Str **)rx_alloc(rx, cap * (long)sizeof(Str *));
                memcpy(na, args, (size_t)n * sizeof(Str *));
                rx_free(rx, args);
                args = na;
            }
            args[n++] = 0;
            break;
        }
    }
    r = rx_function(rx, TOKTXT(p, t), t->len, t->type == T_STR, args, n, 0);
    for (k = 0; k < n; k++) str_unref(rx, args[k]);
    rx_free(rx, args);
    if (r) {
        if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", r);
        rx_setvar(rx, "RESULT", r);
        str_unref(rx, r);
    } else rx_dropvar(rx, "RESULT");
    return S_NORM;
}

static int exec_address(Rx *rx, Prog *p, Clause *c)
{
    long a = c->tok + 1, end = c->tok + c->ntok;
    Frame *f = rx->fr;
    Str *v, *t;
    if (a >= end) {
        t = f->addr; f->addr = f->paddr; f->paddr = t;
        return S_NORM;
    }
    if (rx_kwmatch(p, TOK(p, a), "VALUE") && a + 1 < end) {
        v = rx_evalall(rx, p, a + 1, end);
    } else if (TOK(p, a)->type == T_SYM || TOK(p, a)->type == T_STR) {
        Str *name = tokstr(rx, p, TOK(p, a));
        if (a + 1 < end) {
            Str *cmd = rx_evalall(rx, p, a + 1, end);
            int st = do_command(rx, p, rx->cclause, name, cmd);
            str_unref(rx, cmd);
            str_unref(rx, name);
            return st;
        }
        v = name;
    } else v = rx_evalall(rx, p, a, end);
    str_unref(rx, f->paddr);
    f->paddr = f->addr;
    f->addr = v;
    return S_NORM;
}

static int exec_interpret(Rx *rx, Prog *p, Clause *c)
{
    Str *v = rx_evalall(rx, p, c->tok + 1, c->tok + c->ntok);
    Prog *q;
    int st;
    if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
    q = rx_compile(rx, v->d, v->len, c->line);
    str_unref(rx, v);
    st = exec_range(rx, q, 0, q->ncl);
    rx_prog_free(rx, q);
    if (st == S_LEAVE || st == S_ITER) rx_error(rx, 22);
    if (st == S_BREAK) st = S_NORM;
    return st;
}

static void trace_scan(Rx *rx, Prog *p, long from)
{
    long j;
    for (j = from; j < p->ncl; j++) trace_clause(rx, p, j, " *-* ");
}

static int exec_stmt(Rx *rx, Prog *p, long i, long *next)
{
    Clause *c = &p->cl[i];
    Frame *f = rx->fr;
    long a = c->tok + 1, end = c->tok + c->ntok;
    Str *v;
    int st = S_NORM;

    rx->cprog = p;
    rx->cclause = i;
    *next = c->next >= 0 ? c->next : i + 1;
    check_async(rx);
    rx_stackcheck(rx);

    if (f->trace == TR_SCAN && !rx->indebug) {
        trace_scan(rx, p, i);
        do_exit(rx, 0);
    }
    if (traces_clause(rx, c)) trace_clause(rx, p, i, c->kind == CL_LABEL ? " *-* " : " *-* ");

    switch (c->kind) {
    case CL_LABEL:
        return S_NORM;
    case CL_ASSIGN:
        v = rx_evalall(rx, p, c->tok + 2, end);
        if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
        assign_tok(rx, p, TOK(p, c->tok), v);
        str_unref(rx, v);
        return S_NORM;
    case CL_CMD:
        v = rx_evalall(rx, p, c->tok, end);
        st = do_command(rx, p, i, f->addr, v);
        str_unref(rx, v);
        return st;
    }

    switch (c->kw) {
    case KW_SAY:
    case KW_ECHO:
        v = a < end ? rx_evalall(rx, p, a, end) : str_new(rx, "", 0);
        if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
        rx_say(rx, v->d, v->len);
        str_unref(rx, v);
        break;
    case KW_IF:
        st = exec_if(rx, p, i);
        break;
    case KW_DO:
        st = exec_do(rx, p, i, next);
        break;
    case KW_SELECT:
        st = exec_select(rx, p, i, next);
        break;
    case KW_THEN: case KW_WHEN:
        rx_error(rx, 20);
        break;
    case KW_ELSE: case KW_OTHERWISE:
        rx_error(rx, 21);
        break;
    case KW_END:
        rx_error(rx, 26);
        break;
    case KW_NOP:
        if (a < end) rx_error(rx, 35);
        break;
    case KW_ADDRESS:
    case KW_SHELL:
        st = exec_address(rx, p, c);
        break;
    case KW_ARG:
        do_parse(rx, p, a, end, PS_ARG, 1);
        break;
    case KW_PULL:
        do_parse(rx, p, a, end, PS_PULL, 1);
        break;
    case KW_PARSE: {
        int upper = 0, src = 0;
        if (iskw(p, a, end, "UPPER")) { upper = 1; a++; }
        if (a >= end) rx_error(rx, 34);
        if (iskw(p, a, end, "ARG")) src = PS_ARG;
        else if (iskw(p, a, end, "EXTERNAL")) src = PS_EXTERNAL;
        else if (iskw(p, a, end, "NUMERIC")) src = PS_NUMERIC;
        else if (iskw(p, a, end, "PULL")) src = PS_PULL;
        else if (iskw(p, a, end, "SOURCE")) src = PS_SOURCE;
        else if (iskw(p, a, end, "VALUE")) src = PS_VALUE;
        else if (iskw(p, a, end, "VAR")) src = PS_VAR;
        else if (iskw(p, a, end, "VERSION")) src = PS_VERSION;
        else rx_error(rx, 33);
        do_parse(rx, p, a + 1, end, src, upper);
        break;
    }
    case KW_CALL:
        st = exec_call(rx, p, c);
        break;
    case KW_DROP: {
        long k;
        for (k = a; k < end; k++) {
            if (!is_var(TOK(p, k))) rx_error(rx, 31);
            drop_tok(rx, p, TOK(p, k));
        }
        break;
    }
    case KW_EXIT:
        v = a < end ? rx_evalall(rx, p, a, end) : 0;
        if (v && rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
        do_exit(rx, v);
        break;
    case KW_RETURN:
        v = a < end ? rx_evalall(rx, p, a, end) : 0;
        if (v && rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
        if (!f->internal) do_exit(rx, v);
        str_unref(rx, rx->ret);
        rx->ret = v;
        rx->hasret = v != 0;
        st = S_RETURN;
        break;
    case KW_INTERPRET:
        st = exec_interpret(rx, p, c);
        break;
    case KW_ITERATE:
    case KW_LEAVE:
        rx->ctlname = 0;
        if (a < end) {
            Tok *t = TOK(p, a);
            if (!is_var(t) || a + 1 < end) rx_error(rx, 31);
            rx->ctlname = TOKTXT(p, t);
            rx->ctllen = t->len;
        }
        st = c->kw == KW_LEAVE ? S_LEAVE : S_ITER;
        break;
    case KW_BREAK:
        st = S_BREAK;
        break;
    case KW_NUMERIC:
        exec_numeric(rx, p, c);
        break;
    case KW_OPTIONS:
        exec_options(rx, p, c);
        break;
    case KW_PROCEDURE:
        exec_procedure(rx, p, c);
        break;
    case KW_PUSH:
    case KW_QUEUE:
        v = a < end ? rx_evalall(rx, p, a, end) : str_new(rx, "", 0);
        if (rx_tracing(rx, TR_RESULTS)) rx_trace_val(rx, ">>>", v);
        rx_queue_add(rx, v, c->kw == KW_PUSH);
        str_unref(rx, v);
        break;
    case KW_SIGNAL:
        st = exec_signal(rx, p, c);
        break;
    case KW_TRACE:
        if (f->tinter && !rx->indebug) break;   /* ignored while interactive */
        if (a >= end) v = str_new(rx, "N", 1);
        else if (rx_kwmatch(p, TOK(p, a), "VALUE") && a + 1 < end) v = rx_evalall(rx, p, a + 1, end);
        else if ((TOK(p, a)->type == T_SYM || TOK(p, a)->type == T_STR) && a + 1 == end)
            v = tokstr(rx, p, TOK(p, a));
        else v = rx_evalall(rx, p, a, end);
        rx_settrace(rx, f, v, 0);
        str_unref(rx, v);
        if (f->trace == TR_SCAN && !rx->indebug) {
            trace_scan(rx, p, i + 1);
            do_exit(rx, 0);
        }
        break;
    case KW_UPPER: {
        long k;
        for (k = a; k < end; k++) {
            Tok *t = TOK(p, k);
            int found;
            Str *cv;
            if (!is_var(t)) rx_error(rx, 31);
            cv = rx_lookup(rx, TOKTXT(p, t), t->len, &found);
            if (found) {
                Str *u = str_upper(rx, cv);
                assign_tok(rx, p, t, u);
                str_unref(rx, u);
            } else if ((f->sigon & (1u << C_NOVALUE)) && !rx->indebug) rx_raise(rx, C_NOVALUE);
        }
        break;
    }
    default:
        rx_error(rx, 33);
    }
    return st;
}

/* interactive trace pause: 0 continue, 1 re-execute, 2 status in *st */
static int dbg_pause(Rx *rx, Prog *p, long i, int *st)
{
    Frame *f = rx->fr;
    Clause *c = &p->cl[i];
    char buf[512];
    if (!f->tinter || rx->indebug || !traces_clause(rx, c)) return 0;
    if (c->kind == CL_INSTR) switch (c->kw) {
        case KW_CALL: case KW_DO: case KW_ELSE: case KW_IF: case KW_THEN:
        case KW_OTHERWISE: case KW_SELECT: case KW_WHEN:
            return 0;
    }
    if (f->tskip > 0) { f->tskip--; return 0; }
    for (;;) {
        jmp_buf jb, *volatile old = rx->jb;
        Frame *volatile sf = rx->fr;
        volatile int sd = rx->ctldepth, sx = rx->exprdepth;
        volatile long n;
        out_c(rx, "+++ ");
        if (!pf_gets(plat_stdin(), buf, (long)sizeof(buf))) { f->tinter = 0; return 0; }
        n = (long)strlen(buf);
        while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) n--;
        if (n == 0) return 0;
        if (n == 1 && buf[0] == '=') return 1;
        rx->indebug = 1;
        rx->jb = &jb;
        if (setjmp(jb) == 0) {
            Prog *q = rx_compile(rx, buf, n, c->line);
            int s = exec_range(rx, q, 0, q->ncl);
            rx->jb = old;
            rx->indebug = 0;
            if (s == S_SIGNAL || s == S_RETURN) { *st = s; return 2; }
            if (s == S_LEAVE || s == S_ITER) {
                char b[80];
                strcpy(b, "+++ Error 22: ");
                strcat(b, rx_errtext(22));
                strcat(b, "\n");
                out_c(rx, b);
            }
        } else {
            rx->jb = old;
            rx->indebug = 0;
            rx->fr = sf;
            rx->ctldepth = sd;
            rx->exprdepth = sx;
            if (rx->exiting || rx->terminating) longjmp(*rx->jb, 1);
            if (rx->cond == C_SYNTAX) {
                char b[96];
                long k;
                strcpy(b, "+++ Error ");
                k = (long)strlen(b);
                k += rx_ltoa(rx->errcode, b + k);
                b[k] = 0;
                strcat(b, ": ");
                strcat(b, rx_errtext(rx->errcode));
                strcat(b, "\n");
                out_c(rx, b);
            }
        }
        rx->cprog = p;
        rx->cclause = i;
        if (!f->tinter) return 0;
    }
}

static int exec_range(Rx *rx, Prog *p, long from, long to)
{
    long i = from, next;
    int st, d;
    while (i < to) {
        st = exec_stmt(rx, p, i, &next);
        if (st != S_NORM) return st;
        if (rx->fr->tinter && !rx->indebug) {
            d = dbg_pause(rx, p, i, &st);
            if (d == 1) continue;
            if (d == 2) return st;
        }
        i = next;
    }
    return S_NORM;
}

/* ------------------------------------------------------------------ */
/* Routine level: condition traps and error reports                     */
/* ------------------------------------------------------------------ */

static void report_error(Rx *rx)
{
    char b[160];
    long n, line = cur_line(rx);
    if (rx->cprog && rx->cclause >= 0 && rx->cclause < rx->cprog->ncl)
        trace_clause(rx, rx->cprog, rx->cclause, " *-* ");
    strcpy(b, "+++ Error ");
    n = (long)strlen(b);
    n += rx_ltoa(rx->errcode, b + n);
    strcpy(b + n, " in line ");
    n = (long)strlen(b);
    n += rx_ltoa(line, b + n);
    strcpy(b + n, ": ");
    strcat(b, rx_errtext(rx->errcode));
    strcat(b, "\n");
    out_c(rx, b);
}

long rx_exec_routine(Rx *rx, long start)
{
    jmp_buf jb, *volatile old = rx->jb;
    Frame *volatile myf = rx->fr;
    volatile long pc = start;
    volatile int sd = rx->ctldepth, sx = rx->exprdepth, sdep = rx->depth;
    int st;

    rx->jb = &jb;
    for (;;) {
        if (setjmp(jb)) {
            int cond = rx->cond;
            long line = cur_line(rx);
            const char *lab;
            rx->fr = myf;
            rx->ctldepth = sd;
            rx->exprdepth = sx;
            rx->depth = sdep;
            if (rx->exiting || rx->terminating) {
                rx->jb = old;
                longjmp(*old, 1);
            }
            if (cond >= 0 && cond < C_NCOND && (myf->sigon & (1u << cond)) && !rx->indebug) {
                myf->sigon &= ~(1u << cond);
                lab = condnames[cond];
                if (cond == C_SYNTAX) set_rc(rx, rx->errcode);
                set_sigl(rx, line);
                pc = rx_find_label(rx->prog, lab, (long)strlen(lab));
                if (pc >= 0) {
                    if (myf->trace == TR_LABELS || traces_clause(rx, &rx->prog->cl[pc])) {}
                    continue;
                }
                rx->errcode = 30;
                cond = C_SYNTAX;
            }
            if (cond == C_HALT || cond == C_BREAK_C) { rx->errcode = 2; cond = C_SYNTAX; }
            if (cond == C_SYNTAX) {
                report_error(rx);
                rx->rc = rx_severity(rx->errcode);
            }
            rx->terminating = 1;
            rx->jb = old;
            longjmp(*old, 1);
        }
        st = exec_range(rx, rx->prog, pc, rx->prog->ncl);
        if (st == S_SIGNAL) { pc = rx->sigtarget; continue; }
        if (st == S_LEAVE || st == S_ITER || st == S_BREAK) {
            rx_error(rx, 22);
        }
        break;
    }
    rx->jb = old;
    if (st == S_NORM) {                       /* ran off the end */
        if (myf->internal) do_exit(rx, 0);
        return S_EXIT;
    }
    return st;
}

Str *rx_call_internal(Rx *rx, long label, Str **args, int nargs, int calltype)
{
    Frame *f;
    Prog *sp = rx->cprog;
    long sc = rx->cclause, line = cur_line(rx);
    int sx = rx->exprdepth, sd = rx->ctldepth;
    Str *r = 0;
    long st;
    if (++rx->depth > RX_MAXCALL) { rx->depth--; rx_error(rx, 43); }
    rx_stackcheck(rx);
    rx->exprdepth = 0;
    set_sigl(rx, line);
    f = frame_new(rx, rx->fr);
    f->vars = rx->fr->vars;
    f->internal = 1;
    f->calltype = calltype;
    set_args(rx, f, args, nargs);
    rx->fr = f;
    if (f->trace == TR_LABELS && !rx->indebug) trace_clause(rx, rx->prog, label, " *-* ");
    st = rx_exec_routine(rx, label);
    rx->fr = f->up;
    rx->cprog = sp;
    rx->cclause = sc;
    rx->exprdepth = sx;
    rx->ctldepth = sd;
    rx->depth--;
    if (st == S_RETURN && rx->hasret) { r = rx->ret; rx->ret = 0; rx->hasret = 0; }
    frame_free(rx, f);
    return r;
}

/* ------------------------------------------------------------------ */
/* Program start-up                                                     */
/* ------------------------------------------------------------------ */

void rx_session_init(RxSession *s)
{
    memset(s, 0, sizeof(*s));
    s->host = rx_default_host;
    s->rexxpath = getenv("REXXPATH");
#if defined(__MINT__) || defined(__atarist__)
    if (!s->rexxpath) s->rexxpath = "C:\\REXX";
#endif
}

void rx_session_free(RxSession *s)
{
    RxLine *l, *nl;
    RxClip *c, *nc;
    RxLib *b, *nb;
    for (l = s->qhead; l; l = nl) { nl = l->next; free(l); }
    for (c = s->clips; c; c = nc) { nc = c->next; free(c->name); free(c->val); free(c); }
    for (b = s->libs; b; b = nb) { nb = b->next; free(b->name); free(b); }
    s->qhead = s->qtail = 0;
    s->clips = 0;
    s->libs = 0;
}

Rx *rx_new(RxSession *ses, Rx *parent)
{
    Rx *rx = (Rx *)malloc(sizeof(Rx));
    if (!rx) return 0;
    memset(rx, 0, sizeof(Rx));
    rx->ses = ses;
    rx->parent = parent;
    rx->limit = ses->memlimit;
    rx->cond = -1;
    rx->cclause = -1;
    rx->seed = (unsigned long)plat_ms() * 2654435761UL + (unsigned long)plat_pid();
    return rx;
}

void rx_delete(Rx *rx)
{
    rx_close_files(rx);
    rx_freeall(rx);
    free(rx);
}

/* Compile and run.  Returns the program's return code; *ok is 0 if the
 * program ended with an error. */
static int run_source(Rx *rx, const char *src, long len, Str **args, int nargs,
                      const char *host, int *ok)
{
    jmp_buf jb;
    Frame *f;
    volatile int outer = 0;
    rx->jb = &jb;
    *ok = 1;
    if (!rx->ses->stackbase) { rx->ses->stackbase = (char *)&jb; outer = 1; }
    rx->t0 = plat_ms();
    if (setjmp(jb) == 0) {
        f = frame_new(rx, 0);
        if (host) {
            str_unref(rx, f->addr);
            str_unref(rx, f->paddr);
            f->addr = str_cstr(rx, host);
            f->paddr = str_ref(f->addr);
        }
        f->vars = vt_new(rx, 64);
        f->ownvars = 1;
        f->calltype = rx->invtype;
        set_args(rx, f, args, nargs);
        rx->fr = f;
        rx->prog = rx_compile(rx, src, len, 0);
        rx_exec_routine(rx, 0);
    } else {
        if (rx->cond == C_SYNTAX && !rx->terminating) {
            /* error before any routine level existed (compile) */
            if (!rx->fr) {
                Frame *tf = (Frame *)rx_alloc(rx, sizeof(Frame));
                memset(tf, 0, sizeof(Frame));
                rx->fr = tf;
            }
            report_error(rx);
            rx->rc = rx_severity(rx->errcode);
            rx->terminating = 1;
        }
    }
    rx->jb = 0;
    if (outer) rx->ses->stackbase = 0;
    if (rx->terminating) { *ok = 0; return rx->rc; }
    if (rx->hasret && rx->ret) {
        long v;
        if (rx_getlong(rx->ret, &v)) return (int)v;
    }
    return 0;
}

static RX_NOINLINE char *load_file(const char *name, long *len)
{
    PFile fp;
    char *buf;
    long n, cap = 4096;
    if (pf_open(&fp, name, 'R') < 0) return 0;
    buf = (char *)malloc((size_t)cap);
    n = 0;
    while (buf) {
        long r;
        if (n == cap) {
            char *nb = (char *)realloc(buf, (size_t)cap * 2);
            if (!nb) { free(buf); buf = 0; break; }
            buf = nb;
            cap *= 2;
        }
        r = pf_read(&fp, buf + n, cap - n);
        if (r <= 0) break;
        n += r;
    }
    pf_close(&fp);
    *len = n;
    return buf;
}

int rx_run_file(RxSession *ses, Rx *parent, const char *name, int invtype,
                Str **args, int nargs, int wantres, char **res, long *reslen,
                const char *host, int *okp)
{
    long len;
    char *src = load_file(name, &len);
    Rx *rx;
    Str **cargs = 0;
    int i, rc, ok;
    if (res) *res = 0;
    if (okp) *okp = 0;
    if (!src) return -1;
    rx = rx_new(ses, parent);
    if (!rx) { free(src); return -1; }
    {
        jmp_buf jb;
        rx->jb = &jb;
        if (setjmp(jb)) { rx->jb = 0; rx_delete(rx); free(src); return 20; }
        rx->called = str_cstr(rx, name);
        rx->resolved = str_cstr(rx, name);
        rx->invtype = invtype;
        rx->wantres = wantres;
        if (nargs) {
            cargs = (Str **)rx_alloc(rx, nargs * (long)sizeof(Str *));
            for (i = 0; i < nargs; i++)
                cargs[i] = args[i] ? str_new(rx, args[i]->d, args[i]->len) : 0;
        }
        rx->jb = 0;
    }
    if (!host && parent && parent->fr) {
        char hb[128];
        long hl = parent->fr->addr->len < 127 ? parent->fr->addr->len : 127;
        memcpy(hb, parent->fr->addr->d, (size_t)hl);
        hb[hl] = 0;
        rc = run_source(rx, src, len, cargs, nargs, hb, &ok);
    } else rc = run_source(rx, src, len, cargs, nargs, host, &ok);
    free(src);
    if (ok && res && rx->hasret && rx->ret) {
        *res = (char *)malloc((size_t)rx->ret->len + 1);
        if (*res) {
            memcpy(*res, rx->ret->d, (size_t)rx->ret->len + 1);
            *reslen = rx->ret->len;
        }
    }
    rx_delete(rx);
    if (okp) *okp = ok;
    return rc;
}

int rx_run_string(RxSession *ses, const char *src, long len, const char *arg, const char *host)
{
    Rx *rx = rx_new(ses, 0);
    Str *a[1];
    int rc, ok, n = 0;
    jmp_buf jb;
    if (!rx) return 20;
    rx->jb = &jb;
    if (setjmp(jb)) { rx_delete(rx); return 20; }
    rx->called = str_cstr(rx, "(string)");
    rx->resolved = str_cstr(rx, "(string)");
    if (arg) { a[0] = str_cstr(rx, arg); n = 1; }
    rx->jb = 0;
    rc = run_source(rx, src, len, a, n, host, &ok);
    rx_delete(rx);
    return rc;
}

/* search order: as given, then with the default extension; in the
 * current directory and then each REXXPATH entry (';' or ',' separated) */
static int try_dir(const char *dir, const char *name, long nl, int hasext,
                   char *buf, long bufsize)
{
    static const char *const exts[] = { "", ".REX", ".rex", ".rexx", ".REXX", 0 };
    long dl = (long)strlen(dir), i;
    int k, variant;
    for (k = 0; exts[k]; k++) {
        if (hasext && k) break;
        for (variant = 0; variant < 3; variant++) {
            long o;
            if (dl + nl + 8 >= bufsize) return 0;
            strcpy(buf, dir);
            o = dl;
            for (i = 0; i < nl; i++) {
                char ch = name[i];
                if (variant == 1 && ch >= 'A' && ch <= 'Z') ch += 32;
                if (variant == 2 && ch >= 'a' && ch <= 'z') ch -= 32;
                buf[o++] = ch;
            }
            buf[o] = 0;
            strcat(buf, exts[k]);
            if (plat_exists(buf)) return 1;
        }
    }
    return 0;
}

char *rx_find_program(RxSession *ses, const char *name, char *buf, long bufsize)
{
    const char *path;
    long nl = (long)strlen(name), i;
    int haspath = 0, hasext = 0;
    for (i = 0; i < nl; i++) {
        if (name[i] == '/' || name[i] == '\\' || name[i] == ':') { haspath = 1; hasext = 0; }
        if (name[i] == '.') hasext = 1;
    }
    if (try_dir("", name, nl, hasext, buf, bufsize)) return buf;
    if (haspath || !ses->rexxpath) return 0;
    path = ses->rexxpath;
    for (;;) {
        char dir[256];
        long dl = 0;
        while (*path == ';' || *path == ',') path++;
        if (!*path) break;
        while (*path && *path != ';' && *path != ',' && dl < 250) dir[dl++] = *path++;
        if (dl && dir[dl - 1] != '/' && dir[dl - 1] != '\\') {
#if defined(__MINT__) || defined(__atarist__)
            dir[dl++] = '\\';
#else
            dir[dl++] = '/';
#endif
        }
        dir[dl] = 0;
        if (try_dir(dir, name, nl, hasext, buf, bufsize)) return buf;
    }
    return 0;
}
