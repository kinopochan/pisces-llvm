/* cstd.c -- 時刻、エラーの言葉、使い捨てのファイル、形だけの signal と locale */
#include <errno.h>
#include <locale.h>
#include <pisces.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "file.h"
char *strerror(int e)
{
    static char b[24];
    switch (e) { case 0: return "Success"; case ENOENT: return "No such file or directory"; case EIO: return "Input/output error"; case ENOMEM: return "Cannot allocate memory"; case EACCES: return "Permission denied"; case EEXIST: return "File exists";
    case EISDIR: return "Is a directory"; case EINVAL: return "Invalid argument"; case ENOSPC: return "No space left on device"; case EROFS: return "Read-only file system"; case EDOM: return "Numerical argument out of domain"; case ERANGE: return "Numerical result out of range"; case 9: return "Bad file descriptor"; }
    sprintf(b, "Unknown error %d", e); return b;
}
void perror(const char *s) { fprintf(stderr, "%s%s%s\n", s ? s : "", s && *s ? ": " : "", strerror(errno)); }
int strcoll(const char *a, const char *b) { return strcmp(a, b); }
/* ---- 時刻 */
time_t __time0 = 1767225600;                                              /* 2026-01-01 */
clock_t clock(void) { return IO_CYCLES / 250; }
time_t time(time_t *t) { time_t v = __time0 + IO_CYCLES / 250000000; if (t) *t = v; return v; }
double difftime(time_t a, time_t b) { return a - b; }
static long fdiv(long a, long b) { long q = a / b; return a % b < 0 ? q - 1 : q; }
static long days(long y, int m) { y -= m < 2; long e = fdiv(y, 400), r = y - e * 400; int d = (153 * ((m + 10) % 12) + 2) / 5; return e * 146097 + r * 365 + r / 4 - r / 100 + d - 719468; }     /* y 年 (m+1) 月 1 日まで、1970年から何日 */
struct tm *gmtime_r(const time_t *t, struct tm *r)
{
    long d = fdiv(*t, 86400), s = *t - d * 86400, z = d + 719468, e = fdiv(z, 146097), o = z - e * 146097, y = (o - o / 1460 + o / 36524 - o / 146096) / 365, p = o - (365 * y + y / 4 - y / 100), m = (5 * p + 2) / 153;
    y += e * 400 + (m >= 10); if (y - 1900 != (int)(y - 1900)) { errno = 75; return 0; }
    r->tm_mday = p - (153 * m + 2) / 5 + 1; r->tm_mon = (m + 2) % 12; r->tm_year = y - 1900; r->tm_hour = s / 3600; r->tm_min = s / 60 % 60; r->tm_sec = s % 60;
    r->tm_wday = (d % 7 + 11) % 7; r->tm_yday = d - days(y, 0); r->tm_isdst = 0; return r;
}
static struct tm tb;
struct tm *gmtime(const time_t *t) { return gmtime_r(t, &tb); }
struct tm *localtime_r(const time_t *t, struct tm *r) { return gmtime_r(t, r); }
struct tm *localtime(const time_t *t) { return gmtime_r(t, &tb); }
time_t mktime(struct tm *r)                                               /* 範囲の外の値 (13月、-1日など) も受けて、直して返す */
{
    long m = r->tm_mon, y = r->tm_year + 1900l + fdiv(m, 12); time_t t; m -= fdiv(m, 12) * 12;
    t = (days(y, m) + r->tm_mday - 1) * 86400 + r->tm_hour * 3600l + r->tm_min * 60l + r->tm_sec;
    return gmtime_r(&t, r) ? t : -1;
}
static const char DN[7][10] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char MN[12][10] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
static int iso(const struct tm *t, long *y)                               /* ISO の週番号 */
{
    int w = (t->tm_yday + 10 - (t->tm_wday + 6) % 7) / 7; *y = t->tm_year + 1900l;
#define LEAP(y) ((y) % 4 == 0 && ((y) % 100 || (y) % 400 == 0))
#define WEEKS(y) (((days(y, 0) % 7 + 11) % 7 == 4 || (days((y) + 1, 0) - 1 + 7000000) % 7 == 0) ? 53 : 52)
    if (w < 1) { --*y; return WEEKS(*y); }
    if (w > WEEKS(*y)) { ++*y; return 1; }
    return w;
}
size_t strftime(char *b, size_t max, const char *f, const struct tm *t)
{
    size_t n = 0; char s[64]; long y; int h = t->tm_hour % 12 ? t->tm_hour % 12 : 12;
    for (; *f; f++) {
        const char *p = s;
        if (*f != '%') { s[0] = *f; s[1] = 0; }
        else {
            if (*++f == 'E' || *f == 'O') f++;
            switch (*f) {
            case 'a': sprintf(s, "%.3s", DN[t->tm_wday % 7]); break; case 'A': p = DN[t->tm_wday % 7]; break;
            case 'b': case 'h': sprintf(s, "%.3s", MN[t->tm_mon % 12]); break; case 'B': p = MN[t->tm_mon % 12]; break;
            case 'c': strftime(s, 64, "%a %b %e %H:%M:%S %Y", t); break; case 'x': case 'D': strftime(s, 64, "%m/%d/%y", t); break; case 'X': case 'T': strftime(s, 64, "%H:%M:%S", t); break;
            case 'F': strftime(s, 64, "%Y-%m-%d", t); break; case 'R': strftime(s, 64, "%H:%M", t); break; case 'r': strftime(s, 64, "%I:%M:%S %p", t); break;
            case 'C': sprintf(s, "%02ld", fdiv(t->tm_year + 1900l, 100)); break; case 'Y': sprintf(s, "%ld", t->tm_year + 1900l); break; case 'y': y = (t->tm_year + 1900l) % 100; sprintf(s, "%02ld", y < 0 ? -y : y); break;
            case 'd': sprintf(s, "%02d", t->tm_mday); break; case 'e': sprintf(s, "%2d", t->tm_mday); break; case 'H': sprintf(s, "%02d", t->tm_hour); break; case 'I': sprintf(s, "%02d", h); break; case 'M': sprintf(s, "%02d", t->tm_min); break;
            case 'S': sprintf(s, "%02d", t->tm_sec); break; case 'm': sprintf(s, "%02d", t->tm_mon + 1); break; case 'j': sprintf(s, "%03d", t->tm_yday + 1); break; case 'p': p = t->tm_hour < 12 ? "AM" : "PM"; break;
            case 'u': sprintf(s, "%d", t->tm_wday ? t->tm_wday : 7); break; case 'w': sprintf(s, "%d", t->tm_wday); break;
            case 'U': sprintf(s, "%02d", (t->tm_yday + 7 - t->tm_wday) / 7); break; case 'W': sprintf(s, "%02d", (t->tm_yday + 7 - (t->tm_wday + 6) % 7) / 7); break;
            case 'V': sprintf(s, "%02d", iso(t, &y)); break; case 'G': iso(t, &y); sprintf(s, "%ld", y); break; case 'g': iso(t, &y); y %= 100; sprintf(s, "%02ld", y < 0 ? -y : y); break;
            case 's': { struct tm c = *t; sprintf(s, "%ld", mktime(&c)); break; }
            case 'z': p = "+0000"; break; case 'Z': p = "UTC"; break; case 'n': p = "\n"; break; case 't': p = "\t"; break; case '%': p = "%"; break;
            case 0: f--; /* 通り抜け */ default: p = "";
            }
        }
        size_t k = strlen(p); if (n + k >= max) return 0;
        memcpy(b + n, p, k); n += k;
    }
    if (max) b[n] = 0;
    return n;
}
char *asctime(const struct tm *t) { static char b[64]; strftime(b, 64, "%c\n", t); return b; }
char *ctime(const time_t *t) { return asctime(gmtime(t)); }
/* ---- signal、locale: 形だけ */
static void (*sg[32])(int);
void (*signal(int n, void (*f)(int)))(int) { void (*o)(int); if ((unsigned)n > 31) return SIG_ERR; o = sg[n]; sg[n] = f; return o; }
int raise(int n) { if ((unsigned)n > 31) return -1; if (sg[n] == SIG_IGN) return 0; if (sg[n] == SIG_DFL) _exit(128 + n); sg[n](n); return 0; }
struct lconv *localeconv(void) { static struct lconv l = { ".", "", "" }; return &l; }
char *setlocale(int c, const char *n) { return !n || !*n || !strcmp(n, "C") || !strcmp(n, "POSIX") ? "C" : 0; }
/* ---- ファイル */
char *tmpnam(char *b) { static char s[32]; static int k; FILE *f; if (!b) b = s; do { sprintf(b, "/TMP%05d.TMP", k++); if ((f = fopen(b, "r"))) fclose(f); } while (f && k < 100000); return b; }
FILE *tmpfile(void) { char n[32]; FILE *f = fopen(tmpnam(n), "w+b"); if (f && !(f->del = strdup(n))) { fclose(f); return 0; } return f; }
FILE *freopen(const char *n, const char *m, FILE *f) { FILE *g; if (f->fd < 3 || !n) return 0; g = fopen(n, m); if (!g) { fclose(f); return 0; } return fclose(f), g; }   /* 返り値を使うこと (元の f はもう使えない)。標準の3つは付け替えられない */
int setvbuf(FILE *f, char *b, int m, size_t n) { return 0; }
void setbuf(FILE *f, char *b) { }
