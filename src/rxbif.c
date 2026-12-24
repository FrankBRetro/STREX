/*
 * STREX - rxbif.c: the built-in function library.
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * Covers every built-in listed in the ARexx 1.x manual (chapter 6), plus
 * a few standard REXX ones that ARexx scripts commonly use (D2X, X2D,
 * DATE, FORMAT, TRUNC, WORDPOS, FIND, QUEUED, SOURCELINE, DIGITS, FUZZ,
 * FORM).  The memory-poking functions (IMPORT, EXPORT, STORAGE,
 * GETSPACE, FREESPACE) only work where pointers are 32 bits, i.e. on the
 * Atari itself.
 */
#include <stdlib.h>
#include <string.h>
#include "rexx.h"
#include "rexxst.h"

#define A(i) (argc > (i) ? argv[i] : (Str *)0)

static void nargs(Rx *rx, int argc, int lo, int hi)
{
    if (argc < lo || argc > hi) rx_error(rx, 17);
}

static Str *req(Rx *rx, int argc, Str **argv, int i)
{
    if (i >= argc || !argv[i]) rx_error(rx, 17);
    return argv[i];
}

static long whole(Rx *rx, Str *s) { return rx_whole(rx, s, 18); }

static long nonneg(Rx *rx, Str *s)
{
    long v = whole(rx, s);
    if (v < 0) rx_error(rx, 18);
    return v;
}

static long positive(Rx *rx, Str *s)
{
    long v = whole(rx, s);
    if (v < 1) rx_error(rx, 18);
    return v;
}

static char pad(Rx *rx, Str *s)
{
    if (!s) return ' ';
    if (s->len != 1) rx_error(rx, 18);
    return s->d[0];
}

static int opt(Rx *rx, Str *s, int def)
{
    int c;
    if (!s) return def;
    if (!s->len) rx_error(rx, 18);
    c = (unsigned char)s->d[0];
    if (c >= 'a' && c <= 'z') c -= 32;
    return c;
}

static Str *S(Rx *rx, const char *s, long n) { return str_new(rx, s, n); }
static Str *B(Rx *rx, int v) { return str_new(rx, v ? "1" : "0", 1); }

static int isblank_(int c) { return c == ' ' || c == '\t'; }

/* locate word n (1-based); returns start or -1, sets *wend */
static long word_at(Str *s, long n, long *wend)
{
    long i = 0, k = 0;
    while (i < s->len) {
        while (i < s->len && isblank_((unsigned char)s->d[i])) i++;
        if (i >= s->len) break;
        if (++k == n) {
            long st = i;
            while (i < s->len && !isblank_((unsigned char)s->d[i])) i++;
            *wend = i;
            return st;
        }
        while (i < s->len && !isblank_((unsigned char)s->d[i])) i++;
    }
    return -1;
}

static long nwords(Str *s)
{
    long i = 0, k = 0;
    while (i < s->len) {
        while (i < s->len && isblank_((unsigned char)s->d[i])) i++;
        if (i >= s->len) break;
        k++;
        while (i < s->len && !isblank_((unsigned char)s->d[i])) i++;
    }
    return k;
}

static long find_str(const char *h, long hl, const char *n, long nl, long from)
{
    long i;
    if (nl == 0) return -1;
    for (i = from; i + nl <= hl; i++)
        if (memcmp(h + i, n, (size_t)nl) == 0) return i;
    return -1;
}

/* ---------------- string functions ---------------- */

static Str *f_abbrev(Rx *rx, int argc, Str **argv)
{
    Str *a, *b;
    long l;
    nargs(rx, argc, 2, 3);
    a = req(rx, argc, argv, 0); b = req(rx, argc, argv, 1);
    l = A(2) ? nonneg(rx, A(2)) : b->len;
    return B(rx, b->len >= l && b->len <= a->len && memcmp(a->d, b->d, (size_t)b->len) == 0);
}

static Str *f_center(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long len, left, i, cut;
    char p;
    nargs(rx, argc, 2, 3);
    s = req(rx, argc, argv, 0);
    len = nonneg(rx, req(rx, argc, argv, 1));
    p = pad(rx, A(2));
    r = str_alloc(rx, len);
    if (s->len <= len) {
        left = (len - s->len) / 2;
        for (i = 0; i < len; i++) r->d[i] = p;
        memcpy(r->d + left, s->d, (size_t)s->len);
    } else {
        cut = (s->len - len) / 2;
        memcpy(r->d, s->d + cut, (size_t)len);
    }
    return r;
}

static Str *f_compare(Rx *rx, int argc, Str **argv)
{
    Str *a, *b;
    long n, i;
    char p;
    nargs(rx, argc, 2, 3);
    a = req(rx, argc, argv, 0); b = req(rx, argc, argv, 1);
    p = pad(rx, A(2));
    n = a->len > b->len ? a->len : b->len;
    for (i = 0; i < n; i++) {
        char ca = i < a->len ? a->d[i] : p, cb = i < b->len ? b->d[i] : p;
        if (ca != cb) return str_long(rx, i + 1);
    }
    return str_long(rx, 0);
}

static Str *f_compress(Rx *rx, int argc, Str **argv)
{
    Str *s, *l, *r;
    long i, o = 0;
    nargs(rx, argc, 1, 2);
    s = req(rx, argc, argv, 0);
    l = A(1);
    r = str_alloc(rx, s->len);
    for (i = 0; i < s->len; i++) {
        char c = s->d[i];
        int del = l ? memchr(l->d, c, (size_t)l->len) != 0 : isblank_((unsigned char)c);
        if (!del) r->d[o++] = c;
    }
    r->len = o; r->d[o] = 0;
    return r;
}

static Str *f_copies(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long n, i;
    nargs(rx, argc, 2, 2);
    s = req(rx, argc, argv, 0);
    n = nonneg(rx, req(rx, argc, argv, 1));
    if (s->len && n > 65535L / s->len + 1 && s->len * n > 16L * 1024 * 1024) rx_error(rx, 3);
    r = str_alloc(rx, s->len * n);
    for (i = 0; i < n; i++) memcpy(r->d + i * s->len, s->d, (size_t)s->len);
    return r;
}

static Str *f_delstr(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long n, l;
    nargs(rx, argc, 2, 3);
    s = req(rx, argc, argv, 0);
    n = positive(rx, req(rx, argc, argv, 1));
    if (n > s->len) return str_ref(s);
    l = A(2) ? nonneg(rx, A(2)) : s->len - n + 1;
    if (n - 1 + l > s->len) l = s->len - n + 1;
    r = str_alloc(rx, s->len - l);
    memcpy(r->d, s->d, (size_t)(n - 1));
    memcpy(r->d + n - 1, s->d + n - 1 + l, (size_t)(s->len - (n - 1) - l));
    return r;
}

static Str *f_delword(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long n, l, st, we, endpos, k;
    nargs(rx, argc, 2, 3);
    s = req(rx, argc, argv, 0);
    n = positive(rx, req(rx, argc, argv, 1));
    l = A(2) ? nonneg(rx, A(2)) : -1;
    st = word_at(s, n, &we);
    if (st < 0 || l == 0) return str_ref(s);
    if (l < 0) endpos = s->len;
    else {
        k = word_at(s, n + l, &we);
        endpos = k < 0 ? s->len : k;
    }
    r = str_alloc(rx, s->len - (endpos - st));
    memcpy(r->d, s->d, (size_t)st);
    memcpy(r->d + st, s->d + endpos, (size_t)(s->len - endpos));
    return r;
}

static Str *f_index(Rx *rx, int argc, Str **argv)
{
    Str *s, *p;
    long st, f;
    nargs(rx, argc, 2, 3);
    s = req(rx, argc, argv, 0); p = req(rx, argc, argv, 1);
    st = A(2) ? positive(rx, A(2)) : 1;
    f = find_str(s->d, s->len, p->d, p->len, st - 1);
    return str_long(rx, f + 1);
}

static Str *f_pos(Rx *rx, int argc, Str **argv)
{
    Str *p, *s;
    long st, f;
    nargs(rx, argc, 2, 3);
    p = req(rx, argc, argv, 0); s = req(rx, argc, argv, 1);
    st = A(2) ? positive(rx, A(2)) : 1;
    f = find_str(s->d, s->len, p->d, p->len, st - 1);
    return str_long(rx, f + 1);
}

static Str *f_lastpos(Rx *rx, int argc, Str **argv)
{
    Str *p, *s;
    long st, i;
    nargs(rx, argc, 2, 3);
    p = req(rx, argc, argv, 0); s = req(rx, argc, argv, 1);
    st = A(2) ? positive(rx, A(2)) : s->len;
    if (p->len == 0) return str_long(rx, 0);
    if (st > s->len) st = s->len;
    for (i = st - p->len; i >= 0; i--)
        if (memcmp(s->d + i, p->d, (size_t)p->len) == 0) return str_long(rx, i + 1);
    return str_long(rx, 0);
}

static Str *insert_overlay(Rx *rx, int argc, Str **argv, int ov)
{
    Str *nw, *old, *r;
    long n, l, i, total;
    char p;
    nargs(rx, argc, 2, 5);
    nw = req(rx, argc, argv, 0); old = req(rx, argc, argv, 1);
    n = A(2) ? (ov ? positive(rx, A(2)) : nonneg(rx, A(2))) : (ov ? 1 : 0);
    l = A(3) ? nonneg(rx, A(3)) : nw->len;
    p = pad(rx, A(4));
    if (ov) {
        long base = n - 1;
        total = base + l > old->len ? base + l : old->len;
        r = str_alloc(rx, total);
        for (i = 0; i < total; i++) r->d[i] = i < old->len ? old->d[i] : p;
        for (i = 0; i < l; i++) r->d[base + i] = i < nw->len ? nw->d[i] : p;
    } else {
        long pre = n > old->len ? n : old->len;
        total = pre + l;
        r = str_alloc(rx, total);
        for (i = 0; i < n; i++) r->d[i] = i < old->len ? old->d[i] : p;
        for (i = 0; i < l; i++) r->d[n + i] = i < nw->len ? nw->d[i] : p;
        for (i = n; i < old->len; i++) r->d[l + i] = old->d[i];
        r->len = n + l + (old->len > n ? old->len - n : 0);
        r->d[r->len] = 0;
    }
    return r;
}

static Str *f_insert(Rx *rx, int argc, Str **argv) { return insert_overlay(rx, argc, argv, 0); }
static Str *f_overlay(Rx *rx, int argc, Str **argv) { return insert_overlay(rx, argc, argv, 1); }

static Str *f_left(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long l, i;
    char p;
    nargs(rx, argc, 2, 3);
    s = req(rx, argc, argv, 0);
    l = nonneg(rx, req(rx, argc, argv, 1));
    p = pad(rx, A(2));
    r = str_alloc(rx, l);
    for (i = 0; i < l; i++) r->d[i] = i < s->len ? s->d[i] : p;
    return r;
}

static Str *f_right(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long l, i, off;
    char p;
    nargs(rx, argc, 2, 3);
    s = req(rx, argc, argv, 0);
    l = nonneg(rx, req(rx, argc, argv, 1));
    p = pad(rx, A(2));
    r = str_alloc(rx, l);
    off = s->len - l;
    for (i = 0; i < l; i++) r->d[i] = (off + i >= 0) ? s->d[off + i] : p;
    return r;
}

static Str *f_length(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 1, 1);
    return str_long(rx, req(rx, argc, argv, 0)->len);
}

static Str *f_reverse(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long i;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    r = str_alloc(rx, s->len);
    for (i = 0; i < s->len; i++) r->d[i] = s->d[s->len - 1 - i];
    return r;
}

static Str *f_space(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long n, nw, i, o = 0, st, we, k;
    char p;
    nargs(rx, argc, 1, 3);
    s = req(rx, argc, argv, 0);
    n = A(1) ? nonneg(rx, A(1)) : 1;
    p = pad(rx, A(2));
    nw = nwords(s);
    r = str_alloc(rx, s->len + nw * n);
    for (k = 1; k <= nw; k++) {
        st = word_at(s, k, &we);
        if (k > 1) for (i = 0; i < n; i++) r->d[o++] = p;
        memcpy(r->d + o, s->d + st, (size_t)(we - st));
        o += we - st;
    }
    r->len = o; r->d[o] = 0;
    return r;
}

static Str *f_strip(Rx *rx, int argc, Str **argv)
{
    Str *s;
    int o;
    char c;
    long a = 0, b;
    nargs(rx, argc, 1, 3);
    s = req(rx, argc, argv, 0);
    o = opt(rx, A(1), 'B');
    c = A(2) ? pad(rx, A(2)) : ' ';
    if (o != 'B' && o != 'L' && o != 'T') rx_error(rx, 18);
    b = s->len;
    if (o != 'T') while (a < b && s->d[a] == c) a++;
    if (o != 'L') while (b > a && s->d[b - 1] == c) b--;
    return S(rx, s->d + a, b - a);
}

static Str *f_substr(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long n, l, i;
    char p;
    nargs(rx, argc, 2, 4);
    s = req(rx, argc, argv, 0);
    n = positive(rx, req(rx, argc, argv, 1));
    l = A(2) ? nonneg(rx, A(2)) : (s->len >= n ? s->len - n + 1 : 0);
    p = pad(rx, A(3));
    r = str_alloc(rx, l);
    for (i = 0; i < l; i++) r->d[i] = (n - 1 + i < s->len) ? s->d[n - 1 + i] : p;
    return r;
}

static Str *f_subword(Rx *rx, int argc, Str **argv)
{
    Str *s;
    long n, l, st, we, k, endpos;
    nargs(rx, argc, 2, 3);
    s = req(rx, argc, argv, 0);
    n = positive(rx, req(rx, argc, argv, 1));
    l = A(2) ? nonneg(rx, A(2)) : -1;
    st = word_at(s, n, &we);
    if (st < 0 || l == 0) return S(rx, "", 0);
    if (l < 0) {
        endpos = s->len;
        while (endpos > st && isblank_((unsigned char)s->d[endpos - 1])) endpos--;
    } else {
        endpos = we;
        for (k = n + 1; k < n + l; k++) {
            long w2, s2 = word_at(s, k, &w2);
            if (s2 < 0) break;
            endpos = w2;
        }
    }
    return S(rx, s->d + st, endpos - st);
}

static Str *f_translate(Rx *rx, int argc, Str **argv)
{
    Str *s, *out, *in, *r;
    long i, k;
    char p;
    nargs(rx, argc, 1, 4);
    s = req(rx, argc, argv, 0);
    out = A(1); in = A(2);
    if (!out && !in && argc < 4) return str_upper(rx, s);
    p = pad(rx, A(3));
    r = str_new(rx, s->d, s->len);
    for (i = 0; i < r->len; i++) {
        unsigned char c = (unsigned char)r->d[i];
        if (in) {
            const char *f = (const char *)memchr(in->d, c, (size_t)in->len);
            if (!f) continue;
            k = (long)(f - in->d);
        } else k = c;
        if (out && k < out->len) r->d[i] = out->d[k];
        else r->d[i] = p;
    }
    return r;
}

static Str *f_trim(Rx *rx, int argc, Str **argv)
{
    Str *s;
    long b;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    b = s->len;
    while (b && isblank_((unsigned char)s->d[b - 1])) b--;
    return S(rx, s->d, b);
}

static Str *f_upper(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 1, 1);
    return str_upper(rx, req(rx, argc, argv, 0));
}

static Str *f_verify(Rx *rx, int argc, Str **argv)
{
    Str *s, *l;
    int o;
    long st, i;
    nargs(rx, argc, 2, 4);
    s = req(rx, argc, argv, 0); l = req(rx, argc, argv, 1);
    o = opt(rx, A(2), 'N');
    if (o != 'N' && o != 'M') rx_error(rx, 18);
    st = A(3) ? positive(rx, A(3)) : 1;
    for (i = st - 1; i < s->len; i++) {
        int in = memchr(l->d, s->d[i], (size_t)l->len) != 0;
        if ((o == 'M') == in) return str_long(rx, i + 1);
    }
    return str_long(rx, 0);
}

static Str *f_word(Rx *rx, int argc, Str **argv)
{
    Str *s;
    long st, we;
    nargs(rx, argc, 2, 2);
    s = req(rx, argc, argv, 0);
    st = word_at(s, positive(rx, req(rx, argc, argv, 1)), &we);
    if (st < 0) return S(rx, "", 0);
    return S(rx, s->d + st, we - st);
}

static Str *f_wordindex(Rx *rx, int argc, Str **argv)
{
    Str *s;
    long st, we;
    nargs(rx, argc, 2, 2);
    s = req(rx, argc, argv, 0);
    st = word_at(s, positive(rx, req(rx, argc, argv, 1)), &we);
    return str_long(rx, st + 1);
}

static Str *f_wordlength(Rx *rx, int argc, Str **argv)
{
    Str *s;
    long st, we;
    nargs(rx, argc, 2, 2);
    s = req(rx, argc, argv, 0);
    st = word_at(s, positive(rx, req(rx, argc, argv, 1)), &we);
    return str_long(rx, st < 0 ? 0 : we - st);
}

static Str *f_words(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 1, 1);
    return str_long(rx, nwords(req(rx, argc, argv, 0)));
}

static long phrase_pos(Str *phr, Str *s, long start)
{
    long np = nwords(phr), ns = nwords(s), k, j;
    if (np == 0) return 0;
    for (k = start; k + np - 1 <= ns; k++) {
        for (j = 0; j < np; j++) {
            long a1, b1, a2, b2;
            a1 = word_at(phr, j + 1, &b1);
            a2 = word_at(s, k + j, &b2);
            if (b1 - a1 != b2 - a2 || memcmp(phr->d + a1, s->d + a2, (size_t)(b1 - a1))) break;
        }
        if (j == np) return k;
    }
    return 0;
}

static Str *f_find(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 2, 2);
    return str_long(rx, phrase_pos(req(rx, argc, argv, 1), req(rx, argc, argv, 0), 1));
}

static Str *f_wordpos(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 2, 3);
    return str_long(rx, phrase_pos(req(rx, argc, argv, 0), req(rx, argc, argv, 1),
                                   A(2) ? positive(rx, A(2)) : 1));
}

static Str *f_xrange(Rx *rx, int argc, Str **argv)
{
    int a = 0, b = 255, i, n;
    Str *r;
    nargs(rx, argc, 0, 2);
    if (A(0)) { if (!A(0)->len) rx_error(rx, 18); a = (unsigned char)A(0)->d[0]; }
    if (A(1)) { if (!A(1)->len) rx_error(rx, 18); b = (unsigned char)A(1)->d[0]; }
    n = b >= a ? b - a + 1 : 256 - a + b + 1;
    r = str_alloc(rx, n);
    for (i = 0; i < n; i++) r->d[i] = (char)((a + i) & 255);
    return r;
}

static Str *f_hash(Rx *rx, int argc, Str **argv)
{
    Str *s;
    long i, h = 0;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    for (i = 0; i < s->len; i++) h += (unsigned char)s->d[i];
    return str_long(rx, h & 255);
}

/* ---------------- conversions ---------------- */

static Str *f_b2c(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long on;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    r = str_alloc(rx, s->len + 8);
    if (!rx_x2c(s->d, s->len, r->d, &on, 1)) rx_error(rx, 18);
    r->len = on; r->d[on] = 0;
    return r;
}

static Str *f_x2c(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long on;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    r = str_alloc(rx, s->len + 2);
    if (!rx_x2c(s->d, s->len, r->d, &on, 0)) rx_error(rx, 18);
    r->len = on; r->d[on] = 0;
    return r;
}

static Str *f_c2b(Rx *rx, int argc, Str **argv)
{
    Str *s, *r;
    long i;
    int b;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    r = str_alloc(rx, s->len * 8);
    for (i = 0; i < s->len; i++)
        for (b = 0; b < 8; b++)
            r->d[i * 8 + b] = (char)('0' + (((unsigned char)s->d[i] >> (7 - b)) & 1));
    return r;
}

static Str *f_c2x(Rx *rx, int argc, Str **argv)
{
    static const char hx[] = "0123456789ABCDEF";
    Str *s, *r;
    long i;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    r = str_alloc(rx, s->len * 2);
    for (i = 0; i < s->len; i++) {
        r->d[i * 2] = hx[((unsigned char)s->d[i]) >> 4];
        r->d[i * 2 + 1] = hx[((unsigned char)s->d[i]) & 15];
    }
    return r;
}

/* bytes (big endian) to decimal, optionally signed with n bytes */
static Str *bytes2dec(Rx *rx, const unsigned char *b, long n, int sign)
{
    Str *acc = S(rx, "0", 1), *k256 = S(rx, "256", 3);
    long i;
    for (i = 0; i < n; i++) {
        Str *t = rx_arith(rx, OP_MUL, acc, k256);
        Str *bv = str_long(rx, b[i]);
        str_unref(rx, acc);
        acc = rx_arith(rx, OP_ADD, t, bv);
        str_unref(rx, t);
        str_unref(rx, bv);
    }
    if (sign && n && (b[0] & 0x80)) {
        Str *full = S(rx, "1", 1), *t;
        for (i = 0; i < n; i++) {
            t = rx_arith(rx, OP_MUL, full, k256);
            str_unref(rx, full);
            full = t;
        }
        t = rx_arith(rx, OP_SUB, acc, full);
        str_unref(rx, acc);
        str_unref(rx, full);
        acc = t;
    }
    str_unref(rx, k256);
    return acc;
}

static Str *f_c2d(Rx *rx, int argc, Str **argv)
{
    Str *s;
    long n;
    nargs(rx, argc, 1, 2);
    s = req(rx, argc, argv, 0);
    if (!A(1)) return bytes2dec(rx, (const unsigned char *)s->d, s->len, 0);
    n = nonneg(rx, A(1));
    if (n == 0) return S(rx, "0", 1);
    if (n <= s->len) return bytes2dec(rx, (const unsigned char *)s->d + s->len - n, n, 1);
    {
        Str *t = str_alloc(rx, n), *r;
        memset(t->d, 0, (size_t)(n - s->len));
        memcpy(t->d + n - s->len, s->d, (size_t)s->len);
        r = bytes2dec(rx, (const unsigned char *)t->d, n, 1);
        str_unref(rx, t);
        return r;
    }
}

static Str *d2bytes(Rx *rx, Str *num, long len)
{
    long v = whole(rx, num), n, i;
    unsigned long u = (unsigned long)v;
    unsigned char tmp[4];
    Str *r;
    for (i = 0; i < 4; i++) tmp[3 - i] = (unsigned char)(u >> (8 * i));
    if (len < 0) {
        if (v < 0) rx_error(rx, 18);
        n = 4;
        while (n > 1 && tmp[4 - n] == 0) n--;
        if (v == 0) n = 1;
        return S(rx, (char *)tmp + 4 - n, n);
    }
    r = str_alloc(rx, len);
    for (i = 0; i < len; i++) {
        long src = 4 - len + i;
        r->d[i] = (char)(src >= 0 ? tmp[src] : (v < 0 ? 0xff : 0));
    }
    return r;
}

static Str *f_d2c(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 1, 2);
    return d2bytes(rx, req(rx, argc, argv, 0), A(1) ? nonneg(rx, A(1)) : -1);
}

static Str *f_d2x(Rx *rx, int argc, Str **argv)
{
    Str *b, *r, *c2x[1];
    long len;
    nargs(rx, argc, 1, 2);
    len = A(1) ? nonneg(rx, A(1)) : -1;
    b = d2bytes(rx, req(rx, argc, argv, 0), len < 0 ? -1 : (len + 1) / 2);
    c2x[0] = b;
    r = f_c2x(rx, 1, c2x);
    str_unref(rx, b);
    if (len >= 0 && r->len > len) {
        Str *t = S(rx, r->d + r->len - len, len);
        str_unref(rx, r);
        r = t;
    } else if (len < 0 && r->len > 1 && r->d[0] == '0') {
        Str *t = S(rx, r->d + 1, r->len - 1);
        str_unref(rx, r);
        r = t;
    }
    return r;
}

static Str *f_x2d(Rx *rx, int argc, Str **argv)
{
    Str *s, *b, *r;
    long on, n;
    nargs(rx, argc, 1, 2);
    s = req(rx, argc, argv, 0);
    b = str_alloc(rx, s->len + 2);
    if (!rx_x2c(s->d, s->len, b->d, &on, 0)) rx_error(rx, 18);
    b->len = on;
    if (!A(1)) r = bytes2dec(rx, (unsigned char *)b->d, on, 0);
    else {
        n = nonneg(rx, A(1));
        if (n == 0) r = S(rx, "0", 1);
        else {
            /* sign bit is the top bit of the n-th hex digit from the right */
            Str *hx = S(rx, s->d, s->len), *t;
            long i, o = 0;
            char *digs = (char *)rx_alloc(rx, s->len + n + 2);
            for (i = 0; i < hx->len; i++) if (!isblank_((unsigned char)hx->d[i])) digs[o++] = hx->d[i];
            if (o > n) { memmove(digs, digs + o - n, (size_t)n); o = n; }
            while (o < n) { memmove(digs + 1, digs, (size_t)o); digs[0] = '0'; o++; }
            t = S(rx, digs, o);
            rx_free(rx, digs);
            str_unref(rx, hx);
            {
                long on2;
                Str *bb = str_alloc(rx, t->len + 2);
                int top = 0;
                char c0 = t->d[0];
                rx_x2c(t->d, t->len, bb->d, &on2, 0);
                bb->len = on2;
                if (c0 >= '0' && c0 <= '9') top = c0 - '0';
                else top = ((c0 | 0x20) - 'a') + 10;
                r = bytes2dec(rx, (unsigned char *)bb->d, on2, 0);
                if (top & 8) {
                    Str *full = S(rx, "1", 1), *k16 = S(rx, "16", 2), *tt;
                    for (i = 0; i < n; i++) { tt = rx_arith(rx, OP_MUL, full, k16); str_unref(rx, full); full = tt; }
                    tt = rx_arith(rx, OP_SUB, r, full);
                    str_unref(rx, r); str_unref(rx, full); str_unref(rx, k16);
                    r = tt;
                }
                str_unref(rx, bb);
            }
            str_unref(rx, t);
        }
    }
    str_unref(rx, b);
    return r;
}

/* ---------------- bit functions ---------------- */

static Str *bitop(Rx *rx, int argc, Str **argv, int op)
{
    Str *a, *b, *r, *lg;
    long n, i;
    int havepad;
    char p;
    nargs(rx, argc, 1, 3);
    a = req(rx, argc, argv, 0);
    b = A(1) ? A(1) : S(rx, "", 0);
    havepad = A(2) != 0;
    p = havepad ? pad(rx, A(2)) : 0;
    n = a->len > b->len ? a->len : b->len;
    lg = a->len >= b->len ? a : b;
    r = str_alloc(rx, n);
    for (i = 0; i < n; i++) {
        unsigned char x, y;
        if (i >= a->len || i >= b->len) {
            if (!havepad) { r->d[i] = lg->d[i]; continue; }
            x = i < a->len ? (unsigned char)a->d[i] : (unsigned char)p;
            y = i < b->len ? (unsigned char)b->d[i] : (unsigned char)p;
        } else { x = (unsigned char)a->d[i]; y = (unsigned char)b->d[i]; }
        r->d[i] = (char)(op == 0 ? (x & y) : op == 1 ? (x | y) : (x ^ y));
    }
    if (!A(1)) str_unref(rx, b);
    return r;
}

static Str *f_bitand(Rx *rx, int argc, Str **argv) { return bitop(rx, argc, argv, 0); }
static Str *f_bitor(Rx *rx, int argc, Str **argv) { return bitop(rx, argc, argv, 1); }
static Str *f_bitxor(Rx *rx, int argc, Str **argv) { return bitop(rx, argc, argv, 2); }

static Str *bitone(Rx *rx, int argc, Str **argv, int op)
{
    Str *s, *r;
    long bit, byte;
    int mask;
    nargs(rx, argc, 2, 2);
    s = req(rx, argc, argv, 0);
    bit = nonneg(rx, req(rx, argc, argv, 1));
    byte = s->len - 1 - bit / 8;
    if (byte < 0) rx_error(rx, 18);
    mask = 1 << (bit % 8);
    if (op == 3) return B(rx, ((unsigned char)s->d[byte] & mask) != 0);
    r = str_new(rx, s->d, s->len);
    if (op == 0) r->d[byte] ^= (char)mask;
    else if (op == 1) r->d[byte] &= (char)~mask;
    else r->d[byte] |= (char)mask;
    return r;
}

static Str *f_bitchg(Rx *rx, int argc, Str **argv) { return bitone(rx, argc, argv, 0); }
static Str *f_bitclr(Rx *rx, int argc, Str **argv) { return bitone(rx, argc, argv, 1); }
static Str *f_bitset(Rx *rx, int argc, Str **argv) { return bitone(rx, argc, argv, 2); }
static Str *f_bittst(Rx *rx, int argc, Str **argv) { return bitone(rx, argc, argv, 3); }

static Str *f_bitcomp(Rx *rx, int argc, Str **argv)
{
    Str *a, *b;
    long n, i;
    char p;
    int k;
    nargs(rx, argc, 2, 3);
    a = req(rx, argc, argv, 0); b = req(rx, argc, argv, 1);
    p = A(2) ? pad(rx, A(2)) : 0;
    n = a->len > b->len ? a->len : b->len;
    for (i = 0; i < n; i++) {
        long ia = a->len - 1 - i, ib = b->len - 1 - i;
        unsigned char x = ia >= 0 ? (unsigned char)a->d[ia] : (unsigned char)p;
        unsigned char y = ib >= 0 ? (unsigned char)b->d[ib] : (unsigned char)p;
        if (x != y)
            for (k = 0; k < 8; k++)
                if (((x ^ y) >> k) & 1) return str_long(rx, i * 8 + k);
    }
    return str_long(rx, -1);
}

/* ---------------- numeric ---------------- */

static Str *f_abs(Rx *rx, int argc, Str **argv)
{
    Str *v;
    nargs(rx, argc, 1, 1);
    if (!rx_isnum(rx, req(rx, argc, argv, 0))) rx_error(rx, 18);
    v = rx_normnum(rx, argv[0]);
    if (v->len && v->d[0] == '-') { Str *t = S(rx, v->d + 1, v->len - 1); str_unref(rx, v); v = t; }
    return v;
}

static Str *f_sign(Rx *rx, int argc, Str **argv)
{
    Str *v;
    int r;
    nargs(rx, argc, 1, 1);
    if (!rx_isnum(rx, req(rx, argc, argv, 0))) rx_error(rx, 18);
    v = rx_normnum(rx, argv[0]);
    r = v->d[0] == '-' ? -1 : (v->len == 1 && v->d[0] == '0') ? 0 : 1;
    str_unref(rx, v);
    return str_long(rx, r);
}

static Str *minmax(Rx *rx, int argc, Str **argv, int mx)
{
    Str *best = 0;
    int i, c;
    if (argc < 1) rx_error(rx, 17);
    for (i = 0; i < argc; i++) {
        Str *a = req(rx, argc, argv, i);
        if (!rx_isnum(rx, a)) rx_error(rx, 18);
        if (!best) { best = a; continue; }
        rx_numcmp(rx, a, best, &c);
        if (mx ? c > 0 : c < 0) best = a;
    }
    return rx_normnum(rx, best);
}

static Str *f_max(Rx *rx, int argc, Str **argv) { return minmax(rx, argc, argv, 1); }
static Str *f_min(Rx *rx, int argc, Str **argv) { return minmax(rx, argc, argv, 0); }

static Str *f_format(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 1, 3);
    if (!rx_isnum(rx, req(rx, argc, argv, 0))) rx_error(rx, 18);
    return rx_format(rx, argv[0], A(1) ? nonneg(rx, A(1)) : -1, A(2) ? nonneg(rx, A(2)) : -1);
}

static Str *f_trunc(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 1, 2);
    if (!rx_isnum(rx, req(rx, argc, argv, 0))) rx_error(rx, 18);
    return rx_trunc(rx, argv[0], A(1) ? nonneg(rx, A(1)) : 0);
}

/* MAKEDIR(name): a new folder, as rexxsupport.library's; 1 made, 0 not */
static Str *f_makedir(Rx *rx, int argc, Str **argv)
{
    char path[256];
    long n;
    nargs(rx, argc, 1, 1);
    n = argv[0]->len < 255 ? argv[0]->len : 255;
    memcpy(path, argv[0]->d, (size_t)n);
    path[n] = 0;
    while (n > 1 && (path[n - 1] == '\\' || path[n - 1] == '/')) path[--n] = 0;
    return B(rx, plat_mkdir(path) == 0);
}

/* DELAY(ticks): wait, in 1/50 s as rexxsupport.library's DELAY; Control-C
 * (BREAK_C) or HALT ends the wait early */
static Str *f_delay(Rx *rx, int argc, Str **argv)
{
    long t;
    nargs(rx, argc, 1, 1);
    t = nonneg(rx, argv[0]) * 20L;              /* ms */
    while (t > 0 && !rx->ses->brk[0] && !rx->ses->halt) {
        long step = t > 100 ? 100 : t;
        plat_sleep(step);
        t -= step;
    }
    return str_long(rx, 0);
}

/* PROGRESS(done, total[, text]): how far the script has got, for RX.PRG's
 * progress bar (elsewhere nothing shows); returns the percentage */
static Str *f_progress(Rx *rx, int argc, Str **argv)
{
    long d, t, pc;
    Str *txt;
    nargs(rx, argc, 2, 3);
    d = nonneg(rx, req(rx, argc, argv, 0));
    t = nonneg(rx, req(rx, argc, argv, 1));
    if (d > t) d = t;
    pc = t <= 0 ? 0 : d > 20000000L ? d / (t / 100 + 1) : d * 100 / t;
    txt = A(2);
    if (rx->ses->progress)
        rx->ses->progress(rx->ses, d, t, txt ? txt->d : 0, txt ? txt->len : 0);
    return str_long(rx, pc);
}

/* RXWINDOW([mode]): RX.PRG's window: SHOW (the progress bar and the log),
 * BAR (the bar alone) or HIDE; returns the mode it was in, "" where there
 * is no window (RX.TTP) */
static Str *f_rxwindow(Rx *rx, int argc, Str **argv)
{
    char m[8];
    long i, n;
    const char *was;
    Str *a;
    nargs(rx, argc, 0, 1);
    a = A(0);
    m[0] = 0;
    if (a) {
        n = a->len < 7 ? a->len : 7;
        for (i = 0; i < n; i++) m[i] = (char)(a->d[i] >= 'a' && a->d[i] <= 'z' ? a->d[i] - 32 : a->d[i]);
        m[n] = 0;
        if (strcmp(m, "SHOW") && strcmp(m, "BAR") && strcmp(m, "HIDE")) rx_error(rx, 18);
    }
    was = rx->ses->window ? rx->ses->window(rx->ses, m[0] ? m : 0) : "";
    return str_new(rx, was, (long)strlen(was));
}

/* the mouse buttons a script names: NONE (or ""), LEFT, RIGHT, BOTH, or
 * the letters L and R; 1 left, 2 right */
static int buttons(Rx *rx, Str *a)
{
    char m[8];
    long i, n;
    int b = 0;
    if (!a || !a->len) return 0;
    if (a->len > 7) rx_error(rx, 18);
    memset(m, 0, sizeof m);
    n = a->len;
    for (i = 0; i < n && i < 7; i++) m[i] = (char)(a->d[i] >= 'a' && a->d[i] <= 'z' ? a->d[i] - 32 : a->d[i]);
    if (!strcmp(m, "NONE")) return 0;
    if (!strcmp(m, "LEFT")) return 1;
    if (!strcmp(m, "RIGHT")) return 2;
    if (!strcmp(m, "BOTH")) return 3;
    for (i = 0; i < n && i < 7; i++) {
        if (m[i] == 'L') b |= 1;
        else if (m[i] == 'R') b |= 2;
        else rx_error(rx, 18);
    }
    return b;
}

static Str *mouse_now(Rx *rx, int x, int y, int b)
{
    static const char *const names[4] = { "NONE", "LEFT", "RIGHT", "BOTH" };
    char t[48];
    long n;
    const char *w = names[b & 3];
    n = rx_ltoa(x < 0 ? 0 : x > 32767 ? 32767 : x, t);
    t[n++] = ' ';
    n += rx_ltoa(y < 0 ? 0 : y > 32767 ? 32767 : y, t + n);
    t[n++] = ' ';
    while (*w && n < 47) t[n++] = *w++;
    return str_new(rx, t, n);
}

/* MOUSE([x, y[, buttons]]): where the mouse pointer is and which buttons
 * are down, "x y NONE|LEFT|RIGHT|BOTH"; with x and y it moves there (the
 * buttons held as they were: a drag) and then sets the buttons, returning
 * how it was before.  The moves and clicks go in as the real mouse's, so
 * any program sees them.  "" where there is no mouse to drive (not the
 * Atari). */
static Str *f_mouse(Rx *rx, int argc, Str **argv)
{
    int x, y, b, nx = 0, ny = 0, nb = -1, move = 0;
    nargs(rx, argc, 0, 3);
    if (A(0) || A(1)) {
        nx = (int)nonneg(rx, req(rx, argc, argv, 0));
        ny = (int)nonneg(rx, req(rx, argc, argv, 1));
        if (A(2)) nb = buttons(rx, A(2));
        move = 1;
    } else if (A(2)) rx_error(rx, 17);
    if (!plat_mouse(&x, &y, &b)) return str_new(rx, "", 0);
    if (move) plat_mouse_set(nx, ny, nb < 0 ? b : nb);
    return mouse_now(rx, x, y, b);
}

/* MOUSECLICK(x, y[, button[, times]]): moves the pointer to x, y and
 * clicks there: button LEFT (the default) or RIGHT (a context menu),
 * times 2 for a double click.  1, or 0 where there is no mouse to drive. */
static Str *f_mouseclick(Rx *rx, int argc, Str **argv)
{
    int x, y, b, k, t;
    nargs(rx, argc, 2, 4);
    x = (int)nonneg(rx, req(rx, argc, argv, 0));
    y = (int)nonneg(rx, req(rx, argc, argv, 1));
    b = A(2) ? buttons(rx, A(2)) : 1;
    if (!b) rx_error(rx, 18);
    t = A(3) ? (int)positive(rx, A(3)) : 1;
    if (t > 3) rx_error(rx, 18);
    if (!plat_mouse_set(x, y, 0)) return str_long(rx, 0);
    plat_sleep(20);
    for (k = 0; k < t; k++) {
        plat_mouse_set(x, y, b);                /* press... */
        plat_sleep(40);
        plat_mouse_set(x, y, 0);                /* ...and let go */
        plat_sleep(40);
    }
    return str_long(rx, 1);
}

/* RXTIMING(): how the last command to a port went, "lookup reply" in ms:
 * the time spent asking REXXD where the port is (0 when it was known
 * already) and the time from sending the command to its reply, which is
 * STREX's messages and the program's own work together */
static Str *f_rxtiming(Rx *rx, int argc, Str **argv)
{
    long l, r, n;
    char t[32];
    (void)argv;
    nargs(rx, argc, 0, 0);
    rxs_timing(&l, &r);
    n = rx_ltoa(l, t);
    t[n++] = ' ';
    n += rx_ltoa(r, t + n);
    return str_new(rx, t, n);
}

static Str *f_digits(Rx *rx, int argc, Str **argv) { (void)argv; nargs(rx, argc, 0, 0); return str_long(rx, rx->fr->digits); }
static Str *f_fuzz(Rx *rx, int argc, Str **argv) { (void)argv; nargs(rx, argc, 0, 0); return str_long(rx, rx->fr->fuzz); }
static Str *f_form(Rx *rx, int argc, Str **argv)
{
    (void)argv;
    nargs(rx, argc, 0, 0);
    return str_cstr(rx, rx->fr->form ? "ENGINEERING" : "SCIENTIFIC");
}

static unsigned long rnd(Rx *rx)
{
    rx->seed = rx->seed * 1103515245UL + 12345UL;
    return (rx->seed >> 8) & 0xffffffUL;
}

static Str *f_random(Rx *rx, int argc, Str **argv)
{
    long lo, hi;
    nargs(rx, argc, 0, 3);
    lo = A(0) ? whole(rx, A(0)) : 0;
    hi = A(1) ? whole(rx, A(1)) : 999;
    if (A(2)) rx->seed = (unsigned long)whole(rx, A(2));
    if (hi < lo || hi - lo > 100000L) rx_error(rx, 18);
    return str_long(rx, lo + (long)(rnd(rx) % (unsigned long)(hi - lo + 1)));
}

static Str *f_randu(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 0, 1);
    if (A(0)) rx->seed = (unsigned long)whole(rx, A(0));
    return rx_randu(rx);
}

static Str *f_datatype(Rx *rx, int argc, Str **argv)
{
    Str *s;
    int o;
    long i, v, on;
    nargs(rx, argc, 1, 2);
    s = req(rx, argc, argv, 0);
    if (!A(1)) return str_cstr(rx, rx_isnum(rx, s) ? "NUM" : "CHAR");
    o = opt(rx, A(1), 'N');
    switch (o) {
    case 'A': case 'L': case 'M': case 'U':
        if (!s->len) return B(rx, 0);
        for (i = 0; i < s->len; i++) {
            int c = (unsigned char)s->d[i];
            int lo = c >= 'a' && c <= 'z', up = c >= 'A' && c <= 'Z', dg = c >= '0' && c <= '9';
            if (o == 'A' && !(lo || up || dg)) return B(rx, 0);
            if (o == 'L' && !lo) return B(rx, 0);
            if (o == 'U' && !up) return B(rx, 0);
            if (o == 'M' && !(lo || up)) return B(rx, 0);
        }
        return B(rx, 1);
    case 'B': {
        char *tmp = (char *)rx_alloc(rx, s->len + 8);
        int ok = rx_x2c(s->d, s->len, tmp, &on, 1);
        rx_free(rx, tmp);
        return B(rx, ok);
    }
    case 'X': {
        char *tmp = (char *)rx_alloc(rx, s->len + 8);
        int ok = rx_x2c(s->d, s->len, tmp, &on, 0);
        rx_free(rx, tmp);
        return B(rx, ok);
    }
    case 'N': return B(rx, rx_isnum(rx, s));
    case 'S': return B(rx, rx_issymbol(s->d, s->len));
    case 'W':
        if (rx_getlong(s, &v)) return B(rx, 1);
        if (!rx_isnum(rx, s)) return B(rx, 0);
        {
            Str *t = rx_trunc(rx, s, 0), *z;
            int eq;
            z = rx_normnum(rx, s);
            eq = rx_compare(rx, OP_EQ, t, z);
            str_unref(rx, t);
            str_unref(rx, z);
            return B(rx, eq);
        }
    default: rx_error(rx, 18);
    }
    return 0;
}

/* ---------------- environment ---------------- */

static Str *f_address(Rx *rx, int argc, Str **argv)
{
    (void)argv;
    nargs(rx, argc, 0, 0);
    return str_ref(rx->fr->addr);
}

static Str *f_arg(Rx *rx, int argc, Str **argv)
{
    Frame *f = rx->fr;
    long n;
    int o;
    nargs(rx, argc, 0, 2);
    if (!A(0)) {
        int k = f->nargs;
        while (k > 0 && !f->args[k - 1]) k--;
        return str_long(rx, k);
    }
    n = positive(rx, A(0));
    if (A(1)) {
        int ex = n <= f->nargs && f->args[n - 1];
        o = opt(rx, A(1), 'E');
        if (o == 'E') return B(rx, ex);
        if (o == 'O') return B(rx, !ex);
        rx_error(rx, 18);
    }
    if (n <= f->nargs && f->args[n - 1]) return str_ref(f->args[n - 1]);
    return S(rx, "", 0);
}

static Str *f_errortext(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 1, 1);
    return str_cstr(rx, rx_errtext((int)nonneg(rx, req(rx, argc, argv, 0))));
}

static Str *f_queued(Rx *rx, int argc, Str **argv)
{
    (void)argv;
    nargs(rx, argc, 0, 0);
    return str_long(rx, rx->ses->qcount);
}

static Str *f_sourceline(Rx *rx, int argc, Str **argv)
{
    Prog *p = rx->prog;
    long n, line = 1, i, st = 0;
    nargs(rx, argc, 0, 1);
    if (!A(0)) {
        long cnt = p->srclen ? 1 : 0;
        for (i = 0; i < p->srclen; i++) if (p->src[i] == '\n' && i + 1 < p->srclen) cnt++;
        return str_long(rx, cnt);
    }
    n = positive(rx, A(0));
    for (i = 0; i < p->srclen && line < n; i++) if (p->src[i] == '\n') { line++; st = i + 1; }
    if (line < n) rx_error(rx, 18);
    for (i = st; i < p->srclen && p->src[i] != '\n'; i++) ;
    if (i > st && p->src[i - 1] == '\r') i--;
    return S(rx, p->src + st, i - st);
}

static Str *f_symbol(Rx *rx, int argc, Str **argv)
{
    Str *s, *u;
    int found;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    if (!rx_issymbol(s->d, s->len)) return str_cstr(rx, "BAD");
    u = str_upper(rx, s);
    if ((u->d[0] >= '0' && u->d[0] <= '9') || u->d[0] == '.') { str_unref(rx, u); return str_cstr(rx, "LIT"); }
    rx_lookup(rx, u->d, u->len, &found);
    str_unref(rx, u);
    return str_cstr(rx, found ? "VAR" : "LIT");
}

static Str *f_value(Rx *rx, int argc, Str **argv)
{
    Str *s, *u, *v, *r;
    int found;
    long i;
    nargs(rx, argc, 1, 2);
    s = req(rx, argc, argv, 0);
    if (!rx_issymbol(s->d, s->len)) rx_error(rx, 18);
    u = str_upper(rx, s);
    if ((u->d[0] >= '0' && u->d[0] <= '9') || u->d[0] == '.') return u;
    v = rx_lookup(rx, u->d, u->len, &found);
    if (found) r = str_ref(v);
    else {
        r = var_derive(rx, u->d, u->len);
        if ((rx->fr->sigon & (1u << C_NOVALUE)) && !rx->indebug) rx_raise(rx, C_NOVALUE);
    }
    if (A(1)) {
        int compound = 0;
        for (i = 0; i < u->len - 1; i++) if (u->d[i] == '.') compound = 1;
        if (compound) {
            Str *dn = var_derive(rx, u->d, u->len);
            var_set(rx, rx->fr->vars, dn->d, dn->len, A(1));
            str_unref(rx, dn);
        } else var_set(rx, rx->fr->vars, u->d, u->len, A(1));
    }
    str_unref(rx, u);
    return r;
}

static Str *f_trace(Rx *rx, int argc, Str **argv)
{
    Str *old;
    nargs(rx, argc, 0, 1);
    old = rx_traceopt(rx, rx->fr);
    if (A(0)) rx_settrace(rx, rx->fr, A(0), 1);
    return old;
}

static void two(char *b, int v) { b[0] = (char)('0' + v / 10 % 10); b[1] = (char)('0' + v % 10); }

static Str *f_time(Rx *rx, int argc, Str **argv)
{
    int h, m, s, o;
    long us;
    char b[40];
    nargs(rx, argc, 0, 1);
    o = opt(rx, A(0), 'N');
    if (o == 'E' || o == 'R') {
        long now = plat_ms(), el = now - rx->t0, n;
        if (o == 'R') rx->t0 = now;
        n = rx_ltoa(el / 1000, b);
        b[n++] = '.';
        two(b + n, (int)((el % 1000) / 10));
        n += 2;
        return S(rx, b, n);
    }
    plat_tod(&h, &m, &s, &us);
    switch (o) {
    case 'N':
        two(b, h); b[2] = ':'; two(b + 3, m); b[5] = ':'; two(b + 6, s);
        return S(rx, b, 8);
    case 'L': {
        long n;
        two(b, h); b[2] = ':'; two(b + 3, m); b[5] = ':'; two(b + 6, s); b[8] = '.';
        n = 9;
        {
            long v = us, k;
            for (k = 5; k >= 0; k--) { b[n + k] = (char)('0' + v % 10); v /= 10; }
        }
        return S(rx, b, n + 6);
    }
    case 'C': {
        int hh = h % 12;
        long n;
        if (hh == 0) hh = 12;
        n = rx_ltoa(hh, b);
        b[n++] = ':';
        two(b + n, m); n += 2;
        b[n++] = h < 12 ? 'a' : 'p';
        b[n++] = 'm';
        return S(rx, b, n);
    }
    case 'H': return str_long(rx, h);
    case 'M': return str_long(rx, h * 60L + m);
    case 'S': return str_long(rx, h * 3600L + m * 60L + s);
    }
    rx_error(rx, 18);
    return 0;
}

static const char *const months[] = { "January", "February", "March", "April", "May",
    "June", "July", "August", "September", "October", "November", "December" };
static const char *const wdays[] = { "Sunday", "Monday", "Tuesday", "Wednesday",
    "Thursday", "Friday", "Saturday" };

static int leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

static long day_of_year(int y, int mo, int d)
{
    static const int cum[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    return cum[mo - 1] + d + (mo > 2 && leap(y));
}

static long base_days(int y, int mo, int d)   /* days since 1 Jan 0001 */
{
    long yy = y - 1;
    return yy * 365 + yy / 4 - yy / 100 + yy / 400 + day_of_year(y, mo, d) - 1;
}

static Str *f_date(Rx *rx, int argc, Str **argv)
{
    int y, mo, d, wd, o;
    char b[40];
    long n;
    nargs(rx, argc, 0, 1);
    o = opt(rx, A(0), 'N');
    plat_date(&y, &mo, &d, &wd);
    switch (o) {
    case 'N':
        n = rx_ltoa(d, b);
        b[n++] = ' ';
        memcpy(b + n, months[mo - 1], 3); n += 3;
        b[n++] = ' ';
        n += rx_ltoa(y, b + n);
        return S(rx, b, n);
    case 'B': return str_long(rx, base_days(y, mo, d));
    case 'C': return str_long(rx, base_days(y, mo, d) - base_days(y - y % 100, 1, 1) + 1);
    case 'D': return str_long(rx, day_of_year(y, mo, d));
    case 'E': two(b, d); b[2] = '/'; two(b + 3, mo); b[5] = '/'; two(b + 6, y % 100); return S(rx, b, 8);
    case 'I': return str_long(rx, base_days(y, mo, d) - base_days(1978, 1, 1));
    case 'J': two(b, y % 100); b[2] = (char)('0' + day_of_year(y, mo, d) / 100);
              two(b + 3, (int)(day_of_year(y, mo, d) % 100)); return S(rx, b, 5);
    case 'M': return str_cstr(rx, months[mo - 1]);
    case 'O': two(b, y % 100); b[2] = '/'; two(b + 3, mo); b[5] = '/'; two(b + 6, d); return S(rx, b, 8);
    case 'S': two(b, y / 100); two(b + 2, y % 100); two(b + 4, mo); two(b + 6, d); return S(rx, b, 8);
    case 'U': two(b, mo); b[2] = '/'; two(b + 3, d); b[5] = '/'; two(b + 6, y % 100); return S(rx, b, 8);
    case 'W': return str_cstr(rx, wdays[wd]);
    }
    rx_error(rx, 18);
    return 0;
}

static Str *f_pragma(Rx *rx, int argc, Str **argv)
{
    int o;
    char buf[256];
    nargs(rx, argc, 1, 2);
    o = opt(rx, req(rx, argc, argv, 0), 'D');
    switch (o) {
    case 'D':
        if (!A(1)) return str_cstr(rx, plat_getcwd(buf, sizeof(buf)) ? buf : "");
        {
            long n = A(1)->len < 255 ? A(1)->len : 255;
            memcpy(buf, A(1)->d, (size_t)n);
            buf[n] = 0;
            return B(rx, plat_chdir(buf) == 0);
        }
    case 'P':
        if (A(1)) whole(rx, A(1));
        return S(rx, "0", 1);
    case 'I': {
        static const char hx[] = "0123456789abcdef";
        unsigned long id = (unsigned long)plat_pid();
        int k;
        for (k = 0; k < 8; k++) buf[k] = hx[(id >> (28 - 4 * k)) & 15];
        return S(rx, buf, 8);
    }
    }
    rx_error(rx, 18);
    return 0;
}

/* ---------------- Clip List / Library List ---------------- */

static RxClip *clip_find(RxSession *s, Str *name)
{
    RxClip *c;
    for (c = s->clips; c; c = c->next)
        if ((long)strlen(c->name) == name->len && memcmp(c->name, name->d, (size_t)name->len) == 0)
            return c;
    return 0;
}

static Str *f_getclip(Rx *rx, int argc, Str **argv)
{
    RxClip *c;
    nargs(rx, argc, 1, 1);
    c = clip_find(rx->ses, req(rx, argc, argv, 0));
    return c ? S(rx, c->val, c->vlen) : S(rx, "", 0);
}

static char *dupmem(const char *s, long n)
{
    char *p = (char *)malloc((size_t)n + 1);
    if (p) { memcpy(p, s, (size_t)n); p[n] = 0; }
    return p;
}

static Str *f_setclip(Rx *rx, int argc, Str **argv)
{
    RxSession *s = rx->ses;
    Str *name, *val;
    RxClip *c, **pp;
    nargs(rx, argc, 1, 2);
    name = req(rx, argc, argv, 0);
    val = A(1);
    c = clip_find(s, name);
    if (!val || !val->len) {
        if (!c) return B(rx, 1);
        for (pp = &s->clips; *pp != c; pp = &(*pp)->next) ;
        *pp = c->next;
        free(c->name); free(c->val); free(c);
        return B(rx, 1);
    }
    if (!c) {
        c = (RxClip *)malloc(sizeof(RxClip));
        if (!c) return B(rx, 0);
        c->name = dupmem(name->d, name->len);
        c->val = 0;
        c->next = s->clips;
        s->clips = c;
    }
    free(c->val);
    c->val = dupmem(val->d, val->len);
    c->vlen = val->len;
    return B(rx, c->name && c->val);
}

static Str *f_addlib(Rx *rx, int argc, Str **argv)
{
    RxLib *l, **pp;
    Str *name;
    long pri;
    nargs(rx, argc, 2, 4);
    name = req(rx, argc, argv, 0);
    pri = whole(rx, req(rx, argc, argv, 1));
    if (pri < -100 || pri > 100) rx_error(rx, 18);
    l = (RxLib *)malloc(sizeof(RxLib));
    if (!l) return B(rx, 0);
    l->name = dupmem(name->d, name->len);
    l->pri = pri;
    l->off = A(2) ? whole(rx, A(2)) : 0;
    l->ver = A(3) ? whole(rx, A(3)) : 0;
    for (pp = &rx->ses->libs; *pp && (*pp)->pri >= pri; pp = &(*pp)->next) ;
    l->next = *pp;
    *pp = l;
    return B(rx, 1);
}

static Str *f_remlib(Rx *rx, int argc, Str **argv)
{
    RxLib **pp, *l;
    Str *name;
    nargs(rx, argc, 1, 1);
    name = req(rx, argc, argv, 0);
    for (pp = &rx->ses->libs; (l = *pp) != 0; pp = &l->next)
        if ((long)strlen(l->name) == name->len && memcmp(l->name, name->d, (size_t)name->len) == 0) {
            *pp = l->next;
            free(l->name);
            free(l);
            return B(rx, 1);
        }
    return B(rx, 0);
}

static Str *f_show(Rx *rx, int argc, Str **argv)
{
    int o;
    Str *name, *r = S(rx, "", 0), *t;
    char p;
    int first = 1;
    nargs(rx, argc, 1, 3);
    o = opt(rx, req(rx, argc, argv, 0), 'C');
    name = A(1);
    p = A(2) ? pad(rx, A(2)) : ' ';
#define SHOWITEM(nm, nl) do { \
        if (name) { if ((long)(nl) == name->len && memcmp((nm), name->d, (size_t)(nl)) == 0) { str_unref(rx, r); return B(rx, 1); } } \
        else { Str *it = S(rx, (nm), (nl)); \
               if (!first) { Str *ps = S(rx, &p, 1); t = str_cat(rx, r, ps, 0); str_unref(rx, ps); str_unref(rx, r); r = t; } \
               t = str_cat(rx, r, it, 0); str_unref(rx, r); str_unref(rx, it); r = t; first = 0; } } while (0)
    switch (o) {
    case 'C': { RxClip *c; for (c = rx->ses->clips; c; c = c->next) SHOWITEM(c->name, strlen(c->name)); break; }
    case 'L': {
        RxLib *l;
        SHOWITEM("REXX", 4);
        for (l = rx->ses->libs; l; l = l->next) SHOWITEM(l->name, strlen(l->name));
        break;
    }
    case 'F': { RxFile *f; for (f = rx->files; f; f = f->next) SHOWITEM(f->name->d, f->name->len); break; }
    case 'P':                   /* ports: REXX, and any REXXD knows */
        if (name) {
            char pn[16];
            if (name->len == 4 && !memcmp(name->d, "REXX", 4)) { str_unref(rx, r); return B(rx, 1); }
            if (name->len > 15) { str_unref(rx, r); return B(rx, 0); }
            memcpy(pn, name->d, (size_t)name->len);
            pn[name->len] = 0;
            str_unref(rx, r);
            return B(rx, rxs_exists(pn));
        }
        SHOWITEM("REXX", 4);    /* (REXXD can't list its ports yet) */
        break;
    default: rx_error(rx, 18);
    }
#undef SHOWITEM
    if (name) { str_unref(rx, r); return B(rx, 0); }
    return r;
}

/* ---------------- files ---------------- */

static int namecmp(const char *a, long al, const char *b, long bl)
{
    long i;
    if (al != bl) return 1;
    for (i = 0; i < al; i++) {
        int x = (unsigned char)a[i], y = (unsigned char)b[i];
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 1;
    }
    return 0;
}

RxFile *rx_file_find(Rx *rx, const char *name, long len)
{
    RxFile *f;
    for (f = rx->files; f; f = f->next)
        if (!namecmp(f->name->d, f->name->len, name, len)) return f;
    if (!namecmp(name, len, "STDIN", 5) || !namecmp(name, len, "STDOUT", 6)) {
        f = (RxFile *)rx_alloc(rx, sizeof(RxFile));
        memset(f, 0, sizeof(RxFile));
        f->name = str_new(rx, name, len);
        f->fp = len == 5 ? plat_stdin() : plat_stdout();
        f->std = 1;
        f->next = rx->files;
        rx->files = f;
        return f;
    }
    return 0;
}

void rx_close_files(Rx *rx)
{
    RxFile *f;
    for (f = rx->files; f; f = f->next)
        if (f->fp && !f->std) { pf_close(f->fp); f->fp = 0; }
    rx->files = 0;
}

static RxFile *getfile(Rx *rx, Str *name)
{
    return rx_file_find(rx, name->d, name->len);
}

static Str *f_open(Rx *rx, int argc, Str **argv)
{
    Str *ln, *fn;
    RxFile *f;
    PFile pf;
    int o;
    char path[256];
    long n;
    nargs(rx, argc, 2, 3);
    ln = req(rx, argc, argv, 0);
    fn = req(rx, argc, argv, 1);
    o = opt(rx, A(2), 'R');
    for (f = rx->files; f; f = f->next)
        if (!namecmp(f->name->d, f->name->len, ln->d, ln->len)) return B(rx, 0);
    n = fn->len < 255 ? fn->len : 255;
    memcpy(path, fn->d, (size_t)n);
    path[n] = 0;
    if (o != 'R' && o != 'W' && o != 'A') { rx_error(rx, 18); return 0; }
    if (pf_open(&pf, path, o) < 0) {
        if ((rx->fr->sigon & (1u << C_IOERR)) && !rx->indebug) rx_raise(rx, C_IOERR);
        return B(rx, 0);
    }
    f = (RxFile *)rx_alloc(rx, sizeof(RxFile));
    memset(f, 0, sizeof(RxFile));
    f->name = str_new(rx, ln->d, ln->len);
    f->own = pf;
    f->fp = &f->own;
    f->mode = o;
    f->next = rx->files;
    rx->files = f;
    return B(rx, 1);
}

static Str *f_close(Rx *rx, int argc, Str **argv)
{
    Str *ln;
    RxFile **pp, *f;
    nargs(rx, argc, 1, 1);
    ln = req(rx, argc, argv, 0);
    for (pp = &rx->files; (f = *pp) != 0; pp = &f->next)
        if (!namecmp(f->name->d, f->name->len, ln->d, ln->len)) {
            if (f->fp && !f->std) pf_close(f->fp);
            *pp = f->next;
            str_unref(rx, f->name);
            rx_free(rx, f);
            return B(rx, 1);
        }
    return B(rx, 0);
}

static Str *f_eof(Rx *rx, int argc, Str **argv)
{
    RxFile *f;
    nargs(rx, argc, 1, 1);
    f = getfile(rx, req(rx, argc, argv, 0));
    if (!f) rx_error(rx, 18);
    return B(rx, f->eof);
}

static Str *f_readln(Rx *rx, int argc, Str **argv)
{
    RxFile *f;
    Str *r;
    long n = 0, cap = 128;
    int c;
    nargs(rx, argc, 1, 1);
    f = getfile(rx, req(rx, argc, argv, 0));
    if (!f || !f->fp) rx_error(rx, 18);
    r = str_alloc(rx, cap);
    for (;;) {
        c = pf_getc(f->fp);
        if (c < 0) { f->eof = 1; break; }
        if (c == '\n') break;
        if (n == cap) {
            Str *nr = str_alloc(rx, cap * 2);
            memcpy(nr->d, r->d, (size_t)n);
            str_unref(rx, r);
            r = nr;
            cap *= 2;
        }
        r->d[n++] = (char)c;
    }
    if (n && r->d[n - 1] == '\r') n--;
    r->len = n;
    r->d[n] = 0;
    return r;
}

static Str *f_readch(Rx *rx, int argc, Str **argv)
{
    RxFile *f;
    Str *r;
    long len, got;
    nargs(rx, argc, 1, 2);
    f = getfile(rx, req(rx, argc, argv, 0));
    if (!f || !f->fp) rx_error(rx, 18);
    len = A(1) ? nonneg(rx, A(1)) : 1;
    r = str_alloc(rx, len);
    got = pf_read(f->fp, r->d, len);
    if (got < len) f->eof = 1;
    r->len = got;
    r->d[got] = 0;
    return r;
}


static Str *f_writech(Rx *rx, int argc, Str **argv)
{
    RxFile *f;
    Str *s;
    long n;
    nargs(rx, argc, 2, 2);
    f = getfile(rx, req(rx, argc, argv, 0));
    s = req(rx, argc, argv, 1);
    if (!f || !f->fp) rx_error(rx, 18);
    n = pf_write(f->fp, s->d, s->len);
    return str_long(rx, n);
}

static Str *f_writeln(Rx *rx, int argc, Str **argv)
{
    RxFile *f;
    Str *s;
    long n;
    nargs(rx, argc, 2, 2);
    f = getfile(rx, req(rx, argc, argv, 0));
    s = req(rx, argc, argv, 1);
    if (!f || !f->fp) rx_error(rx, 18);
    n = pf_write(f->fp, s->d, s->len);
    n += pf_write(f->fp, RX_EOL, (long)sizeof(RX_EOL) - 1);
    return str_long(rx, n);
}

static Str *f_seek(Rx *rx, int argc, Str **argv)
{
    RxFile *f;
    long off;
    int o, wh;
    nargs(rx, argc, 2, 3);
    f = getfile(rx, req(rx, argc, argv, 0));
    off = whole(rx, req(rx, argc, argv, 1));
    o = opt(rx, A(2), 'C');
    if (!f || !f->fp) rx_error(rx, 18);
    wh = o == 'B' ? PF_SET : o == 'E' ? PF_END : o == 'C' ? PF_CUR : -1;
    if (wh < 0) rx_error(rx, 18);
    off = pf_seek(f->fp, off, wh);
    if (off < 0) return str_long(rx, -1);
    f->eof = 0;
    return str_long(rx, off);
}

static Str *f_exists(Rx *rx, int argc, Str **argv)
{
    Str *s;
    char path[256];
    long n;
    nargs(rx, argc, 1, 1);
    s = req(rx, argc, argv, 0);
    n = s->len < 255 ? s->len : 255;
    memcpy(path, s->d, (size_t)n);
    path[n] = 0;
    return B(rx, plat_exists(path));
}

/* ---------------- raw memory (32-bit hosts only) ---------------- */

static void *getaddr(Rx *rx, Str *s)
{
    unsigned long a = 0;
    int i;
    if (sizeof(void *) != 4 || s->len != 4) rx_error(rx, 18);
    for (i = 0; i < 4; i++) a = (a << 8) | (unsigned char)s->d[i];
    return (void *)a;
}

static Str *mkaddr(Rx *rx, void *p)
{
    unsigned long a = (unsigned long)p;
    char b[4];
    b[0] = (char)(a >> 24); b[1] = (char)(a >> 16); b[2] = (char)(a >> 8); b[3] = (char)a;
    return S(rx, b, 4);
}

static Str *f_getspace(Rx *rx, int argc, Str **argv)
{
    long n;
    void *p;
    nargs(rx, argc, 1, 1);
    if (sizeof(void *) != 4) rx_error(rx, 18);
    n = positive(rx, req(rx, argc, argv, 0));
    p = rx_alloc(rx, n);
    return mkaddr(rx, p);
}

static Str *f_freespace(Rx *rx, int argc, Str **argv)
{
    nargs(rx, argc, 2, 2);
    rx_free(rx, getaddr(rx, req(rx, argc, argv, 0)));
    return B(rx, 1);
}

static Str *f_import(Rx *rx, int argc, Str **argv)
{
    const char *p;
    long n;
    nargs(rx, argc, 1, 2);
    p = (const char *)getaddr(rx, req(rx, argc, argv, 0));
    n = A(1) ? nonneg(rx, A(1)) : (long)strlen(p);
    return S(rx, p, n);
}

static Str *f_export(Rx *rx, int argc, Str **argv)
{
    char *p;
    Str *s;
    long n, i;
    char pd;
    nargs(rx, argc, 1, 4);
    p = (char *)getaddr(rx, req(rx, argc, argv, 0));
    s = A(1);
    n = A(2) ? nonneg(rx, A(2)) : (s ? s->len : 0);
    pd = A(3) ? pad(rx, A(3)) : 0;
    for (i = 0; i < n; i++) p[i] = (s && i < s->len) ? s->d[i] : pd;
    return str_long(rx, n);
}

static Str *f_storage(Rx *rx, int argc, Str **argv)
{
    char *p;
    Str *s, *old;
    long n, i;
    char pd;
    nargs(rx, argc, 0, 4);
    if (!A(0)) return str_long(rx, plat_freemem());
    p = (char *)getaddr(rx, A(0));
    s = A(1);
    n = A(2) ? nonneg(rx, A(2)) : (s ? s->len : 0);
    pd = A(3) ? pad(rx, A(3)) : 0;
    old = S(rx, p, n);
    for (i = 0; i < n; i++) p[i] = (s && i < s->len) ? s->d[i] : pd;
    return old;
}

/* ---------------- table ---------------- */

typedef struct { const char *name; BifFn fn; } BifEnt;

static const BifEnt bifs[] = {          /* sorted by name */
    { "ABBREV", f_abbrev }, { "ABS", f_abs }, { "ADDLIB", f_addlib },
    { "ADDRESS", f_address }, { "ARG", f_arg }, { "B2C", f_b2c },
    { "BITAND", f_bitand }, { "BITCHG", f_bitchg }, { "BITCLR", f_bitclr },
    { "BITCOMP", f_bitcomp }, { "BITOR", f_bitor }, { "BITSET", f_bitset },
    { "BITTST", f_bittst }, { "BITXOR", f_bitxor }, { "C2B", f_c2b },
    { "C2D", f_c2d }, { "C2X", f_c2x }, { "CENTER", f_center },
    { "CENTRE", f_center }, { "CLOSE", f_close }, { "COMPARE", f_compare },
    { "COMPRESS", f_compress }, { "COPIES", f_copies }, { "D2C", f_d2c },
    { "D2X", f_d2x }, { "DATATYPE", f_datatype }, { "DATE", f_date },
    { "DELAY", f_delay }, { "DELSTR", f_delstr }, { "DELWORD", f_delword }, { "DIGITS", f_digits },
    { "EOF", f_eof }, { "ERRORTEXT", f_errortext }, { "EXISTS", f_exists },
    { "EXPORT", f_export }, { "FIND", f_find }, { "FORM", f_form },
    { "FORMAT", f_format }, { "FREESPACE", f_freespace }, { "FUZZ", f_fuzz },
    { "GETCLIP", f_getclip }, { "GETSPACE", f_getspace }, { "HASH", f_hash },
    { "IMPORT", f_import }, { "INDEX", f_index }, { "INSERT", f_insert },
    { "LASTPOS", f_lastpos }, { "LEFT", f_left }, { "LENGTH", f_length },
    { "MAKEDIR", f_makedir }, { "MAX", f_max }, { "MIN", f_min },
    { "MOUSE", f_mouse }, { "MOUSECLICK", f_mouseclick }, { "OPEN", f_open },
    { "OVERLAY", f_overlay }, { "POS", f_pos }, { "PRAGMA", f_pragma }, { "PROGRESS", f_progress },
    { "QUEUED", f_queued }, { "RANDOM", f_random }, { "RANDU", f_randu },
    { "READCH", f_readch }, { "READLN", f_readln }, { "REMLIB", f_remlib },
    { "REVERSE", f_reverse }, { "RIGHT", f_right }, { "RXTIMING", f_rxtiming }, { "RXWINDOW", f_rxwindow }, { "SEEK", f_seek },
    { "SETCLIP", f_setclip }, { "SHOW", f_show }, { "SIGN", f_sign },
    { "SOURCELINE", f_sourceline }, { "SPACE", f_space }, { "STORAGE", f_storage },
    { "STRIP", f_strip }, { "SUBSTR", f_substr }, { "SUBWORD", f_subword },
    { "SYMBOL", f_symbol }, { "TIME", f_time }, { "TRACE", f_trace },
    { "TRANSLATE", f_translate }, { "TRIM", f_trim }, { "TRUNC", f_trunc },
    { "UPPER", f_upper }, { "VALUE", f_value }, { "VERIFY", f_verify },
    { "WORD", f_word }, { "WORDINDEX", f_wordindex }, { "WORDLENGTH", f_wordlength },
    { "WORDPOS", f_wordpos }, { "WORDS", f_words }, { "WRITECH", f_writech },
    { "WRITELN", f_writeln }, { "X2C", f_x2c }, { "X2D", f_x2d },
    { "XRANGE", f_xrange }
};

BifFn rx_find_bif(const char *name, long len)
{
    int lo = 0, hi = (int)(sizeof(bifs) / sizeof(bifs[0])) - 1;
    char nm[16];
    if (len < 1 || len > 15) return 0;
    memcpy(nm, name, (size_t)len);
    nm[len] = 0;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        int c = strcmp(nm, bifs[mid].name);
        if (c == 0) return bifs[mid].fn;
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    return 0;
}
