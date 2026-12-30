#ifndef _STDLIB_H
#define _STDLIB_H
#include <stddef.h>
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 0x7fffffff
_Noreturn void exit(int); _Noreturn void abort(void); _Noreturn void _exit(int); int atexit(void (*)(void));
void *malloc(size_t); void *calloc(size_t, size_t); void *realloc(void *, size_t); void free(void *);
int abs(int); long labs(long); long long llabs(long long); int atoi(const char *); long strtol(const char *, char **, int); unsigned long strtoul(const char *, char **, int);
int rand(void); void srand(unsigned); void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
#define alloca __builtin_alloca
char *getenv(const char *); int system(const char *); double atof(const char *);
double strtod(const char *, char **); float strtof(const char *, char **); long long strtoll(const char *, char **, int); unsigned long long strtoull(const char *, char **, int); long atol(const char *);
#endif
