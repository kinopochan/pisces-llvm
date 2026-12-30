/* scan.c -- sscanf / fscanf (d i u x o c s [ n %。幅と * と h l ll。小数はない) と、ファイルに書けない機械としての返事 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <pisces.h>
#include "file.h"
typedef struct { const char *s; FILE *f; int n; } in;
static int get(in *i) { int c = i->f ? fgetc(i->f) : *i->s ? (unsigned char)*i->s++ : EOF; if (c != EOF) i->n++; return c; }
static void back(in *i, int c) { if (c == EOF) return; i->n--; if (i->f) ungetc(c, i->f); else i->s--; }
static int scan(in *i, const char *f, va_list a)
{
    int done = 0, c;
    for (; *f; f++) {
        int skip = 0, w = 0, sz = 4;
        if (isspace((unsigned char)*f)) { while (isspace(c = get(i))) ; back(i, c); continue; }
        if (*f != '%') { if ((c = get(i)) != (unsigned char)*f) { back(i, c); return done || c != EOF ? done : EOF; } continue; }
        f++;
        if (*f == '*') skip = 1, f++;
        while (isdigit((unsigned char)*f)) w = w * 10 + *f++ - '0';
        for (; *f == 'h' || *f == 'l' || *f == 'z'; f++) sz = *f == 'h' ? sz / 2 : 8;
        if (*f == 'n') { *va_arg(a, int *) = i->n; continue; }
        if (*f != 'c' && *f != '[') { while (isspace(c = get(i))) ; back(i, c); }
        c = get(i);
        if (c == EOF) return done ? done : EOF;
        if (*f == '%') { if (c != '%') { back(i, c); return done; } continue; }
        if (*f == 'c' || *f == 's' || *f == '[') {
            char *p = skip ? 0 : va_arg(a, char *); int k = 0, not = 0; unsigned char set[256];
            if (*f == '[') {
                const char *b; memset(set, 0, 256);
                if (*++f == '^') not = 1, f++;
                for (b = f; *f && (*f != ']' || f == b); f++)
                    if (*f == '-' && f > b && f[1] && f[1] != ']') { for (int x = (unsigned char)f[-1]; x <= (unsigned char)f[1]; x++) set[x] = 1; } else set[(unsigned char)*f] = 1;
                if (!w) w = 1 << 30;
                for (; c != EOF && set[c] != not && k < w; c = get(i)) { if (p) p[k] = c; k++; }
            } else if (*f == 'c') { if (!w) w = 1; for (; c != EOF && k < w; c = get(i)) { if (p) p[k] = c; k++; } if (k < w) return done; }
            else { if (!w) w = 1 << 30; for (; c != EOF && !isspace(c) && k < w; c = get(i)) { if (p) p[k] = c; k++; } }
            back(i, c);
            if (!k) return done;
            if (p) { if (sz && *f != 'c') p[k] = 0; done++; }
            continue;
        }
        {
            int base = *f == 'x' || *f == 'X' || *f == 'p' ? 16 : *f == 'o' ? 8 : *f == 'i' ? 0 : 10, neg = 0, k = 0; unsigned long v = 0;
            if (!w) w = 1 << 30;
            if (c == '-' || c == '+') { neg = c == '-'; c = get(i); w--; }
            if (c == '0' && (base == 0 || base == 16) && w > 1) {
                k = 1; c = get(i); w--;
                if (c == 'x' || c == 'X') { base = 16; k = 0; c = get(i); w--; } else if (!base) base = 8;
            } else if (!base) base = 10;
            for (; w > 0 && c != EOF; c = get(i), w--) {
                int d = isdigit(c) ? c - '0' : isalpha(c) ? (c | 32) - 'a' + 10 : 99;
                if (d >= base) break;
                v = v * base + d; k = 1;
            }
            back(i, c);
            if (!k) return done;
            if (neg) v = -v;
            if (!skip) { void *p = va_arg(a, void *); if (sz == 8) *(long *)p = v; else if (sz == 4) *(int *)p = v; else if (sz == 2) *(short *)p = v; else *(char *)p = v; done++; }
        }
    }
    return done;
}
int vsscanf(const char *s, const char *f, va_list a) { in i = {s, 0, 0}; return scan(&i, f, a); }
int sscanf(const char *s, const char *f, ...) { va_list a; int r; va_start(a, f); r = vsscanf(s, f, a); va_end(a); return r; }
int fscanf(FILE *x, const char *f, ...) { in i = {0, x, 0}; va_list a; int r; va_start(a, f); r = scan(&i, f, a); va_end(a); return r; }

/* ---- 環境変数もほかのプログラムもない */
int isatty(int fd) { return fd < 3; }
int fileno(FILE *f) { return f->fd; }
char *getenv(const char *n) { return 0; }
int system(const char *c) { return -1; }
int usleep(unsigned us) { unsigned long t = IO_CYCLES; while (IO_CYCLES - t < us * 250ul) ; return 0; }
unsigned sleep(unsigned s) { while (s--) usleep(1000000); return 0; }
