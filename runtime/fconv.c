/* fconv.c -- double と文字の間の変換。どちらも、正確な値から最後の桁まで正しく丸める (偶数丸め)。非正規化数も文字にはできる (計算に使うと 0) */
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
typedef union { double d; unsigned long u; } du;
/* v (正の有限) の10進の桁を全部 d へ。値は 0.d1d2d3... x 10^*pt。返り値は桁の数。0 なら 0 桁 */
static int digits(char *d, double v, int *pt)
{
    unsigned z[160], *a, *e, *p; int n, x, i, w = 40; du b = {v}; unsigned long m = b.u << 12 >> 12;      /* z[w-1] が1の位の組。1組は9桁 */
    x = b.u >> 52 & 2047; if (x) m |= 1ul << 52; else x = 1;
    x -= 1075; *pt = 1; if (!m) return 0;
    n = __builtin_ctzl(m); if (x < 0) { if (n > -x) n = -x; m >>= n; x += n; }                          /* 下の 0 を落とすと、割る回数が減る */
    e = z + w; a = e; do { *--a = m % 1000000000; m /= 1000000000; } while (m);
    while (x > 0) { int k = x > 29 ? 29 : x; unsigned long c = 0; for (p = e; p-- > a; ) { c += (unsigned long)*p << k; *p = c % 1000000000; c /= 1000000000; } if (c) *--a = c; x -= k; }
    while (x < 0) { int k = -x > 9 ? 9 : -x; unsigned c = 0, q = 1000000000 >> k; for (p = a; p < e; p++) { unsigned t = *p; *p = (t >> k) + c; c = (t & ((1u << k) - 1)) * q; } if (c) *e++ = c; while (a < e - 1 && !*a) a++; x += k; }
    n = 0; *pt = (z + w - a) * 9;
    for (p = a; p < e; p++) { unsigned t = *p; for (i = 8; i >= 0; i--) { d[n + i] = '0' + t % 10; t /= 10; } n += 9; }
    for (i = 0; d[i] == '0'; i++) ;
    *pt -= i; n -= i; memmove(d, d + i, n);
    while (d[n - 1] == '0') n--;
    return n;
}
static int cut(char *d, int n, int keep, int *pt)                         /* 上から keep 桁に丸める */
{
    int up;
    if (keep >= n) return n;
    if (keep < 0) return 0;
    up = d[keep] > '5' || (d[keep] == '5' && (keep + 1 < n || (keep && (d[keep - 1] & 1))));
    n = keep;
    if (up) { while (n && d[n - 1] == '9') n--; if (n) d[n - 1]++; else { d[n++] = '1'; ++*pt; } } else while (n && d[n - 1] == '0') n--;
    return n;
}
/* printf の f e g a。v は 0 以上か NaN。b は 720 バイトあれば足りる (prec は 400 まで)。返り値は長さ */
int __fmtf(char *b, double v, int prec, int conv, int alt)
{
    char d[1400], *p = b; int up = conv < 'a', c = conv | 32, n, pt, i, x, strip = 0;
    if (v != v) return strcpy(b, up ? "NAN" : "nan"), 3;
    if (v == __builtin_inf()) return strcpy(b, up ? "INF" : "inf"), 3;
    if (c == 'a') {
        du u = {v}; unsigned long m = u.u << 12 >> 12; const char *h = up ? "0123456789ABCDEF" : "0123456789abcdef"; x = u.u >> 52 & 2047;
        if (x) m |= 1ul << 52; else x = m ? 1 : 1023;
        x -= 1023;
        if (prec >= 0 && prec < 13) { int k = 52 - 4 * prec; unsigned long r = m & ((1ul << k) - 1), hf = 1ul << (k - 1); m >>= k; if (r > hf || (r == hf && (m & 1))) m++; m <<= k; }
        *p++ = '0'; *p++ = up ? 'X' : 'x'; *p++ = '0' + (m >> 52); m = m << 12;
        if (prec > 0 || alt || (prec < 0 && m)) { *p++ = '.'; for (i = 0; prec < 0 ? m != 0 : i < prec; i++) { *p++ = h[m >> 60]; m <<= 4; } }
        *p++ = up ? 'P' : 'p'; goto exp;
    }
    if (prec < 0) prec = 6;
    n = digits(d, v, &pt);
    if (c == 'g') {
        if (!prec) prec = 1;
        n = cut(d, n, prec, &pt); x = n ? pt - 1 : 0; strip = !alt;
        if (x < -4 || x >= prec) { c = 'e'; prec--; } else { c = 'f'; prec -= 1 + x; }
    } else n = cut(d, n, c == 'e' ? prec + 1 : pt + prec, &pt);
    if (!n) pt = 1;
    if (strip) { int m = c == 'e' ? n - 1 : n - pt; if (m < 0) m = 0; if (prec > m) prec = m; }
    if (c == 'e') { *p++ = n ? d[0] : '0'; if (prec > 0 || alt) *p++ = '.'; for (i = 1; i <= prec; i++) *p++ = i < n ? d[i] : '0'; x = pt - 1; *p++ = up ? 'E' : 'e'; }
    else {
        if (pt <= 0 || !n) *p++ = '0'; else for (i = 0; i < pt; i++) *p++ = i < n ? d[i] : '0';
        if (prec > 0 || alt) *p++ = '.';
        for (i = pt; i < pt + prec; i++) *p++ = n && i >= 0 && i < n ? d[i] : '0';
        return p - b;
    }
exp:
    *p++ = x < 0 ? '-' : '+'; if (x < 0) x = -x;
    if (c == 'e' && x < 10) *p++ = '0';
    { char t[8]; for (i = 0; i == 0 || x; x /= 10) t[i++] = '0' + x % 10; while (i) *p++ = t[--i]; }
    return p - b;
}

/* ---- 文字 → double */
typedef struct { unsigned w[140]; int n; } big;                           /* 下の桁から */
static void muladd(big *b, unsigned m, unsigned a) { unsigned long c = a; for (int i = 0; i < b->n; i++) { c += (unsigned long)b->w[i] * m; b->w[i] = c; c >>= 32; } if (c) b->w[b->n++] = c; }
static void mul10(big *b, int k) { for (; k >= 9; k -= 9) muladd(b, 1000000000, 0); while (k-- > 0) muladd(b, 10, 0); }
static int blen(const big *b) { return b->n ? 32 * b->n - __builtin_clz(b->w[b->n - 1]) : 0; }
static void shl(big *b, int s) { int q = s >> 5, r = s & 31; if (!b->n || !s) return; b->w[b->n] = 0; for (int i = b->n; i >= 0; i--) b->w[i + q] = b->w[i] << r | (r && i ? b->w[i - 1] >> (32 - r) : 0); memset(b->w, 0, q * 4); b->n += q + 1; if (!b->w[b->n - 1]) b->n--; }
static int cmpsub(big *a, const big *b)                                   /* a >= b なら引いて 1 */
{
    long c = 0; int i;
    if (a->n != b->n) { if (a->n < b->n) return 0; }
    else { for (i = a->n - 1; i >= 0 && a->w[i] == b->w[i]; i--) ; if (i >= 0 && a->w[i] < b->w[i]) return 0; }
    for (i = 0; i < a->n; i++) { c += (long)a->w[i] - (i < b->n ? b->w[i] : 0); a->w[i] = c; c >>= 32; }
    while (a->n && !a->w[a->n - 1]) a->n--;
    return 1;
}
static double make(unsigned long q, int st, long e)                       /* q x 2^e。st: q の下にまだ端数がある */
{
    int s; unsigned long r, h; du u;
    if (!q) return 0;
    s = __builtin_clzl(q); q <<= s; e -= s;                               /* 上端をそろえる: 値は 1.xxx * 2^(e+63) */
    if (e + 63 > 1023) { errno = ERANGE; return __builtin_inf(); }
    s = e + 63 < -1022 ? 11 - 1022 - (e + 63) : 11;                       /* 捨てるビットの数 */
    if (s > 64) { errno = ERANGE; return 0; }
    if (s == 64) { r = q; h = 1ul << 63; u.u = r > h || (r == h && st); }
    else { r = q & ((1ul << s) - 1); h = 1ul << (s - 1); u.u = q >> s; u.u += r > h || (r == h && (st || (u.u & 1))); }
    if (s == 11) u.u += (unsigned long)(e + 63 + 1022) << 52;             /* 上端の 1 が指数に足される */
    else errno = ERANGE;
    if (u.u >> 52 == 2047) errno = ERANGE;
    return u.d;
}
double strtod(const char *s0, char **end)
{
    static const double p10[] = { 1, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22 };
    const char *s = s0, *t; int neg = 0, dot = 0, any = 0, st = 0, nd = 0; unsigned long m = 0; long e = 0; double r;
    while (isspace((unsigned char)*s)) s++;
    if (*s == '-' || *s == '+') neg = *s++ == '-';
    if (!strncasecmp(s, "inf", 3)) { s += strncasecmp(s, "infinity", 8) ? 3 : 8; r = __builtin_inf(); goto done; }
    if (!strncasecmp(s, "nan", 3)) { s += 3; r = __builtin_nan(""); goto done; }
    if (*s == '0' && (s[1] | 32) == 'x' && (isxdigit((unsigned char)s[2]) || (s[2] == '.' && isxdigit((unsigned char)s[3])))) {
        for (s += 2;; s++) {
            if (*s == '.' && !dot) { dot = 1; continue; }
            if (!isxdigit((unsigned char)*s)) break;
            int d = isdigit((unsigned char)*s) ? *s - '0' : (*s | 32) - 'a' + 10;
            if (m >> 60) { st |= d != 0; e += dot ? 0 : 4; } else { m = m << 4 | d; e -= dot ? 4 : 0; }
        }
        if ((*s | 32) == 'p' && (isdigit((unsigned char)s[1]) || ((s[1] == '-' || s[1] == '+') && isdigit((unsigned char)s[2])))) { int en = s[1] == '-'; long x = 0; for (s += 1 + (s[1] == '-' || s[1] == '+'); isdigit((unsigned char)*s); s++) if (x < 100000000) x = x * 10 + *s - '0'; e += en ? -x : x; }
        r = make(m, st, e); goto done;
    }
    for (t = s;; s++) {                                                   /* t から s までが桁と点 */
        if (*s == '.' && !dot) { dot = 1; continue; }
        if (!isdigit((unsigned char)*s)) break;
        any = 1; if (dot) e--;
        if (nd || *s != '0') { if (nd < 19) m = m * 10 + *s - '0'; nd++; }
    }
    if (!any) { if (end) *end = (char *)s0; return 0; }
    const char *tail = s;
    if ((*s | 32) == 'e' && (isdigit((unsigned char)s[1]) || ((s[1] == '-' || s[1] == '+') && isdigit((unsigned char)s[2])))) { int en = s[1] == '-'; long x = 0; for (s += 1 + (s[1] == '-' || s[1] == '+'); isdigit((unsigned char)*s); s++) if (x < 100000000) x = x * 10 + *s - '0'; e += en ? -x : x; }
    if (!nd) { r = 0; goto done; }
    if (nd <= 19 && m <= 1ul << 53 && e >= -22 && e <= 22) { r = e < 0 ? m / p10[-e] : m * p10[e]; goto done; }          /* どちらもぴったりの数なので、丸めは1回だけ */
    if (nd + e > 310) { errno = ERANGE; r = __builtin_inf(); goto done; }
    if (nd + e < -330) { errno = ERANGE; r = 0; goto done; }
    {   /* 正確な分数 a / b にして、商を64桁だす */
        big a, b; int k = 0, sh, i; unsigned long q = 0; a.n = b.n = 0;
        for (; t < tail; t++) if (*t != '.' && (k || *t != '0')) { if (k < 800) muladd(&a, 10, *t - '0'); else if (*t != '0') st = 1; k++; }
        if (k > 800) { e += k - 800; if (st) { muladd(&a, 10, 1); e--; } }       /* 801桁目から先は、0 かどうかだけが答えに効く */
        b.w[0] = 1; b.n = 1; if (e > 0) mul10(&a, e); else mul10(&b, -e);
        sh = blen(&b) - blen(&a) + 1;                                      /* a * 2^sh / b を 1〜4 に */
        if (sh > 0) shl(&a, sh); else shl(&b, -sh);
        if (cmpsub(&a, &b)) { q = 1; if (cmpsub(&a, &b)) { q = 2; if (cmpsub(&a, &b)) q = 3; } }
        for (i = 0; i < 62; i++) { shl(&a, 1); q = q << 1 | cmpsub(&a, &b); }
        r = make(q, a.n != 0, -62l - sh);
    }
done:
    if (end) *end = (char *)s;
    return neg ? -r : r;
}
float strtof(const char *s, char **e) { return strtod(s, e); }            /* 丸めが2回になるので、まれに最後の桁が違う */
double atof(const char *s) { return strtod(s, 0); }
