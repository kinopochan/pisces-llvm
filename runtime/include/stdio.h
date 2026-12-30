#ifndef _STDIO_H
#define _STDIO_H
#include <stdarg.h>
#include <stddef.h>
typedef struct FILE FILE;
extern FILE *stdin, *stdout, *stderr;
#define EOF (-1)
int printf(const char *, ...); int fprintf(FILE *, const char *, ...); int sprintf(char *, const char *, ...); int snprintf(char *, size_t, const char *, ...);
int vprintf(const char *, va_list); int vfprintf(FILE *, const char *, va_list); int vsprintf(char *, const char *, va_list); int vsnprintf(char *, size_t, const char *, va_list);
int puts(const char *); int putchar(int); int fputs(const char *, FILE *); int fputc(int, FILE *); int putc(int, FILE *); int fflush(FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
/* ファイルはない: fopen はいつも失敗する (runtime/nofile.c) */
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
FILE *fopen(const char *, const char *); int fclose(FILE *); size_t fread(void *, size_t, size_t, FILE *);
int fseek(FILE *, long, int); long ftell(FILE *); void rewind(FILE *); int feof(FILE *); int ferror(FILE *); void clearerr(FILE *);
int fgetc(FILE *); int getc(FILE *); int getchar(void); int ungetc(int, FILE *); char *fgets(char *, int, FILE *);
int sscanf(const char *, const char *, ...); int vsscanf(const char *, const char *, va_list); int fscanf(FILE *, const char *, ...);
FILE *freopen(const char *, const char *, FILE *); FILE *tmpfile(void); char *tmpnam(char *); int setvbuf(FILE *, char *, int, size_t); void setbuf(FILE *, char *); void perror(const char *);
#define BUFSIZ 1024
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
#define L_tmpnam 32
#define TMP_MAX 100000
#define FILENAME_MAX 256
int remove(const char *); int rename(const char *, const char *); int fileno(FILE *);
#endif
