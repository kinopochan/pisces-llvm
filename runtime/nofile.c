/* nofile.c -- ファイルのない機械としての返事。fopen はいつも失敗し、標準入力はいつも終わり */
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include "file.h"
static int no(void) { errno = ENOENT; return -1; }
FILE *fopen(const char *n, const char *m) { no(); return 0; }
int fclose(FILE *f) { return 0; }
size_t fread(void *p, size_t s, size_t n, FILE *f) { f->eof = 1; return 0; }
int fseek(FILE *f, long o, int w) { return -1; }
long ftell(FILE *f) { return -1; }
void rewind(FILE *f) { }
int feof(FILE *f) { return f->eof; }
int ferror(FILE *f) { return f->err; }
void clearerr(FILE *f) { f->eof = f->err = 0; }
int fgetc(FILE *f) { f->eof = 1; return EOF; }
int getc(FILE *f) { return fgetc(f); }
int getchar(void) { return fgetc(stdin); }
int ungetc(int c, FILE *f) { return EOF; }
char *fgets(char *s, int n, FILE *f) { f->eof = 1; return 0; }
int remove(const char *n) { return no(); }
int unlink(const char *n) { return no(); }
int rename(const char *a, const char *b) { return no(); }
int mkdir(const char *n, mode_t m) { return no(); }
