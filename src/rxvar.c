/*
 * STREX - rxvar.c: symbol tables, stems and compound symbols.
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * Each PROCEDURE level owns a hash table.  An exposed variable is an
 * entry whose 'alias' points at the caller's table, so reads and writes
 * pass straight through.  A stem default ("A. = 0") is stored under the
 * stem name itself; a compound with val == NULL marks an explicit DROP
 * that hides the stem default.
 */
#include <string.h>
#include "rexx.h"

static unsigned long hashname(const char *s, long n)
{
    unsigned long h = 5381;
    while (n--) h = h * 33 + (unsigned char)*s++;
    return h;
}

VarTab *vt_new(Rx *rx, long nb)
{
    VarTab *t = (VarTab *)rx_alloc(rx, sizeof(VarTab));
    t->nb = nb;
    t->count = 0;
    t->b = (Var **)rx_alloc(rx, nb * (long)sizeof(Var *));
    memset(t->b, 0, (size_t)nb * sizeof(Var *));
    return t;
}

void vt_free(Rx *rx, VarTab *t)
{
    long i;
    Var *v, *n;
    if (!t) return;
    for (i = 0; i < t->nb; i++)
        for (v = t->b[i]; v; v = n) { n = v->next; str_unref(rx, v->val); rx_free(rx, v); }
    rx_free(rx, t->b);
    rx_free(rx, t);
}

static void vt_grow(Rx *rx, VarTab *t)
{
    long nb = t->nb * 4, i;
    Var **b = (Var **)rx_alloc(rx, nb * (long)sizeof(Var *));
    Var *v, *n;
    memset(b, 0, (size_t)nb * sizeof(Var *));
    for (i = 0; i < t->nb; i++)
        for (v = t->b[i]; v; v = n) {
            n = v->next;
            v->next = b[v->hash % (unsigned long)nb];
            b[v->hash % (unsigned long)nb] = v;
        }
    rx_free(rx, t->b);
    t->b = b;
    t->nb = nb;
}

static Var *vfind(VarTab *t, const char *n, long len, unsigned long h)
{
    Var *v;
    for (v = t->b[h % (unsigned long)t->nb]; v; v = v->next)
        if (v->hash == h && v->nlen == len && memcmp(v->name, n, (size_t)len) == 0)
            return v;
    return 0;
}

static Var *vmake(Rx *rx, VarTab *t, const char *n, long len, unsigned long h)
{
    Var *v = (Var *)rx_alloc(rx, (long)offsetof(Var, name) + len + 1);
    v->alias = 0;
    v->val = 0;
    v->hash = h;
    v->nlen = len;
    memcpy(v->name, n, (size_t)len);
    v->name[len] = 0;
    v->next = t->b[h % (unsigned long)t->nb];
    t->b[h % (unsigned long)t->nb] = v;
    if (++t->count > t->nb * 3) vt_grow(rx, t);
    return v;
}

static void vremove(Rx *rx, VarTab *t, Var *x)
{
    Var **pp = &t->b[x->hash % (unsigned long)t->nb];
    while (*pp && *pp != x) pp = &(*pp)->next;
    if (*pp) {
        *pp = x->next;
        str_unref(rx, x->val);
        rx_free(rx, x);
        t->count--;
    }
}

/* length of the stem part ("ABC." -> 4) or 0 if not a stem/compound */
static long stemlen(const char *n, long len)
{
    long i;
    for (i = 0; i < len; i++) if (n[i] == '.') return i + 1;
    return 0;
}

Str *var_get(Rx *rx, VarTab *t, const char *n, long len)
{
    long sl = stemlen(n, len);
    Var *v, *sv = 0;
    if (sl && sl < len) {
        sv = vfind(t, n, sl, hashname(n, sl));
        if (sv && sv->alias) return var_get(rx, sv->alias, n, len);
    }
    v = vfind(t, n, len, hashname(n, len));
    if (v) {
        if (v->alias) return var_get(rx, v->alias, n, len);
        return v->val;
    }
    if (sv) return sv->val;
    return 0;
}

static void drop_compounds(Rx *rx, VarTab *t, const char *stem, long sl)
{
    long i;
    Var *v, *nx;
    for (i = 0; i < t->nb; i++)
        for (v = t->b[i]; v; v = nx) {
            nx = v->next;
            if (v->nlen > sl && !v->alias && memcmp(v->name, stem, (size_t)sl) == 0)
                vremove(rx, t, v);
        }
}

void var_set(Rx *rx, VarTab *t, const char *n, long len, Str *val)
{
    long sl = stemlen(n, len);
    unsigned long h;
    Var *v;
    if (sl && sl < len) {
        Var *sv = vfind(t, n, sl, hashname(n, sl));
        if (sv && sv->alias) { var_set(rx, sv->alias, n, len, val); return; }
    }
    h = hashname(n, len);
    v = vfind(t, n, len, h);
    if (v && v->alias) { var_set(rx, v->alias, n, len, val); return; }
    if (sl == len) drop_compounds(rx, t, n, sl);    /* stem assignment */
    if (!v) v = vmake(rx, t, n, len, h);
    str_ref(val);
    str_unref(rx, v->val);
    v->val = val;
}

void var_drop(Rx *rx, VarTab *t, const char *n, long len)
{
    long sl = stemlen(n, len);
    unsigned long h = hashname(n, len);
    Var *v, *sv = 0;
    if (sl && sl < len) {
        sv = vfind(t, n, sl, hashname(n, sl));
        if (sv && sv->alias) { var_drop(rx, sv->alias, n, len); return; }
    }
    v = vfind(t, n, len, h);
    if (v && v->alias) { var_drop(rx, v->alias, n, len); return; }
    if (sl == len) {                     /* drop whole stem */
        drop_compounds(rx, t, n, sl);
        if (v) { str_unref(rx, v->val); v->val = 0; }
        return;
    }
    if (sl && sv && sv->val) {           /* hide the stem default */
        if (!v) v = vmake(rx, t, n, len, h);
        str_unref(rx, v->val);
        v->val = 0;
        return;
    }
    if (v) vremove(rx, t, v);
}

void var_expose(Rx *rx, VarTab *nt, VarTab *old, const char *n, long len)
{
    unsigned long h = hashname(n, len);
    Var *v = vfind(nt, n, len, h);
    if (!v) v = vmake(rx, nt, n, len, h);
    str_unref(rx, v->val);
    v->val = 0;
    v->alias = old;
}

int rx_issymbol(const char *s, long len)
{
    long i;
    if (len <= 0) return 0;
    for (i = 0; i < len; i++) {
        int c = (unsigned char)s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '.' || c == '!' || c == '?' || c == '$' || c == '_' || c == '@' || c == '#'))
            return 0;
    }
    return 1;
}

/* Build the derived name of a compound symbol: each tail part that is
 * a simple symbol is replaced by its value.  n must be uppercase. */
Str *var_derive(Rx *rx, const char *n, long len)
{
    long sl = stemlen(n, len), i, st, cap, o;
    Str *r;
    if (!sl || sl == len) return str_new(rx, n, len);
    cap = len + 64;
    r = str_alloc(rx, cap);
    memcpy(r->d, n, (size_t)sl);
    o = sl;
    i = sl;
    while (i <= len) {
        const char *part;
        long plen;
        Str *val = 0;
        st = i;
        while (i < len && n[i] != '.') i++;
        part = n + st;
        plen = i - st;
        if (plen && !(part[0] >= '0' && part[0] <= '9')) {
            val = var_get(rx, rx->fr->vars, part, plen);
            if (val) { part = val->d; plen = val->len; }
        }
        if (o + plen + 1 > cap) {
            Str *nr;
            cap = (o + plen + 1) * 2;
            nr = str_alloc(rx, cap);
            memcpy(nr->d, r->d, (size_t)o);
            str_unref(rx, r);
            r = nr;
        }
        memcpy(r->d + o, part, (size_t)plen);
        o += plen;
        if (i < len) r->d[o++] = '.';
        i++;
    }
    r->len = o;
    r->d[o] = 0;
    return r;
}

/* Look up a variable by (uppercase) symbol name, deriving compounds. */
Str *rx_lookup(Rx *rx, const char *n, long len, int *found)
{
    long sl = stemlen(n, len);
    Str *v;
    if (sl && sl < len) {
        Str *dn = var_derive(rx, n, len);
        v = var_get(rx, rx->fr->vars, dn->d, dn->len);
        str_unref(rx, dn);
    } else v = var_get(rx, rx->fr->vars, n, len);
    *found = v != 0;
    return v;
}

void rx_setvar(Rx *rx, const char *n, Str *v)
{
    var_set(rx, rx->fr->vars, n, (long)strlen(n), v);
}

void rx_dropvar(Rx *rx, const char *n)
{
    var_drop(rx, rx->fr->vars, n, (long)strlen(n));
}
