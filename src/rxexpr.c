/*
 * STREX - rxexpr.c: expression evaluation and function calls.
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * Expressions are evaluated straight from the token list by recursive
 * descent (no syntax tree is kept, which saves memory).  Operands are
 * resolved strictly left to right and there is no short-circuiting,
 * as the ARexx manual requires.
 *
 * Priorities (high to low):
 *   8 prefix ~ + -     7 **      6 * / % //     5 + -
 *   4 || blank abuttal 3 comparisons  2 &   1 | &&
 */
#include <stdlib.h>
#include <string.h>
#include "rexx.h"

typedef struct Ex {
    Rx   *rx;
    Prog *p;
    long  pos, end;
    const char *const *stop;
} Ex;

static Str *ex_or(Ex *e);

static Tok *cur(Ex *e) { return e->pos < e->end ? &e->p->toks[e->pos] : 0; }

int rx_kwmatch(Prog *p, Tok *t, const char *kw)
{
    long n = (long)strlen(kw);
    return t->type == T_SYM && !(t->flags & TF_CONST) && t->len == n &&
           memcmp(TOKTXT(p, t), kw, (size_t)n) == 0;
}

static int is_stop(Ex *e, Tok *t)
{
    const char *const *k;
    if (!e->stop || t->type != T_SYM) return 0;
    for (k = e->stop; *k; k++) if (rx_kwmatch(e->p, t, *k)) return 1;
    return 0;
}

static int is_op(Tok *t, int op) { return t && t->type == T_OP && t->len == op; }

/* value of a symbol token */
Str *rx_symval(Rx *rx, Prog *p, Tok *t)
{
    const char *n = TOKTXT(p, t);
    long len = t->len, i;
    int compound = 0;
    Str *v, *dn = 0;

    if (t->flags & TF_CONST) return str_new(rx, n, len);
    for (i = 0; i < len - 1; i++) if (n[i] == '.') { compound = 1; break; }
    if (compound) {
        dn = var_derive(rx, n, len);
        if (rx_tracing(rx, TR_INTER)) rx_trace_val(rx, ">C>", dn);
        v = var_get(rx, rx->fr->vars, dn->d, dn->len);
    } else v = var_get(rx, rx->fr->vars, n, len);
    if (v) {
        str_unref(rx, dn);
        if (rx_tracing(rx, TR_INTER)) rx_trace_val(rx, ">V>", v);
        return str_ref(v);
    }
    if (!dn) dn = str_new(rx, n, len);
    if (rx_tracing(rx, TR_INTER)) rx_trace_val(rx, ">U>", dn);
    if ((rx->fr->sigon & (1u << C_NOVALUE)) && !rx->indebug) rx_raise(rx, C_NOVALUE);
    return dn;
}

int rx_compare(Rx *rx, int op, Str *a, Str *b)
{
    int c, r;
    long i, n;
    const char *pa, *pb;
    long la, lb;

    switch (op) {
    case OP_SEQ: return a->len == b->len && memcmp(a->d, b->d, (size_t)a->len) == 0;
    case OP_SNE: return !(a->len == b->len && memcmp(a->d, b->d, (size_t)a->len) == 0);
    case OP_SGT: case OP_SGE: case OP_SLT: case OP_SLE:
        n = a->len < b->len ? a->len : b->len;
        c = memcmp(a->d, b->d, (size_t)n);
        if (c == 0) c = a->len < b->len ? -1 : a->len > b->len;
        else c = c < 0 ? -1 : 1;
        break;
    default:
        if (rx_isnum(rx, a) && rx_isnum(rx, b) && rx_numcmp(rx, a, b, &r)) { c = r; break; }
        pa = a->d; la = a->len;
        pb = b->d; lb = b->len;
        while (la && *pa == ' ') { pa++; la--; }
        while (lb && *pb == ' ') { pb++; lb--; }
        n = la > lb ? la : lb;
        c = 0;
        for (i = 0; i < n; i++) {
            int ca = i < la ? (unsigned char)pa[i] : ' ';
            int cb = i < lb ? (unsigned char)pb[i] : ' ';
            if (ca != cb) { c = ca < cb ? -1 : 1; break; }
        }
        break;
    }
    switch (op) {
    case OP_EQ: return c == 0;
    case OP_NE: return c != 0;
    case OP_GT: case OP_SGT: return c > 0;
    case OP_GE: case OP_SGE: return c >= 0;
    case OP_LT: case OP_SLT: return c < 0;
    case OP_LE: case OP_SLE: return c <= 0;
    }
    return 0;
}

static Str *ex_call(Ex *e, const char *name, long nlen, int literal)
{
    Rx *rx = e->rx;
    Str **args = 0, *r;
    int n = 0, cap = 0, i;
    const char *const *ostop = e->stop;
    Tok *t;

    e->pos++;                           /* '(' */
    e->stop = 0;
    t = cur(e);
    if (t && t->type == T_RP) e->pos++;
    else for (;;) {
        Str *a = 0;
        t = cur(e);
        if (!t) rx_error(rx, 42);
        if (t->type != T_COMMA && t->type != T_RP) a = ex_or(e);
        if (n >= cap) {
            Str **na;
            cap = cap * 2 + 4;
            na = (Str **)rx_alloc(rx, cap * (long)sizeof(Str *));
            if (n) memcpy(na, args, (size_t)n * sizeof(Str *));
            rx_free(rx, args);
            args = na;
        }
        args[n++] = a;
        t = cur(e);
        if (!t) rx_error(rx, 42);
        if (t->type == T_COMMA) { e->pos++; continue; }
        if (t->type == T_RP) { e->pos++; break; }
        rx_error(rx, 41);
    }
    e->stop = ostop;
    if (++rx->exprdepth > RX_MAXNEST) rx_error(rx, 43);
    r = rx_function(rx, name, nlen, literal, args, n, 1);
    rx->exprdepth--;
    for (i = 0; i < n; i++) str_unref(rx, args[i]);
    rx_free(rx, args);
    if (!r) rx_error(rx, 16);
    if (rx_tracing(rx, TR_INTER)) rx_trace_val(rx, ">F>", r);
    return r;
}

static Str *ex_term(Ex *e)
{
    Rx *rx = e->rx;
    Tok *t = cur(e), *nx;
    Str *v;
    if (!t) rx_error(rx, 45);
    switch (t->type) {
    case T_SYM:
    case T_STR:
        nx = e->pos + 1 < e->end ? &e->p->toks[e->pos + 1] : 0;
        if (nx && nx->type == T_LP && !(nx->flags & TF_SPACE)) {
            const char *nm = TOKTXT(e->p, t);
            long nl = t->len;
            e->pos++;
            return ex_call(e, nm, nl, t->type == T_STR);
        }
        e->pos++;
        if (t->type == T_STR) {
            v = str_new(rx, TOKTXT(e->p, t), t->len);
            if (rx_tracing(rx, TR_INTER)) rx_trace_val(rx, ">L>", v);
            return v;
        }
        return rx_symval(rx, e->p, t);
    case T_LP: {
        const char *const *ostop = e->stop;
        e->pos++;
        if (++rx->exprdepth > RX_MAXNEST) rx_error(rx, 43);
        rx_stackcheck(rx);
        e->stop = 0;
        v = ex_or(e);
        e->stop = ostop;
        rx->exprdepth--;
        t = cur(e);
        if (!t || t->type != T_RP) rx_error(rx, 42);
        e->pos++;
        return v;
    }
    case T_RP:
        rx_error(rx, 42);
    default:
        rx_error(rx, 41);
    }
    return 0;
}

static Str *ex_unary(Ex *e)
{
    Tok *t = cur(e);
    if (t && t->type == T_OP && (t->len == OP_ADD || t->len == OP_SUB || t->len == OP_NOT)) {
        int op = t->len;
        Str *v, *r;
        e->pos++;
        v = ex_unary(e);
        r = rx_prefix(e->rx, op, v);
        str_unref(e->rx, v);
        if (rx_tracing(e->rx, TR_INTER)) rx_trace_val(e->rx, ">P>", r);
        return r;
    }
    return ex_term(e);
}

static Str *binop(Ex *e, int op, Str *l, Str *r)
{
    Rx *rx = e->rx;
    Str *v;
    switch (op) {
    case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV:
    case OP_IDIV: case OP_REM: case OP_POW:
        v = rx_arith(rx, op, l, r);
        break;
    case OP_CAT: v = str_cat(rx, l, r, 0); break;
    case OP_AND: { int a = rx_bool(rx, l), b = rx_bool(rx, r); v = str_long(rx, a & b); break; }
    case OP_OR:  { int a = rx_bool(rx, l), b = rx_bool(rx, r); v = str_long(rx, a | b); break; }
    case OP_XOR: { int a = rx_bool(rx, l), b = rx_bool(rx, r); v = str_long(rx, a ^ b); break; }
    default:     v = str_long(rx, rx_compare(rx, op, l, r)); break;
    }
    str_unref(rx, l);
    str_unref(rx, r);
    if (rx_tracing(rx, TR_INTER)) rx_trace_val(rx, ">O>", v);
    return v;
}

static Str *ex_pow(Ex *e)
{
    Str *l = ex_unary(e);
    while (is_op(cur(e), OP_POW)) {
        e->pos++;
        l = binop(e, OP_POW, l, ex_unary(e));
    }
    return l;
}

static Str *ex_mul(Ex *e)
{
    Str *l = ex_pow(e);
    Tok *t;
    while ((t = cur(e)) && t->type == T_OP &&
           (t->len == OP_MUL || t->len == OP_DIV || t->len == OP_IDIV || t->len == OP_REM)) {
        int op = t->len;
        e->pos++;
        l = binop(e, op, l, ex_pow(e));
    }
    return l;
}

static Str *ex_add(Ex *e)
{
    Str *l = ex_mul(e);
    Tok *t;
    while ((t = cur(e)) && t->type == T_OP && (t->len == OP_ADD || t->len == OP_SUB)) {
        int op = t->len;
        e->pos++;
        l = binop(e, op, l, ex_mul(e));
    }
    return l;
}

static Str *ex_cat(Ex *e)
{
    Str *l = ex_add(e), *r, *v;
    Tok *t;
    for (;;) {
        t = cur(e);
        if (!t) break;
        if (t->type == T_OP && t->len == OP_CAT) {
            e->pos++;
            l = binop(e, OP_CAT, l, ex_add(e));
            continue;
        }
        if ((t->type == T_SYM || t->type == T_STR || t->type == T_LP) && !is_stop(e, t)) {
            int blank = (t->flags & TF_SPACE) != 0;
            r = ex_add(e);
            v = str_cat(e->rx, l, r, blank);
            str_unref(e->rx, l);
            str_unref(e->rx, r);
            if (rx_tracing(e->rx, TR_INTER)) rx_trace_val(e->rx, ">O>", v);
            l = v;
            continue;
        }
        break;
    }
    return l;
}

static int is_cmp(int op) { return op >= OP_EQ && op <= OP_SLE; }

static Str *ex_cmp(Ex *e)
{
    Str *l = ex_cat(e);
    Tok *t;
    while ((t = cur(e)) && t->type == T_OP && is_cmp(t->len)) {
        int op = t->len;
        e->pos++;
        l = binop(e, op, l, ex_cat(e));
    }
    return l;
}

static Str *ex_and(Ex *e)
{
    Str *l = ex_cmp(e);
    while (is_op(cur(e), OP_AND)) {
        e->pos++;
        l = binop(e, OP_AND, l, ex_cmp(e));
    }
    return l;
}

static Str *ex_or(Ex *e)
{
    Str *l = ex_and(e);
    Tok *t;
    while ((t = cur(e)) && t->type == T_OP && (t->len == OP_OR || t->len == OP_XOR)) {
        int op = t->len;
        e->pos++;
        l = binop(e, op, l, ex_and(e));
    }
    return l;
}

Str *rx_eval(Rx *rx, Prog *p, long *pos, long end, const char *const *stop)
{
    Ex e;
    Str *v;
    if (*pos >= end) return 0;
    e.rx = rx; e.p = p; e.pos = *pos; e.end = end; e.stop = stop;
    v = ex_or(&e);
    *pos = e.pos;
    return v;
}

Str *rx_evalall(Rx *rx, Prog *p, long pos, long end)
{
    Str *v = rx_eval(rx, p, &pos, end, 0);
    if (!v) rx_error(rx, 45);
    if (pos < end) rx_error(rx, p->toks[pos].type == T_RP ? 42 : 35);
    return v;
}

/* ---------------- function resolution ---------------- */

/* kept out of line so its path buffers are not on the stack of every
 * nested call (the C stack is small on a 4 MB ST) */
static RX_NOINLINE Str *call_external(Rx *rx, const char *name, long nlen,
                                      Str **args, int nargs)
{
    char nbuf[128], path[256];
    char *res = 0;
    long reslen = 0;
    int ok;
    if (nlen >= (long)sizeof(nbuf) - 8) rx_error(rx, 15);
    memcpy(nbuf, name, (size_t)nlen);
    nbuf[nlen] = 0;
    if (nargs > RX_MAXARGS) rx_error(rx, 17);
    if (!rx_find_program(rx->ses, nbuf, path, sizeof(path))) rx_error(rx, 15);
    rx_run_file(rx->ses, rx, path, 1, args, nargs, 1, &res, &reslen, 0, &ok);
    if (!ok) { free(res); rx_error(rx, 12); }
    if (res) {
        Str *r = str_new(rx, res, reslen);
        free(res);
        return r;
    }
    return 0;
}

Str *rx_function(Rx *rx, const char *name, long nlen, int literal,
                 Str **args, int nargs, int needvalue)
{
    BifFn bif;
    if (!literal) {
        long lab = rx_find_label(rx->prog, name, nlen);
        if (lab >= 0) return rx_call_internal(rx, lab, args, nargs, needvalue ? 1 : 2);
    }
    bif = rx_find_bif(name, nlen);
    if (bif) {
        if (nargs > RX_MAXARGS) rx_error(rx, 17);
        return bif(rx, nargs, args);
    }
    return call_external(rx, name, nlen, args, nargs);
}
