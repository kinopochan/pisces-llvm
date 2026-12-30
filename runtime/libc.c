/* libc.c -- Pisces の小さな C ライブラリ */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <pisces.h>
int errno;
#include "file.h"
static FILE f0 = {0, .un = -1}, f1 = {1}, f2 = {2};
FILE *stdin = &f0, *stdout = &f1, *stderr = &f2;

/* ---- 文字を出す ---- */
int putchar(int c) { IO_PUTC = (unsigned char)c; return (unsigned char)c; }
/* ファイルの口は nofile.c */
static size_t rof(FILE *f) { f->err = 1; errno = 9; return 0; }                         /* 読むだけのファイルに書いた (EBADF) */
int fputc(int c, FILE *f) { unsigned char b = c; return f->fd < 3 ? putchar(c) : (f->put ? f->put(f, &b, 1) : rof(f)) ? b : EOF; }
int putc(int c, FILE *f) { return fputc(c, f); }
int fputs(const char *s, FILE *f) { if (f->fd > 2) { size_t n = strlen(s); return !n || (f->put ? f->put(f, s, n) : rof(f)) == n ? 0 : EOF; } while (*s) putchar(*s++); return 0; }
int puts(const char *s) { fputs(s, stdout); putchar('\n'); return 0; }
int fflush(FILE *f) { return f && f->fd > 2 && f->put && !f->put(f, 0, 0) ? EOF : 0; }
size_t fwrite(const void *p, size_t s, size_t n, FILE *f) { const char *q = p; size_t i; if (!s || !n) return 0; if (f->fd > 2) return f->put ? f->put(f, p, s * n) / s : rof(f); for (i = 0; i < s * n; i++) putchar(q[i]); return n; }

/* ---- printf ---- */
typedef struct { char *p; size_t n, max; FILE *con; } out;
static void oc(out *o, int c) { if (o->con) fputc(c, o->con); else if (o->n + 1 < o->max) o->p[o->n] = c; o->n++; }
static char *utoa(char *e, unsigned long v, unsigned base, int up) { const char *d = up ? "0123456789ABCDEF" : "0123456789abcdef"; do *--e = d[v % base]; while (v /= base); return e; }
int __fmtf(char *, double, int, int, int);                                /* fconv.c */
static int fmt(out *o, const char *f, va_list ap)
{
    char buf[720];
    for (; *f; f++) {
        int left = 0, zero = 0, plus = 0, sp = 0, alt = 0, width = 0, prec = -1, l = 0, n, pre = 0; char sign[4], *s; 
        if (*f != '%') { oc(o, *f); continue; }
        for (f++;; f++) { if (*f == '-') left = 1; else if (*f == '0') zero = 1; else if (*f == '+') plus = 1; else if (*f == ' ') sp = 1; else if (*f == '#') alt = 1; else break; }
        if (*f == '*') { width = va_arg(ap, int); if (width < 0) { left = 1; width = -width; } f++; } else while (isdigit(*f)) width = width * 10 + *f++ - '0';
        if (*f == '.') { prec = 0; f++; if (*f == '*') { prec = va_arg(ap, int); f++; } else while (isdigit(*f)) prec = prec * 10 + *f++ - '0'; }
        for (;; f++) { if (*f == 'l' || *f == 'z' || *f == 't' || *f == 'j' || *f == 'L') l++; else if (*f == 'h') l--; else break; }
        switch (*f) {
        case 'd': case 'i': { long v = l > 0 ? va_arg(ap, long) : va_arg(ap, int); unsigned long u; if (l == -1) v = (short)v; else if (l < -1) v = (signed char)v; u = v; if (v < 0) { sign[pre++] = '-'; u = -u; } else if (plus) sign[pre++] = '+'; else if (sp) sign[pre++] = ' '; s = utoa(buf + 100, u, 10, 0); if (!u && !prec) s++; n = buf + 100 - s; goto num; }
        case 'u': case 'x': case 'X': case 'o': case 'p': {
            unsigned long u; unsigned b = *f == 'u' ? 10 : *f == 'o' ? 8 : 16; if (*f == 'p') { l = 1; alt = 1; } u = l > 0 ? va_arg(ap, unsigned long) : va_arg(ap, unsigned); if (l == -1) u = (unsigned short)u; else if (l < -1) u = (unsigned char)u;
            s = utoa(buf + 100, u, b, *f == 'X'); if (!u && !prec) s++; if (alt && b == 16 && u) { sign[pre++] = '0'; sign[pre++] = *f == 'X' ? 'X' : 'x'; } if (alt && b == 8 && *s != '0') *--s = '0'; n = buf + 100 - s; }
        num: if (prec >= 0) { zero = 0; while (n < prec && n < 100) { *--s = '0'; n++; } } break;
        case 'c': buf[0] = va_arg(ap, int); s = buf; n = 1; zero = 0; break;
        case 's': s = va_arg(ap, char *); if (!s) s = "(null)"; n = prec >= 0 ? strnlen(s, prec) : strlen(s); zero = 0; break;
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': { double v = va_arg(ap, double); if (__builtin_signbit(v)) { sign[pre++] = '-'; v = -v; } else if (plus) sign[pre++] = '+'; else if (sp) sign[pre++] = ' '; n = __fmtf(buf, v, prec > 400 ? 400 : prec, *f, alt); s = buf; if (!isdigit(*s)) zero = 0; if ((*f | 32) == 'a' && isdigit(*s)) { sign[pre++] = '0'; sign[pre++] = s[1]; s += 2; n -= 2; } break; }
        case '%': s = "%"; n = 1; break;
        default: s = (char *)f; n = 1; break;
        }
        width -= n + pre;
        if (!left && !zero) while (width-- > 0) oc(o, ' ');
        { int i; for (i = 0; i < pre; i++) oc(o, sign[i]); }
        if (!left && zero) while (width-- > 0) oc(o, '0');
        while (n--) oc(o, *s++);
        while (width-- > 0) oc(o, ' ');
    }
    if (!o->con && o->max) o->p[o->n < o->max ? o->n : o->max - 1] = 0;
    return o->n;
}
int vfprintf(FILE *x, const char *f, va_list a) { out o = {0, 0, 0, x}; return fmt(&o, f, a); }
int vprintf(const char *f, va_list a) { return vfprintf(stdout, f, a); }
int vsnprintf(char *b, size_t n, const char *f, va_list a) { out o = {b, 0, n, 0}; return fmt(&o, f, a); }
int vsprintf(char *b, const char *f, va_list a) { return vsnprintf(b, ~0ul >> 1, f, a); }
#define VA(call) va_list a; int r; va_start(a, f); r = call; va_end(a); return r
int printf(const char *f, ...) { VA(vprintf(f, a)); }
int fprintf(FILE *x, const char *f, ...) { VA(vfprintf(x, f, a)); }
int sprintf(char *b, const char *f, ...) { VA(vsprintf(b, f, a)); }
int snprintf(char *b, size_t n, const char *f, ...) { VA(vsnprintf(b, n, f, a)); }

/* ---- 終わり、メモリ ---- */
static void (*fini[32])(void); static int nfini;
int atexit(void (*f)(void)) { if (nfini == 32) return -1; fini[nfini++] = f; return 0; }
void exit(int c) { while (nfini) fini[--nfini](); _exit(c); }
void abort(void) { _exit(134); }

/* ---- 文字列 ---- */
typedef uint8_t v16 __attribute__((vector_size(16), may_alias));                       /* 16バイト境界 */
void *memcpy(void *d, const void *s, size_t n)
{
    unsigned char *a = d; const unsigned char *b = s;
    if (n >= 32) {
        for (; (uintptr_t)a & 15; n--) *a++ = *b++;
        if (!((uintptr_t)b & 15)) {
            for (; n >= 128; n -= 128, a += 128, b += 128) {
                const v16 *s = (const v16 *)b; v16 *d = (v16 *)a, r0 = s[0], r1 = s[1], r2 = s[2], r3 = s[3], r4 = s[4], r5 = s[5], r6 = s[6], r7 = s[7];
                d[0] = r0; d[1] = r1; d[2] = r2; d[3] = r3; d[4] = r4; d[5] = r5; d[6] = r6; d[7] = r7;
            }
            for (; n >= 16; n -= 16, a += 16, b += 16) *(v16 *)a = *(v16 *)b;
        } else {                                                                        /* 揃った行を1回ずつ読み、前の行とつなぐ。書く前に先の行を読むが、memmove (d < s) で重なっていても、まだ書いていない所だけ */
            const v16 *s = (const v16 *)((uintptr_t)b & ~15ul); v16 r0 = *s++, k = (v16){0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15} + (uint8_t)((uintptr_t)b & 15);
            for (; n >= 64; n -= 64, a += 64, b += 64, s += 4) {
                v16 *d = (v16 *)a, r1 = s[0], r2 = s[1], r3 = s[2], r4 = s[3]; r0 = shuf2(r0, r1, k); r1 = shuf2(r1, r2, k); r2 = shuf2(r2, r3, k); r3 = shuf2(r3, r4, k);
                d[0] = r0; d[1] = r1; d[2] = r2; d[3] = r3; r0 = r4;
            }
            for (; n >= 16; n -= 16, a += 16, b += 16) { v16 r1 = *s++; *(v16 *)a = shuf2(r0, r1, k); r0 = r1; }
        }
    }
    while (n--) *a++ = *b++;
    return d;
}
void *mempcpy(void *d, const void *s, size_t n) { return (char *)memcpy(d, s, n) + n; }
void *memmove(void *d, const void *s, size_t n) { unsigned char *a = d; const unsigned char *b = s; if (a - b >= n) return memcpy(d, s, n); while (n--) a[n] = b[n]; return d; }
void *memset(void *d, int c, size_t n)
{
    unsigned char *a = d;
    if (n >= 32) {
        v16 v = (v16){0} + (uint8_t)c;
        for (; (uintptr_t)a & 15; n--) *a++ = c;
        for (; n >= 64; n -= 64, a += 64) { ((v16 *)a)[0] = v; ((v16 *)a)[1] = v; ((v16 *)a)[2] = v; ((v16 *)a)[3] = v; }
        for (; n >= 16; n -= 16, a += 16) *(v16 *)a = v;
    }
    while (n--) *a++ = c;
    return d;
}
int memcmp(const void *a, const void *b, size_t n) { const unsigned char *p = a, *q = b; for (; n; n--, p++, q++) if (*p != *q) return *p - *q; return 0; }
void *memchr(const void *s, int c, size_t n) { const unsigned char *p = s; for (; n; n--, p++) if (*p == (unsigned char)c) return (void *)p; return 0; }
size_t strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
size_t strnlen(const char *s, size_t n) { size_t i = 0; while (i < n && s[i]) i++; return i; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (unsigned char)*a - (unsigned char)*b; }
int strncmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { if (*a != *b) return (unsigned char)*a - (unsigned char)*b; if (!*a) break; } return 0; }
char *stpcpy(char *d, const char *s) { while ((*d = *s++)) d++; return d; }
char *strcpy(char *d, const char *s) { stpcpy(d, s); return d; }
char *strncpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
char *strcat(char *d, const char *s) { stpcpy(d + strlen(d), s); return d; }
char *strncat(char *d, const char *s, size_t n) { char *p = d + strlen(d); while (n-- && *s) *p++ = *s++; *p = 0; return d; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
char *strrchr(const char *s, int c) { const char *r = 0; for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char *)r; } }
char *strstr(const char *a, const char *b) { size_t n = strlen(b); for (;; a++) { if (!strncmp(a, b, n)) return (char *)a; if (!*a) return 0; } }
size_t strspn(const char *s, const char *k) { size_t i = 0; while (s[i] && strchr(k, s[i])) i++; return i; }
size_t strcspn(const char *s, const char *k) { size_t i = 0; while (s[i] && !strchr(k, s[i])) i++; return i; }
char *strpbrk(const char *s, const char *k) { s += strcspn(s, k); return *s ? (char *)s : 0; }
char *strdup(const char *s) { size_t n = strlen(s) + 1; char *p = malloc(n); return p ? memcpy(p, s, n) : 0; }
char *index(const char *s, int c) { return strchr(s, c); }
char *rindex(const char *s, int c) { return strrchr(s, c); }
void bzero(void *d, size_t n) { memset(d, 0, n); }
void bcopy(const void *s, void *d, size_t n) { memmove(d, s, n); }
int bcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }

/* ---- 字の種類、数 ---- */
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isalpha(int c) { return isupper(c) || islower(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
int isprint(int c) { return c >= 32 && c < 127; }
int isxdigit(int c) { return isdigit(c) || ((c | 32) >= 'a' && (c | 32) <= 'f'); }
int ispunct(int c) { return isprint(c) && c != ' ' && !isalnum(c); }
int isgraph(int c) { return c > 32 && c < 127; }
int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
int toupper(int c) { return islower(c) ? c - 32 : c; }
int tolower(int c) { return isupper(c) ? c + 32 : c; }
int abs(int v) { return v < 0 ? -v : v; }
long labs(long v) { return v < 0 ? -v : v; }
long long llabs(long long v) { return v < 0 ? -v : v; }
__attribute__((weak)) int ffs(int v) { return v ? __builtin_ctz(v) + 1 : 0; }
int ffsl(long v) { return v ? __builtin_ctzl(v) + 1 : 0; }
int ffsll(long long v) { return v ? __builtin_ctzll(v) + 1 : 0; }
unsigned long strtoul(const char *s, char **e, int b)
{
    unsigned long v = 0; int neg = 0; const char *t = s;
    while (isspace(*s)) s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    if ((!b || b == 16) && *s == '0' && (s[1] | 32) == 'x') { s += 2; b = 16; } else if (!b) b = *s == '0' ? 8 : 10;
    for (;; s++) { int d = isdigit(*s) ? *s - '0' : isalpha(*s) ? (*s | 32) - 'a' + 10 : 99; if (d >= b) break; v = v * b + d; t = s + 1; }
    if (e) *e = (char *)t;
    return neg ? -v : v;
}
long strtol(const char *s, char **e, int b) { return strtoul(s, e, b); }
long long strtoll(const char *s, char **e, int b) { return strtoul(s, e, b); }
unsigned long long strtoull(const char *s, char **e, int b) { return strtoul(s, e, b); }
long atol(const char *s) { return strtoul(s, 0, 10); }
int atoi(const char *s) { return strtoul(s, 0, 10); }
static uint64_t seed = 1; int rand(void) { seed = seed * 6364136223846793005ul + 1442695040888963407ul; return seed >> 33; } void srand(unsigned s) { seed = s; }
void qsort(void *b, size_t n, size_t w, int (*f)(const void *, const void *))
{
    char *a = b; size_t gap, i, j, k;                    /* シェルソート */
    for (gap = n / 2; gap; gap /= 2) for (i = gap; i < n; i++) for (j = i; j >= gap && f(a + (j - gap) * w, a + j * w) > 0; j -= gap) for (k = 0; k < w; k++) { char c = a[(j - gap) * w + k]; a[(j - gap) * w + k] = a[j * w + k]; a[j * w + k] = c; }
}

/* ---- 小数 (ソフト) ---- */
typedef union { double d; uint64_t u; } du;
double fabs(double v) { du x = {v}; x.u &= ~0ul >> 1; return x.d; }
float fabsf(float v) { return __builtin_fabsf(v); }
double copysign(double a, double b) { du x = {a}, y = {b}; x.u = (x.u & ~0ul >> 1) | (y.u & 1ul << 63); return x.d; }
double trunc(double v) { return __builtin_trunc(v); }
double floor(double v) { return __builtin_floor(v); }
double ceil(double v) { return __builtin_ceil(v); }
float floorf(float v) { return __builtin_floorf(v); }
float ceilf(float v) { return __builtin_ceilf(v); }
float truncf(float v) { return __builtin_truncf(v); }
double sqrt(double v) { return __builtin_sqrt(v); }
float sqrtf(float v) { return __builtin_sqrtf(v); }
double fmax(double a, double b) { return a != a ? b : b != b ? a : a > b ? a : b; }
double fmin(double a, double b) { return a != a ? b : b != b ? a : a < b ? a : b; }
float fmaxf(float a, float b) { return __builtin_fmaxf(a, b); }
float fminf(float a, float b) { return __builtin_fminf(a, b); }
int ilogb(double v) { du x = {v}; int e = x.u >> 52 & 2047; if (v == 0) return -0x7fffffff - 1; if (e == 2047) return 0x7fffffff; if (e) return e - 1023; return -1011 - __builtin_clzl(x.u << 1 >> 1); }     /* 非正規化数 */
int ilogbl(long double v) { return ilogb(v); }

/* ---- float の三角関数。pi/2 ごとに折って、-pi/4..pi/4 の多項式。|v| が 1万くらいまで、誤差は最後の1〜2桁 */
static float trig(float v, int k)
{
    float n = __builtin_rintf(v * 0.63661977f), x = __builtin_fmaf(n, -7.54978942e-08f, __builtin_fmaf(n, -1.57079625f, v)), z = x * x, r;
    k += (int)n;
    if (k & 1) r = __builtin_fmaf(z, __builtin_fmaf(z, __builtin_fmaf(z, __builtin_fmaf(z, 2.44331571e-5f, -1.38873163e-3f), 4.16666456e-2f), -0.5f), 1.0f);
    else r = __builtin_fmaf(x * z, __builtin_fmaf(z, __builtin_fmaf(z, -1.95152959e-4f, 8.33216087e-3f), -1.66666546e-1f), x);
    return k & 2 ? -r : r;
}
float sinf(float v) { return v == 0 ? v : trig(v, 0); }                    /* -0 は -0 のまま */
float cosf(float v) { return trig(v, 1); }
float tanf(float v) { return v == 0 ? v : trig(v, 0) / trig(v, 1); }
char *strtok(char *s, const char *d) { static char *p; if (!s) s = p; if (!s) return 0; s += strspn(s, d); if (!*s) return p = 0; p = s + strcspn(s, d); if (*p) *p++ = 0; else p = 0; return s; }
int strncasecmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b); if (x != y) return x - y; if (!x) break; } return 0; }
int strcasecmp(const char *a, const char *b) { return strncasecmp(a, b, ~0ul); }
