/*
 * STREX - rxlex.c: source scanner and clause structure.
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * The program is tokenised once.  Clauses are split at ';', line ends,
 * labels, and around THEN/ELSE/OTHERWISE as ARexx does ("IF expr ; THEN ;
 * statement").  A structural pass then links IF/THEN/ELSE, DO/END and
 * SELECT/WHEN/OTHERWISE/END so the executor never has to search.
 */
#include <string.h>
#include "rexx.h"

static const char *const kwnames[] = {
    "", "ADDRESS", "ARG", "BREAK", "CALL", "DO", "DROP", "ECHO", "ELSE",
    "END", "EXIT", "IF", "INTERPRET", "ITERATE", "LEAVE", "NOP", "NUMERIC",
    "OPTIONS", "OTHERWISE", "PARSE", "PROCEDURE", "PULL", "PUSH", "QUEUE",
    "RETURN", "SAY", "SELECT", "SHELL", "SIGNAL", "THEN", "TRACE", "UPPER",
    "WHEN"
};

const char *rx_kwname(int kw) { return kwnames[kw]; }

typedef struct Lex {
    Rx   *rx;
    Prog *p;
    const char *s;
    long n, i, line;
    int  fixedline;             /* INTERPRET: every clause gets one line */
    long *t0, *t1, *tl;         /* per token: src start, src end, line   */
    long tcap;
    long ctok0;                 /* first token of the current clause     */
} Lex;

static int symch(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '.' || c == '!' || c == '?' ||
           c == '$' || c == '_' || c == '@' || c == '#';
}

static int isdig(int c) { return c >= '0' && c <= '9'; }

static void lerr(Lex *L, int code)
{
    L->rx->errline = L->line;
    L->rx->cprog = 0;
    rx_error(L->rx, code);
}

static long pool_put(Lex *L, const char *s, long n)
{
    Prog *p = L->p;
    long off;
    if (p->poollen + n + 1 > p->poolcap) {
        long nc = p->poolcap * 2 + n + 64;
        p->pool = (char *)rx_realloc(L->rx, p->pool, nc);
        p->poolcap = nc;
    }
    off = p->poollen;
    if (n) memcpy(p->pool + off, s, (size_t)n);
    p->poollen += n;
    p->pool[p->poollen] = 0;
    return off;
}

static void pool_putc(Lex *L, char c) { pool_put(L, &c, 1); }

static void tok_add(Lex *L, int type, int flags, long off, long len, long s0, long s1)
{
    Prog *p = L->p;
    Tok *t;
    if (p->ntoks >= p->tokcap) {
        long nc = p->tokcap * 2 + 64;
        p->toks = (Tok *)rx_realloc(L->rx, p->toks, nc * (long)sizeof(Tok));
        L->t0 = (long *)rx_realloc(L->rx, L->t0, nc * (long)sizeof(long));
        L->t1 = (long *)rx_realloc(L->rx, L->t1, nc * (long)sizeof(long));
        L->tl = (long *)rx_realloc(L->rx, L->tl, nc * (long)sizeof(long));
        p->tokcap = nc;
    }
    if (len > 65535L) lerr(L, 9);
    t = &p->toks[p->ntoks];
    t->type = (unsigned char)type;
    t->flags = (unsigned char)flags;
    t->off = off;
    t->len = (unsigned short)len;
    L->t0[p->ntoks] = s0;
    L->t1[p->ntoks] = s1;
    L->tl[p->ntoks] = L->line;
    p->ntoks++;
}

static int kw_lookup(Prog *p, Tok *t)
{
    int k;
    const char *s = TOKTXT(p, t);
    if (t->type != T_SYM || (t->flags & TF_CONST)) return KW_NONE;
    for (k = 1; k <= KW_WHEN; k++)
        if ((long)strlen(kwnames[k]) == t->len && memcmp(kwnames[k], s, t->len) == 0)
            return k;
    return KW_NONE;
}

static void push_clause(Lex *L, int kind, int kw, long a, long b)
{
    Prog *p = L->p;
    Clause *c;
    if (p->ncl >= p->clcap) {
        long nc = p->clcap * 2 + 32;
        p->cl = (Clause *)rx_realloc(L->rx, p->cl, nc * (long)sizeof(Clause));
        p->clcap = nc;
    }
    c = &p->cl[p->ncl++];
    c->tok = a;
    c->ntok = b - a;
    c->line = L->tl[a];
    c->s0 = L->t0[a];
    c->s1 = L->t1[b - 1];
    c->next = c->aux = c->aux2 = -1;
    c->kind = (unsigned char)kind;
    c->kw = (unsigned char)kw;
}

/* classify tokens a..b-1 as one or more clauses */
static void finish(Lex *L, long a, long b)
{
    Prog *p = L->p;
    Tok *t;
    int kw;
    long k;
    int depth;

    while (a < b) {
        t = &p->toks[a];
        if (t->type == T_SYM && !(t->flags & TF_CONST) && b - a >= 2 &&
            p->toks[a + 1].type == T_OP && p->toks[a + 1].len == OP_EQ) {
            push_clause(L, CL_ASSIGN, 0, a, b);
            return;
        }
        kw = kw_lookup(p, t);
        if (kw == KW_THEN || kw == KW_ELSE || kw == KW_OTHERWISE) {
            push_clause(L, CL_INSTR, kw, a, a + 1);
            a++;
            continue;
        }
        if (kw == KW_IF || kw == KW_WHEN) {
            depth = 0;
            for (k = a + 1; k < b; k++) {
                Tok *u = &p->toks[k];
                if (u->type == T_LP) depth++;
                else if (u->type == T_RP) depth--;
                else if (depth == 0 && kw_lookup(p, u) == KW_THEN) break;
            }
            if (k < b) {
                push_clause(L, CL_INSTR, kw, a, k);
                push_clause(L, CL_INSTR, KW_THEN, k, k + 1);
                a = k + 1;
                continue;
            }
        }
        push_clause(L, kw ? CL_INSTR : CL_CMD, kw, a, b);
        return;
    }
}

static void end_clause(Lex *L)
{
    if (L->p->ntoks > L->ctok0) finish(L, L->ctok0, L->p->ntoks);
    L->ctok0 = L->p->ntoks;
}

/* hex ('x') or binary ('b') string to packed form; 0 if invalid */
int rx_x2c(const char *in, long n, char *out, long *outn, int bin)
{
    long i, nd = 0, k, o = 0;
    int v, per = bin ? 8 : 2;
    char *dg = out;             /* digits are compacted in place first  */
    for (i = 0; i < n; i++) {
        int c = (unsigned char)in[i];
        if (c == ' ' || c == '\t') continue;
        if (bin) { if (c != '0' && c != '1') return 0; v = c - '0'; }
        else if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else return 0;
        dg[nd++] = (char)v;
    }
    /* pack from the right so a short first group is padded on the left */
    {
        long nbytes = (nd + per - 1) / per;
        long pad = nbytes * per - nd;
        char tmp[8];
        long src = 0;
        /* work forwards with a virtual left pad */
        for (k = 0; k < nbytes; k++) {
            int j, acc = 0;
            for (j = 0; j < per; j++) {
                long idx = k * per + j - pad;
                tmp[j] = (char)(idx < 0 ? 0 : dg[src++]);
            }
            for (j = 0; j < per; j++) acc = acc * (bin ? 2 : 16) + tmp[j];
            out[o++] = (char)acc;
        }
    }
    *outn = o;
    return 1;
}

static void lex_string(Lex *L, int flags)
{
    const char *s = L->s;
    char q = s[L->i];
    long s0 = L->i, off = L->p->poollen, len, sl = L->line;
    L->i++;
    for (;;) {
        if (L->i >= L->n) { L->line = sl; lerr(L, 5); }
        if (s[L->i] == q) {
            if (L->i + 1 < L->n && s[L->i + 1] == q) { pool_putc(L, q); L->i += 2; continue; }
            L->i++;
            break;
        }
        if (s[L->i] == '\n') { L->line++; L->i++; continue; }
        if (s[L->i] == '\r') { L->i++; continue; }
        pool_putc(L, s[L->i]);
        L->i++;
    }
    len = L->p->poollen - off;
    if (L->i < L->n) {
        int c = s[L->i];
        if ((c == 'x' || c == 'X' || c == 'b' || c == 'B') &&
            !(L->i + 1 < L->n && symch((unsigned char)s[L->i + 1]))) {
            long on;
            if (!rx_x2c(L->p->pool + off, len, L->p->pool + off, &on,
                        c == 'b' || c == 'B'))
                lerr(L, 8);
            L->p->poollen = off + on;
            len = on;
            L->i++;
        }
    }
    tok_add(L, T_STR, flags, off, len, s0, L->i);
}

static void lex_symbol(Lex *L, int flags)
{
    const char *s = L->s;
    long st = L->i, k, off;
    while (L->i < L->n && symch((unsigned char)s[L->i])) L->i++;
    if ((isdig((unsigned char)s[st]) || s[st] == '.') &&
        (s[L->i - 1] == 'e' || s[L->i - 1] == 'E') &&
        L->i + 1 < L->n && (s[L->i] == '+' || s[L->i] == '-') &&
        isdig((unsigned char)s[L->i + 1])) {
        int dots = 0, digs = 0, ok = 1;
        for (k = st; k < L->i - 1; k++) {
            if (s[k] == '.') dots++;
            else if (isdig((unsigned char)s[k])) digs++;
            else ok = 0;
        }
        if (ok && dots <= 1 && digs) {
            L->i++;
            while (L->i < L->n && isdig((unsigned char)s[L->i])) L->i++;
        }
    }
    off = L->p->poollen;
    for (k = st; k < L->i; k++) {
        char c = s[k];
        if (c >= 'a' && c <= 'z') c -= 32;
        pool_putc(L, c);
    }
    if (isdig((unsigned char)s[st]) || s[st] == '.') flags |= TF_CONST;
    tok_add(L, T_SYM, flags, off, L->i - st, st, L->i);
}

static int isnot(int c) { return c == '\\' || c == '~' || c == '^' || c == 0xAC; }

static int lex_op(Lex *L)
{
    const char *s = L->s;
    long i = L->i;
    int c = (unsigned char)s[i];
    int c1 = i + 1 < L->n ? (unsigned char)s[i + 1] : 0;
    int c2 = i + 2 < L->n ? (unsigned char)s[i + 2] : 0;
    int op = 0, len = 1;
    switch (c) {
    case '+': op = OP_ADD; break;
    case '-': op = OP_SUB; break;
    case '*': if (c1 == '*') { op = OP_POW; len = 2; } else op = OP_MUL; break;
    case '/': if (c1 == '/') { op = OP_REM; len = 2; } else op = OP_DIV; break;
    case '%': op = OP_IDIV; break;
    case '|': if (c1 == '|') { op = OP_CAT; len = 2; } else op = OP_OR; break;
    case '&': if (c1 == '&') { op = OP_XOR; len = 2; } else op = OP_AND; break;
    case '=': if (c1 == '=') { op = OP_SEQ; len = 2; } else op = OP_EQ; break;
    case '>':
        if (c1 == '>') { if (c2 == '=') { op = OP_SGE; len = 3; } else { op = OP_SGT; len = 2; } }
        else if (c1 == '=') { op = OP_GE; len = 2; }
        else if (c1 == '<') { op = OP_NE; len = 2; }
        else op = OP_GT;
        break;
    case '<':
        if (c1 == '<') { if (c2 == '=') { op = OP_SLE; len = 3; } else { op = OP_SLT; len = 2; } }
        else if (c1 == '=') { op = OP_LE; len = 2; }
        else if (c1 == '>') { op = OP_NE; len = 2; }
        else op = OP_LT;
        break;
    default:
        if (!isnot(c)) return 0;
        if (c1 == '=') { if (c2 == '=') { op = OP_SNE; len = 3; } else { op = OP_NE; len = 2; } }
        else if (c1 == '>') { if (c2 == '>') { op = OP_SLE; len = 3; } else { op = OP_LE; len = 2; } }
        else if (c1 == '<') { if (c2 == '<') { op = OP_SGE; len = 3; } else { op = OP_GE; len = 2; } }
        else op = OP_NOT;
        break;
    }
    return op | (len << 8);
}

static void add_label(Lex *L, Tok *t, long cl)
{
    Prog *p = L->p;
    if (rx_find_label(p, TOKTXT(p, t), t->len) >= 0) return;
    if (p->nlabels >= p->labcap) {
        long nc = p->labcap * 2 + 8;
        p->labels = (Label *)rx_realloc(L->rx, p->labels, nc * (long)sizeof(Label));
        p->labcap = nc;
    }
    p->labels[p->nlabels].off = t->off;
    p->labels[p->nlabels].len = t->len;
    p->labels[p->nlabels].cl = cl;
    p->nlabels++;
}

long rx_find_label(Prog *p, const char *name, long len)
{
    long i;
    for (i = 0; i < p->nlabels; i++)
        if (p->labels[i].len == len && memcmp(p->pool + p->labels[i].off, name, (size_t)len) == 0)
            return p->labels[i].cl;
    return -1;
}

/* ---------------- structural pass ---------------- */

static int is_kw(Prog *p, long j, int kw)
{
    return j < p->ncl && p->cl[j].kind == CL_INSTR && p->cl[j].kw == kw;
}

static void serr(Lex *L, long j, int code)
{
    Prog *p = L->p;
    L->rx->errline = j < p->ncl ? p->cl[j].line : (p->ncl ? p->cl[p->ncl - 1].line : L->line);
    L->rx->cprog = 0;
    rx_error(L->rx, code);
}

static void chk_stmt(Lex *L, long j, long from)
{
    Prog *p = L->p;
    if (j >= p->ncl) serr(L, from, 29);
    if (p->cl[j].kind != CL_INSTR) return;
    switch (p->cl[j].kw) {
    case KW_ELSE: case KW_OTHERWISE: serr(L, j, 21); break;
    case KW_THEN: case KW_WHEN: serr(L, j, 20); break;
    case KW_END: serr(L, j, 26); break;
    }
}

static long st_stmt(Lex *L, long i)
{
    Prog *p = L->p;
    Clause *c = &p->cl[i];
    long j, k;
    if (c->kind != CL_INSTR) { c->next = i + 1; return i + 1; }
    switch (c->kw) {
    case KW_IF:
        if (!is_kw(p, i + 1, KW_THEN)) serr(L, i, 24);
        chk_stmt(L, i + 2, i);
        j = st_stmt(L, i + 2);
        c = &p->cl[i];
        c->aux = i + 1;
        p->cl[i + 1].next = i + 2;
        if (is_kw(p, j, KW_ELSE)) {
            chk_stmt(L, j + 1, j);
            k = st_stmt(L, j + 1);
            c = &p->cl[i];
            c->aux2 = j;
            p->cl[j].next = k;
            c->next = k;
            return k;
        }
        c->next = j;
        return j;
    case KW_DO:
        j = i + 1;
        for (;;) {
            if (j >= p->ncl) serr(L, i, 26);
            if (is_kw(p, j, KW_END)) break;
            j = st_stmt(L, j);
        }
        c = &p->cl[i];
        c->aux = j;
        p->cl[j].next = j + 1;
        c->next = j + 1;
        return j + 1;
    case KW_SELECT:
        j = i + 1;
        if (!is_kw(p, j, KW_WHEN)) serr(L, j < p->ncl ? j : i, j < p->ncl ? 23 : 26);
        while (is_kw(p, j, KW_WHEN)) {
            long w = j;
            if (!is_kw(p, j + 1, KW_THEN)) serr(L, j, 24);
            chk_stmt(L, j + 2, j);
            k = st_stmt(L, j + 2);
            p->cl[w].aux = w + 1;
            p->cl[w].next = k;
            j = k;
        }
        if (is_kw(p, j, KW_OTHERWISE)) {
            long o = j;
            j++;
            while (!is_kw(p, j, KW_END)) {
                if (j >= p->ncl) serr(L, i, 26);
                j = st_stmt(L, j);
            }
            p->cl[o].next = j;
        } else if (!is_kw(p, j, KW_END)) {
            serr(L, j < p->ncl ? j : i, j < p->ncl ? 23 : 26);
        }
        c = &p->cl[i];
        c->aux = j;
        p->cl[j].next = j + 1;
        c->next = j + 1;
        return j + 1;
    default:
        c->next = i + 1;
        return i + 1;
    }
}

Prog *rx_compile(Rx *rx, const char *src, long len, long baseline)
{
    Lex L;
    Prog *p;
    int space = 0;
    long i;

    p = (Prog *)rx_alloc(rx, sizeof(Prog));
    memset(p, 0, sizeof(Prog));
    p->src = (char *)rx_alloc(rx, len + 1);
    memcpy(p->src, src, (size_t)len);
    p->src[len] = 0;
    p->srclen = len;
    p->poolcap = len + 64;
    p->pool = (char *)rx_alloc(rx, p->poolcap);
    p->pool[0] = 0;

    memset(&L, 0, sizeof(L));
    L.rx = rx;
    L.p = p;
    L.s = p->src;
    L.n = len;
    L.line = baseline > 0 ? baseline : 1;
    L.fixedline = baseline > 0;

    while (L.i < L.n) {
        int c = (unsigned char)L.s[L.i];
        if (c == '\n') {
            if (!L.fixedline) L.line++;
            L.i++;
            if (p->ntoks > L.ctok0 && p->toks[p->ntoks - 1].type == T_COMMA) {
                p->ntoks--;             /* continuation */
                space = 1;
                continue;
            }
            end_clause(&L);
            space = 0;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v' || c == 0x1a) {
            space = 1; L.i++; continue;
        }
        if (c == '/' && L.i + 1 < L.n && L.s[L.i + 1] == '*') {
            int depth = 1;
            long sl = L.line;
            L.i += 2;
            while (depth) {
                if (L.i >= L.n) { L.line = sl; lerr(&L, 6); }
                if (L.s[L.i] == '/' && L.i + 1 < L.n && L.s[L.i + 1] == '*') { depth++; L.i += 2; }
                else if (L.s[L.i] == '*' && L.i + 1 < L.n && L.s[L.i + 1] == '/') { depth--; L.i += 2; }
                else { if (L.s[L.i] == '\n' && !L.fixedline) L.line++; L.i++; }
            }
            continue;
        }
        if (c == ';') { end_clause(&L); space = 0; L.i++; continue; }
        if (c == '\'' || c == '"') { lex_string(&L, space ? TF_SPACE : 0); space = 0; continue; }
        if (symch(c)) { lex_symbol(&L, space ? TF_SPACE : 0); space = 0; continue; }
        if (c == '(') { tok_add(&L, T_LP, space ? TF_SPACE : 0, 0, 0, L.i, L.i + 1); L.i++; space = 0; continue; }
        if (c == ')') { tok_add(&L, T_RP, space ? TF_SPACE : 0, 0, 0, L.i, L.i + 1); L.i++; space = 0; continue; }
        if (c == ',') { tok_add(&L, T_COMMA, space ? TF_SPACE : 0, 0, 0, L.i, L.i + 1); L.i++; space = 0; continue; }
        if (c == ':') {
            if (p->ntoks - L.ctok0 == 1 && p->toks[p->ntoks - 1].type == T_SYM) {
                long cl = p->ncl;
                L.t1[p->ntoks - 1] = L.i + 1;
                push_clause(&L, CL_LABEL, 0, L.ctok0, p->ntoks);
                add_label(&L, &p->toks[p->ntoks - 1], cl);
                L.ctok0 = p->ntoks;
                L.i++;
                space = 0;
                continue;
            }
            lerr(&L, 8);
        }
        {
            int r = lex_op(&L);
            if (r) {
                long st = L.i;
                L.i += r >> 8;
                tok_add(&L, T_OP, space ? TF_SPACE : 0, 0, r & 0xff, st, L.i);
                space = 0;
                continue;
            }
        }
        lerr(&L, 4);
    }
    if (p->ntoks > L.ctok0 && p->toks[p->ntoks - 1].type == T_COMMA) p->ntoks--;
    end_clause(&L);
    p->nlines = L.line;

    for (i = 0; i < p->ncl; ) i = st_stmt(&L, i);

    rx_free(rx, L.t0);
    rx_free(rx, L.t1);
    rx_free(rx, L.tl);
    return p;
}

void rx_prog_free(Rx *rx, Prog *p)
{
    if (!p) return;
    rx_free(rx, p->src);
    rx_free(rx, p->pool);
    rx_free(rx, p->toks);
    rx_free(rx, p->cl);
    rx_free(rx, p->labels);
    rx_free(rx, p);
}
