/* time.h -- 時計はないので、time() は電源 (リセット) を入れたときを __time0 とした秒。時差はなし */
#ifndef _TIME_H
#define _TIME_H
#include <stddef.h>
typedef long time_t; typedef long clock_t;
#define CLOCKS_PER_SEC 1000000
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; };
extern time_t __time0;                                                    /* はじめは 2026-01-01。時刻を合わせたければ、ここを変える */
time_t time(time_t *); clock_t clock(void); double difftime(time_t, time_t); time_t mktime(struct tm *);
struct tm *gmtime(const time_t *); struct tm *localtime(const time_t *); struct tm *gmtime_r(const time_t *, struct tm *); struct tm *localtime_r(const time_t *, struct tm *);
size_t strftime(char *, size_t, const char *, const struct tm *); char *asctime(const struct tm *); char *ctime(const time_t *);
#endif
