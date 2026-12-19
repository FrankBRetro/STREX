/*
 * STREX - rxmem.c: tracked allocator and counted strings.
 * Copyright (c) 2026 Francis C Bullen. MIT licence.
 *
 * Every block belongs to one program (Rx).  rx_freeall() releases the
 * lot when the program ends, so error unwinding can never leak memory
 * beyond the life of the script.
 */
#include <stdlib.h>
#include <string.h>
#include "rexx.h"

void *rx_alloc(Rx *rx, long n)
{
    Blk *b;
    if (n < 0) n = 0;
    if (rx->limit && rx->used + n > rx->limit) {
        /* allow 16 KB of headroom so the error can be reported or
         * trapped; a second overrun ends the program */
        rx->limit = rx->used + n + 16384L;
        rx_error(rx, 3);
    }
    b = (Blk *)malloc(sizeof(Blk) + (size_t)n);
    if (!b) rx_error(rx, 3);
    b->size = n;
    b->prev = 0;
    b->next = rx->blocks;
    if (rx->blocks) rx->blocks->prev = b;
    rx->blocks = b;
    rx->used += n;
    if (rx->used > rx->peak) rx->peak = rx->used;
    return (void *)(b + 1);
}

void rx_free(Rx *rx, void *p)
{
    Blk *b;
    if (!p) return;
    b = (Blk *)p - 1;
    if (b->prev) b->prev->next = b->next; else rx->blocks = b->next;
    if (b->next) b->next->prev = b->prev;
    rx->used -= b->size;
    free(b);
}

void *rx_realloc(Rx *rx, void *p, long n)
{
    void *q;
    long old;
    if (!p) return rx_alloc(rx, n);
    old = ((Blk *)p - 1)->size;
    q = rx_alloc(rx, n);
    memcpy(q, p, (size_t)(old < n ? old : n));
    rx_free(rx, p);
    return q;
}

void rx_freeall(Rx *rx)
{
    Blk *b = rx->blocks, *n;
    while (b) { n = b->next; free(b); b = n; }
    rx->blocks = 0;
    rx->used = 0;
}

Str *str_alloc(Rx *rx, long len)
{
    Str *s = (Str *)rx_alloc(rx, (long)offsetof(Str, d) + len + 1);
    s->len = len;
    s->ref = 1;
    s->d[len] = 0;
    return s;
}

Str *str_new(Rx *rx, const char *p, long len)
{
    Str *s = str_alloc(rx, len);
    if (len) memcpy(s->d, p, (size_t)len);
    return s;
}

Str *str_cstr(Rx *rx, const char *p)
{
    return str_new(rx, p, (long)strlen(p));
}

long rx_ltoa(long v, char *buf)
{
    char tmp[16];
    int i = 0, n = 0;
    unsigned long u;
    if (v < 0) { buf[n++] = '-'; u = (unsigned long)(-(v + 1)) + 1; }
    else u = (unsigned long)v;
    do { tmp[i++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (i) buf[n++] = tmp[--i];
    buf[n] = 0;
    return n;
}

Str *str_long(Rx *rx, long v)
{
    char b[16];
    long n = rx_ltoa(v, b);
    return str_new(rx, b, n);
}

Str *str_ref(Str *s)
{
    if (s) s->ref++;
    return s;
}

void str_unref(Rx *rx, Str *s)
{
    if (s && --s->ref <= 0) rx_free(rx, s);
}

Str *str_cat(Rx *rx, Str *a, Str *b, int blank)
{
    Str *s = str_alloc(rx, a->len + b->len + (blank ? 1 : 0));
    char *p = s->d;
    memcpy(p, a->d, (size_t)a->len); p += a->len;
    if (blank) *p++ = ' ';
    memcpy(p, b->d, (size_t)b->len);
    return s;
}

Str *str_upper(Rx *rx, Str *s)
{
    Str *r = str_new(rx, s->d, s->len);
    long i;
    for (i = 0; i < r->len; i++)
        if (r->d[i] >= 'a' && r->d[i] <= 'z') r->d[i] -= 32;
    return r;
}

int str_eqc(Str *s, const char *c)
{
    long n = (long)strlen(c);
    return s->len == n && memcmp(s->d, c, (size_t)n) == 0;
}
