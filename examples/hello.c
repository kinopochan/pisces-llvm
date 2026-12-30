/* hello.c -- ふつうの C。overlay() のループは、一口の3命令 (ld.q / cmpgtu.b / stm) になる
 * Plain C. The loop in overlay() turns into three instructions that handle 16 bytes at once. */
#include <pisces.h>
#include <stdio.h>
#include <string.h>

static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

/* 0 を透明として 16 文字を重ねる / lay 16 bytes over d, where 0 is transparent */
__attribute__((noinline)) void overlay(unsigned char *d, const unsigned char *s)
{
    d = __builtin_assume_aligned(d, 16); s = __builtin_assume_aligned(s, 16);
    for (int i = 0; i < 16; i++) if (s[i]) d[i] = s[i];
}

int main(void)
{
    static unsigned char d[32] __attribute__((aligned(16))) = "................", s[16] __attribute__((aligned(16)));
    unsigned long t = IO_CYCLES;
    memcpy(s + 5, "Pisces", 6);
    overlay(d, s);
    puts((char *)d);
    printf("fib(20)       = %d\n", fib(20));
    printf("2^64 / 10     = %lu\n", ~0ul / 10);
    printf("355.0 / 113.0 = %.6f\n", 355.0 / 113.0);
    fprintf(stderr, "time          = %lu\n", IO_CYCLES - t);
    return 0;
}
