/*
 * STREX - rxnum.c: decimal arithmetic.
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * Numbers are held as a decimal coefficient (least significant digit
 * first) and a power-of-ten exponent.  No floating point is used, so a
 * plain 68000 build needs no FPU or float library.  Whole numbers up to
 * nine digits take a fast path through ordinary 32-bit arithmetic,
 * which covers loop counters and most everyday script maths.
 *
 * Rules follow the REXX standard as ARexx describes them: results are
 * rounded to NUMERIC DIGITS, addition and multiplication keep trailing
 * zeros (1.5 * 1.50 = 2.250), division drops them, and exponential
 * notation is used when a number will not fit plainly.
 */
#include <string.h>
#include "rexx.h"

#define NMAX (3 * RX_MAXDIGITS + 24)
#define EXPLIM 999999999L

typedef struct Num {
    int  neg;
    long exp;
    int  n;
    unsigned char d[NMAX];
} Num;

static void num_zero(Num *x) { x->neg = 0; x->exp = 0; x->n = 1; x->d[0] = 0; }
static int  num_iszero(const Num *x) { return x->n == 1 && x->d[0] == 0; }

static void num_norm(Num *x)
{
    while (x->n > 1 && x->d[x->n - 1] == 0) x->n--;
    if (num_iszero(x)) { x->neg = 0; }
}

static void num_round(Num *x, int digits)
{
    int cut, rd, i;
    num_norm(x);
    if (x->n <= digits) return;
    cut = x->n - digits;
    rd = x->d[cut - 1];
    memmove(x->d, x->d + cut, (size_t)digits);
    x->n = digits;
    x->exp += cut;
    if (rd >= 5) {
        for (i = 0; i < x->n; i++) {
            if (++x->d[i] < 10) break;
            x->d[i] = 0;
        }
        if (i == x->n) {                /* 999 -> 1000 */
            x->d[x->n++] = 1;
            if (x->n > digits) {
                memmove(x->d, x->d + 1, (size_t)digits);
                x->n = digits;
                x->exp++;
            }
        }
    }
    num_norm(x);
}

static void num_strip(Num *x)            /* drop trailing zeros */
{
    int k = 0;
    if (num_iszero(x)) { x->exp = 0; return; }
    while (k < x->n - 1 && x->d[k] == 0) k++;
    if (k) {
        memmove(x->d, x->d + k, (size_t)(x->n - k));
        x->n -= k;
        x->exp += k;
    }
}

static int isdig(int c) { return c >= '0' && c <= '9'; }

static int num_parse(const char *s, long len, Num *x, int digits)
{
    long i = 0, e = 0, frac = 0, dropped = 0;
    int nsig = 0, sawdig = 0, sawdot = 0, keep = digits + 2, k;
    unsigned char msd[NMAX];

    x->neg = 0;
    while (i < len && s[i] == ' ') i++;
    if (i < len && (s[i] == '+' || s[i] == '-')) {
        x->neg = s[i] == '-';
        i++;
        while (i < len && s[i] == ' ') i++;
    }
    while (i < len) {
        int c = (unsigned char)s[i];
        if (isdig(c)) {
            sawdig = 1;
            if (nsig == 0 && c == '0') { if (sawdot) frac++; }
            else if (nsig < keep) { msd[nsig++] = (unsigned char)(c - '0'); if (sawdot) frac++; }
            else if (!sawdot) dropped++;
        } else if (c == '.' && !sawdot) sawdot = 1;
        else break;
        i++;
    }
    if (!sawdig) return 0;
    if (i < len && (s[i] == 'e' || s[i] == 'E')) {
        int eneg = 0, ed = 0;
        i++;
        if (i < len && (s[i] == '+' || s[i] == '-')) { eneg = s[i] == '-'; i++; }
        while (i < len && isdig((unsigned char)s[i])) {
            if (e < 100000000L) e = e * 10 + (s[i] - '0'); else return 0;
            i++; ed++;
        }
        if (!ed) return 0;
        if (eneg) e = -e;
    }
    while (i < len && s[i] == ' ') i++;
    if (i != len) return 0;
    if (nsig == 0) { num_zero(x); return 1; }
    x->n = nsig;
    for (k = 0; k < nsig; k++) x->d[k] = msd[nsig - 1 - k];
    x->exp = e + dropped - frac;
    num_round(x, digits);
    return 1;
}

static void chk_exp(Rx *rx, Num *x)
{
    long ae = x->exp + x->n - 1;
    if (!num_iszero(x) && (ae > EXPLIM || ae < -EXPLIM)) rx_error(rx, 47);
}

static Str *num_str(Rx *rx, Num *x, int digits, int form)
{
    char buf[NMAX * 3 + 32];
    char *b = buf;
    long e = x->exp, ae, i;
    int n = x->n;

    chk_exp(rx, x);
    if (num_iszero(x)) return str_new(rx, "0", 1);
    if (x->neg) *b++ = '-';
    ae = e + n - 1;
    if ((e >= 0 && n + e <= digits) || (e < 0 && -e <= 2L * digits)) {
        if (e >= 0) {
            for (i = n - 1; i >= 0; i--) *b++ = (char)('0' + x->d[i]);
            for (i = 0; i < e; i++) *b++ = '0';
        } else if (n + e > 0) {
            for (i = n - 1; i >= 0; i--) {
                *b++ = (char)('0' + x->d[i]);
                if (i == -e && i) *b++ = '.';
            }
        } else {
            *b++ = '0'; *b++ = '.';
            for (i = 0; i < -(n + e); i++) *b++ = '0';
            for (i = n - 1; i >= 0; i--) *b++ = (char)('0' + x->d[i]);
        }
    } else {
        int intd = 1;
        long ee = ae;
        if (form) {
            int sh = (int)(((ae % 3) + 3) % 3);
            intd = sh + 1;
            ee = ae - sh;
        }
        for (i = 0; i < intd; i++)
            *b++ = (char)('0' + (i < n ? x->d[n - 1 - i] : 0));
        if (n > intd) {
            *b++ = '.';
            for (i = intd; i < n; i++) *b++ = (char)('0' + x->d[n - 1 - i]);
        }
        if (ee) {
            *b++ = 'E';
            *b++ = ee < 0 ? '-' : '+';
            b += rx_ltoa(ee < 0 ? -ee : ee, b);
        }
    }
    return str_new(rx, buf, (long)(b - buf));
}

/* ---------------- magnitude helpers on LSB-first digit arrays ---------------- */

static int big_norm(const unsigned char *a, int n)
{
    while (n > 1 && a[n - 1] == 0) n--;
    return n;
}

static int big_cmp(const unsigned char *a, int na, const unsigned char *b, int nb)
{
    int i;
    na = big_norm(a, na);
    nb = big_norm(b, nb);
    if (na != nb) return na < nb ? -1 : 1;
    for (i = na - 1; i >= 0; i--)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

static void big_sub(unsigned char *a, int *na, const unsigned char *b, int nb)
{                                       /* a -= b, a >= b */
    int i, borrow = 0;
    for (i = 0; i < *na; i++) {
        int v = a[i] - borrow - (i < nb ? b[i] : 0);
        if (v < 0) { v += 10; borrow = 1; } else borrow = 0;
        a[i] = (unsigned char)v;
    }
    *na = big_norm(a, *na);
}

static void big_divmod(const unsigned char *A, int na, const unsigned char *B, int nb,
                       unsigned char *Q, int *nq, unsigned char *R, int *nr)
{
    int i, r = 1;
    nb = big_norm(B, nb);
    R[0] = 0;
    for (i = na - 1; i >= 0; i--) {
        int q = 0;
        memmove(R + 1, R, (size_t)r);
        R[0] = A[i];
        r = big_norm(R, r + 1);
        while (big_cmp(R, r, B, nb) >= 0) { big_sub(R, &r, B, nb); q++; }
        Q[i] = (unsigned char)q;
    }
    *nq = big_norm(Q, na > 0 ? na : 1);
    if (na <= 0) Q[0] = 0;
    *nr = r;
}

/* ---------------- operations ---------------- */

static void num_addsub(Num *r, const Num *a, const Num *b, int sub, int digits)
{
    unsigned char A[NMAX + 2], B[NMAX + 2];
    int bneg = b->neg ^ sub, na, nb, i, c;
    long m, ea, eb;

    if (num_iszero(b)) { *r = *a; num_round(r, digits); return; }
    if (num_iszero(a)) { *r = *b; r->neg = bneg; num_round(r, digits); return; }
    ea = a->exp + a->n - 1;
    eb = b->exp + b->n - 1;
    if (ea - eb > digits + 1) { *r = *a; num_round(r, digits); return; }
    if (eb - ea > digits + 1) { *r = *b; r->neg = bneg; num_round(r, digits); return; }
    m = a->exp < b->exp ? a->exp : b->exp;
    na = a->n + (int)(a->exp - m);
    nb = b->n + (int)(b->exp - m);
    memset(A, 0, sizeof(A));
    memset(B, 0, sizeof(B));
    memcpy(A + (a->exp - m), a->d, (size_t)a->n);
    memcpy(B + (b->exp - m), b->d, (size_t)b->n);
    if (a->neg == bneg) {
        int n = na > nb ? na : nb, carry = 0;
        for (i = 0; i < n; i++) {
            int v = A[i] + B[i] + carry;
            carry = v >= 10;
            r->d[i] = (unsigned char)(carry ? v - 10 : v);
        }
        if (carry) r->d[n++] = 1;
        r->n = n;
        r->neg = a->neg;
    } else {
        c = big_cmp(A, na, B, nb);
        if (c == 0) { num_zero(r); return; }
        if (c > 0) { big_sub(A, &na, B, nb); memcpy(r->d, A, (size_t)na); r->n = na; r->neg = a->neg; }
        else       { big_sub(B, &nb, A, na); memcpy(r->d, B, (size_t)nb); r->n = nb; r->neg = bneg; }
    }
    r->exp = m;
    num_round(r, digits);
}

static void num_mul(Num *r, const Num *a, const Num *b, int digits)
{
    int acc[2 * NMAX];
    int i, j, n;
    if (num_iszero(a) || num_iszero(b)) { num_zero(r); return; }
    n = a->n + b->n;
    for (i = 0; i < n; i++) acc[i] = 0;
    for (i = 0; i < a->n; i++)
        for (j = 0; j < b->n; j++)
            acc[i + j] += a->d[i] * b->d[j];
    for (i = 0; i < n - 1; i++) { acc[i + 1] += acc[i] / 10; acc[i] %= 10; }
    for (i = 0; i < n; i++) r->d[i] = (unsigned char)acc[i];
    r->n = n;
    r->exp = a->exp + b->exp;
    r->neg = a->neg ^ b->neg;
    num_round(r, digits);
}

static int num_div(Num *r, const Num *a, const Num *b, int digits)
{
    unsigned char A[NMAX + 2], Q[NMAX + 2], R[NMAX + 2];
    int k, na, nq, nr;
    if (num_iszero(b)) return 0;
    if (num_iszero(a)) { num_zero(r); return 1; }
    k = digits + 1 + b->n - a->n + 1;
    if (k < 0) k = 0;
    na = a->n + k;
    memset(A, 0, (size_t)k);
    memcpy(A + k, a->d, (size_t)a->n);
    big_divmod(A, na, b->d, b->n, Q, &nq, R, &nr);
    memcpy(r->d, Q, (size_t)nq);
    r->n = nq;
    r->exp = a->exp - k - b->exp;
    r->neg = a->neg ^ b->neg;
    num_round(r, digits);
    num_strip(r);
    return 1;
}

/* integer divide and remainder; 0 = divide by zero, -1 = too big */
static int num_idivrem(Num *q, Num *rm, const Num *a, const Num *b, int digits)
{
    unsigned char A[NMAX + 2], B[NMAX + 2], Q[NMAX + 2], R[NMAX + 2];
    long est, m;
    int na, nb, nq, nr;
    if (num_iszero(b)) return 0;
    est = (a->n + a->exp) - (b->n + b->exp) + 1;
    if (num_iszero(a) || est <= 0) {
        num_zero(q);
        *rm = *a;
        num_round(rm, digits);
        return 1;
    }
    if (est > digits) return -1;
    m = a->exp < b->exp ? a->exp : b->exp;
    na = a->n + (int)(a->exp - m);
    nb = b->n + (int)(b->exp - m);
    memset(A, 0, (size_t)na);
    memset(B, 0, (size_t)nb);
    memcpy(A + (a->exp - m), a->d, (size_t)a->n);
    memcpy(B + (b->exp - m), b->d, (size_t)b->n);
    big_divmod(A, na, B, nb, Q, &nq, R, &nr);
    memcpy(q->d, Q, (size_t)nq); q->n = nq; q->exp = 0; q->neg = a->neg ^ b->neg;
    memcpy(rm->d, R, (size_t)nr); rm->n = nr; rm->exp = m; rm->neg = a->neg;
    num_round(q, digits);
    num_round(rm, digits);
    if (q->n + q->exp > digits) return -1;
    return 1;
}

static int num_whole(const Num *x, long *v)
{
    long r = 0;
    int i;
    if (num_iszero(x)) { *v = 0; return 1; }
    if (x->exp < 0) {
        for (i = 0; i < -x->exp && i < x->n; i++) if (x->d[i]) return 0;
        if (-x->exp >= x->n) return 0;
    }
    if (x->n + x->exp > 9) return 0;
    for (i = x->n - 1; i >= 0; i--) {
        if (i < -x->exp) break;
        r = r * 10 + x->d[i];
    }
    for (i = 0; i < x->exp; i++) r *= 10;
    *v = x->neg ? -r : r;
    return 1;
}

static int num_pow(Num *r, const Num *a, long n, int digits)
{
    Num base, res, t;
    unsigned long u;
    int w = digits + 1, k;
    long tmp = n < 0 ? -n : n;
    while (tmp) { w++; tmp /= 10; }
    if (w > RX_MAXDIGITS + 11) w = RX_MAXDIGITS + 11;
    res.neg = 0; res.exp = 0; res.n = 1; res.d[0] = 1;
    if (n == 0) { *r = res; return 1; }
    base = *a;
    num_round(&base, w);
    u = (unsigned long)(n < 0 ? -n : n);
    for (k = 0; u; k++) {
        if (u & 1) { num_mul(&t, &res, &base, w); res = t; }
        u >>= 1;
        if (u) { num_mul(&t, &base, &base, w); base = t; }
        if (!num_iszero(&res) && (res.exp > EXPLIM || res.exp < -EXPLIM)) return -1;
        if (base.exp > EXPLIM || base.exp < -EXPLIM) return -1;
    }
    if (n < 0) {
        Num one;
        one.neg = 0; one.exp = 0; one.n = 1; one.d[0] = 1;
        if (num_iszero(&res)) return 0;
        num_div(&t, &one, &res, digits);
        res = t;
    }
    num_round(&res, digits);
    *r = res;
    return 1;
}

/* ---------------- public entry points ---------------- */

int rx_getlong(Str *s, long *v)
{
    const char *p = s->d, *e = s->d + s->len;
    int neg = 0, nd = 0;
    long r = 0;
    while (p < e && *p == ' ') p++;
    if (p < e && (*p == '-' || *p == '+')) {
        neg = *p == '-';
        p++;
        while (p < e && *p == ' ') p++;
    }
    while (p < e && *p >= '0' && *p <= '9') {
        if (++nd > 9) return 0;
        r = r * 10 + (*p++ - '0');
    }
    if (!nd) return 0;
    while (p < e && *p == ' ') p++;
    if (p != e) return 0;
    *v = neg ? -r : r;
    return 1;
}

int rx_isnum(Rx *rx, Str *s)
{
    long v;
    Num x;
    if (rx_getlong(s, &v)) return 1;
    return num_parse(s->d, s->len, &x, rx->fr ? rx->fr->digits : RX_DEFDIGITS);
}

long rx_whole(Rx *rx, Str *s, int err)
{
    long v;
    Num x;
    if (rx_getlong(s, &v)) return v;
    if (num_parse(s->d, s->len, &x, rx->fr->digits) && num_whole(&x, &v)) return v;
    rx_error(rx, err);
    return 0;
}

static long lim9(long v) { return v <= 999999999L && v >= -999999999L; }

static long labs_(long v) { return v < 0 ? -v : v; }

Str *rx_arith(Rx *rx, int op, Str *a, Str *b)
{
    int digits = rx->fr->digits, form = rx->fr->form, ok = 1;
    long x, y, r;
    Num A, B, R, R2;

    if (digits >= 9 && rx_getlong(a, &x) && rx_getlong(b, &y)) {
        switch (op) {
        case OP_ADD: r = x + y; if (lim9(r)) return str_long(rx, r); break;
        case OP_SUB: r = x - y; if (lim9(r)) return str_long(rx, r); break;
        case OP_MUL:
            if (labs_(x) <= 46340L && labs_(y) <= 46340L) {
                r = x * y;
                if (lim9(r)) return str_long(rx, r);
            }
            break;
        case OP_IDIV: if (y) return str_long(rx, x / y); break;
        case OP_REM:  if (y) return str_long(rx, x % y); break;
        case OP_DIV:  if (y && x % y == 0) return str_long(rx, x / y); break;
        case OP_POW:
            if (y >= 0 && y < 64) {
                long acc = 1, i;
                for (i = 0; i < y; i++) {
                    if (x && labs_(acc) > 999999999L / labs_(x)) break;
                    acc *= x;
                }
                if (i == y) return str_long(rx, acc);
            }
            break;
        }
    }
    if (!num_parse(a->d, a->len, &A, digits) || !num_parse(b->d, b->len, &B, digits))
        rx_error(rx, 47);
    switch (op) {
    case OP_ADD: num_addsub(&R, &A, &B, 0, digits); break;
    case OP_SUB: num_addsub(&R, &A, &B, 1, digits); break;
    case OP_MUL: num_mul(&R, &A, &B, digits); break;
    case OP_DIV: ok = num_div(&R, &A, &B, digits); break;
    case OP_IDIV: ok = num_idivrem(&R, &R2, &A, &B, digits); break;
    case OP_REM: ok = num_idivrem(&R2, &R, &A, &B, digits); break;
    case OP_POW:
        if (!num_whole(&B, &y)) rx_error(rx, 47);
        ok = num_pow(&R, &A, y, digits);
        break;
    default: rx_error(rx, 48);
    }
    if (ok <= 0) rx_error(rx, 47);
    return num_str(rx, &R, digits, form);
}

Str *rx_prefix(Rx *rx, int op, Str *a)
{
    long x;
    Num A;
    if (op == OP_NOT) return str_long(rx, !rx_bool(rx, a));
    if (rx->fr->digits >= 9 && rx_getlong(a, &x))
        return str_long(rx, op == OP_SUB ? -x : x);
    if (!num_parse(a->d, a->len, &A, rx->fr->digits)) rx_error(rx, 47);
    if (op == OP_SUB && !num_iszero(&A)) A.neg = !A.neg;
    return num_str(rx, &A, rx->fr->digits, rx->fr->form);
}

Str *rx_normnum(Rx *rx, Str *s) { return rx_prefix(rx, OP_ADD, s); }

int rx_numcmp(Rx *rx, Str *a, Str *b, int *res)
{
    long x, y;
    Num A, B, R;
    int digits = rx->fr->digits - rx->fr->fuzz;
    if (rx->fr->fuzz == 0 && rx_getlong(a, &x) && rx_getlong(b, &y)) {
        *res = x < y ? -1 : x > y;
        return 1;
    }
    if (!num_parse(a->d, a->len, &A, digits) ||
        !num_parse(b->d, b->len, &B, digits))
        return 0;
    num_addsub(&R, &A, &B, 1, digits);
    *res = num_iszero(&R) ? 0 : (R.neg ? -1 : 1);
    return 1;
}

int rx_bool(Rx *rx, Str *s)
{
    long v;
    Num x;
    if (s->len == 1 && (s->d[0] == '0' || s->d[0] == '1')) return s->d[0] - '0';
    if (rx_getlong(s, &v) && (v == 0 || v == 1)) return (int)v;
    if (num_parse(s->d, s->len, &x, rx->fr->digits) && num_whole(&x, &v) && (v == 0 || v == 1))
        return (int)v;
    rx_error(rx, 46);
    return 0;
}

/* FORMAT(number, before, after): plain notation only */
Str *rx_format(Rx *rx, Str *s, long before, long after)
{
    Num x;
    char buf[NMAX * 3 + 64];
    char *b = buf;
    long i, intd, fracd;
    int digits = rx->fr->digits;
    if (!num_parse(s->d, s->len, &x, digits)) rx_error(rx, 18);
    if (after >= 0) {
        /* round to 'after' decimal places */
        if (-x.exp > after) {
            long keep = x.n - (-x.exp - after);
            if (keep <= 0) {
                /* value smaller than half the last place? */
                int up = (keep == 0 && x.d[x.n - 1] >= 5);
                x.n = 1; x.d[0] = (unsigned char)up; x.exp = -after;
                if (!up) x.neg = 0;
            } else num_round(&x, (int)keep);
            num_norm(&x);
        }
    }
    if (num_iszero(&x)) x.neg = 0;
    intd = x.n + x.exp;              /* digits before the point */
    if (intd < 1) intd = 1;
    fracd = x.exp < 0 ? -x.exp : 0;
    if (after < 0) after = fracd;
    if (before >= 0 && before < intd + (x.neg ? 1 : 0)) rx_error(rx, 18);
    if (before >= 0)
        for (i = intd + (x.neg ? 1 : 0); i < before; i++) *b++ = ' ';
    if (x.neg) *b++ = '-';
    for (i = intd - 1; i >= -after; i--) {
        long idx = i - x.exp;          /* digit index for place 10^i */
        int dg = (idx >= 0 && idx < x.n) ? x.d[idx] : 0;
        if (i == -1) *b++ = '.';
        *b++ = (char)('0' + dg);
        if (b - buf > (long)sizeof(buf) - 4) rx_error(rx, 18);
    }
    return str_new(rx, buf, (long)(b - buf));
}

Str *rx_trunc(Rx *rx, Str *s, long dec)
{
    Num x;
    long i, intd;
    char buf[NMAX * 3 + 64];
    char *b = buf;
    if (!num_parse(s->d, s->len, &x, rx->fr->digits)) rx_error(rx, 18);
    intd = x.n + x.exp;
    if (intd < 1) intd = 1;
    {
        int allz = 1;
        for (i = intd - 1; i >= -dec; i--) {
            long idx = i - x.exp;
            if (idx >= 0 && idx < x.n && x.d[idx]) allz = 0;
        }
        if (x.neg && !allz) *b++ = '-';
    }
    for (i = intd - 1; i >= -dec; i--) {
        long idx = i - x.exp;
        int dg = (idx >= 0 && idx < x.n) ? x.d[idx] : 0;
        if (i == -1) *b++ = '.';
        *b++ = (char)('0' + dg);
        if (b - buf > (long)sizeof(buf) - 4) rx_error(rx, 18);
    }
    return str_new(rx, buf, (long)(b - buf));
}

static unsigned long rnd_next(Rx *rx)
{
    rx->seed = rx->seed * 1103515245UL + 12345UL;
    return (rx->seed >> 8) & 0xffffffUL;
}

Str *rx_randu(Rx *rx)
{
    int digits = rx->fr->digits, i;
    char buf[RX_MAXDIGITS + 4];
    buf[0] = '0'; buf[1] = '.';
    for (i = 0; i < digits; i++) buf[2 + i] = (char)('0' + rnd_next(rx) % 10);
    i = digits + 2;
    while (i > 3 && buf[i - 1] == '0') i--;
    if (i == 3 && buf[2] == '0') return str_new(rx, "0", 1);
    return str_new(rx, buf, i);
}
