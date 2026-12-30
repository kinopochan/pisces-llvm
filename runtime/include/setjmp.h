#ifndef _SETJMP_H
#define _SETJMP_H
typedef struct { __attribute__((aligned(16))) unsigned char r[26 * 16]; } jmp_buf[1];   /* r1, r2, r32..r55 */
__attribute__((returns_twice)) int setjmp(jmp_buf);
_Noreturn void longjmp(jmp_buf, int);
#define setjmp(b) setjmp(b)
#endif
