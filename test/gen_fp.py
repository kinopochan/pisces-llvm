#!/usr/bin/env python3
"""gen_fp.py 個数 [seed] [d] -- float の試験。d を付けると double (float や long との変換も混ざる)。build/gen/ に fp<seed>_N.c (double は fd<seed>_N.c) を書く
式、分岐、整数との変換、ふつうのループ (自動でベクトル化される)、4つ組のベクトル型を、でたらめに作る。答えは PC (gcc -O0、とても小さい数は 0 の設定) で出して埋め込む
PC と違ってよい所は、試験の方で消してから比べる: NaN の種類と符号、最小最大の 0 の符号、入らない整数への変換、とても小さい数 (x + 0 を x と置きかえると、0 にならずに残る)"""
import os, random, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
D = os.path.dirname(os.path.abspath(__file__)); G = D + '/build/gen'; os.makedirs(G, exist_ok=True); n = int(sys.argv[1]); seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1; DBL = 'd' in sys.argv[3:]
HEAD = '''/* { dg-options "-fwrapv" } */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#ifdef __SSE__
#include <xmmintrin.h>
#define SETUP _mm_setcsr(_mm_getcsr() | 0x8040)
#else
#define SETUP
#endif
typedef uint32_t u32; typedef int32_t i32; typedef uint8_t u8; typedef int16_t i16; typedef float f32;
typedef float vf __attribute__((vector_size(16))); typedef int32_t vi __attribute__((vector_size(16)));
#define NI __attribute__((noinline))
#pragma STDC FP_CONTRACT OFF
static u32 rs = 1; static u32 rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static inline f32 tof(u32 u) { f32 f; memcpy(&f, &u, 4); return f; }
static inline u32 tou(f32 f) { u32 u; memcpy(&u, &f, 4); return f != f ? 0x7fc00000 : u & 0x7f800000 ? u : u & 0x80000000; }
static inline int toi(f32 f) { return f > -2e9f && f < 2e9f ? (int)f : 7; }
static inline u32 tow(f32 f) { return f >= 0 && f < 4e9f ? (u32)f : 9; }
static inline f32 mn(f32 a, f32 b) { return __builtin_fminf(a, b) + 0.0f; }
static inline f32 mx(f32 a, f32 b) { return __builtin_fmaxf(a, b) + 0.0f; }
static inline f32 cs(f32 a, f32 b) { return __builtin_copysignf(a, b != b ? 1.0f : b); }
static inline vf cv(vf a) { return __builtin_convertvector((vi)a & (a == a) & (((vi)a & 0x7f800000) != 0), vf); }
static inline vf vsel(vi m, vf a, vf b) { return (vf)((m & (vi)a) | (~m & (vi)b)); }
static f32 A[4][140] __attribute__((aligned(16))); static i32 I[140]; static u8 B[140]; static i16 H[140];
static NI void init(void) { for (int k = 0; k < 4; k++) for (int i = 0; i < 140; i++) { u32 r = rnd(), s = rnd() & 31;
    A[k][i] = s < 14 ? (f32)((int)r >> 12) / 256 : s < 22 ? (f32)((int)r >> 24) : s < 26 ? tof(r) : s == 26 ? 0 : s == 27 ? -0.0f : s == 28 ? tof(r & 0x807fffff) : s == 29 ? tof((r & 0x80000000) | 0x7f800000) : s == 30 ? tof(0x7fc00000) : tof((r & 0x80ffffff) + 0x00800000); }
  for (int i = 0; i < 140; i++) { I[i] = (int)rnd() >> (rnd() & 31); B[i] = rnd(); H[i] = rnd(); } }
static NI u32 hash(void) { u32 h = 2166136261u; for (int k = 0; k < 4; k++) for (int i = 0; i < 140; i++) { h = (h ^ tou(A[k][i])) * 16777619u; h ^= h >> 13; } for (int i = 0; i < 140; i++) { h = (h ^ I[i] ^ B[i] << 8 ^ H[i] << 16) * 16777619u; h ^= h >> 13; } return h; }
'''
HEAD_D = '''/* { dg-options "-fwrapv" } */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#ifdef __SSE__
#include <xmmintrin.h>
#define SETUP _mm_setcsr(_mm_getcsr() | 0x8040)
#else
#define SETUP
#endif
typedef uint32_t u32; typedef int32_t i32; typedef uint8_t u8; typedef int16_t i16; typedef uint64_t u64; typedef double f64;
typedef double vf __attribute__((vector_size(16))); typedef int64_t vi __attribute__((vector_size(16)));
#define NI __attribute__((noinline))
#pragma STDC FP_CONTRACT OFF
static u32 rs = 1; static u32 rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static inline f64 tof(u64 u) { f64 f; memcpy(&f, &u, 8); return f; }
static inline u64 tou(f64 f) { u64 u; memcpy(&u, &f, 8); return f != f ? 0x7ff8000000000000 : u & 0x7ff0000000000000 ? u : u & 0x8000000000000000; }
static inline u32 touf(float f) { u32 u; memcpy(&u, &f, 4); return f != f ? 0x7fc00000 : u & 0x7f800000 ? u : u & 0x80000000; }
static inline int toi(f64 f) { return f > -2147483649.0 && f < 2147483648.0 ? (int)f : 7; }
static inline u32 tow(f64 f) { return f >= 0 && f < 4294967296.0 ? (u32)f : 9; }
static inline int64_t tol(f64 f) { return f >= -9223372036854775808.0 && f < 9223372036854775808.0 ? (int64_t)f : 7; }
static inline u64 toul(f64 f) { return f >= 0 && f < 18446744073709551616.0 ? (u64)f : 9; }
static inline int64_t tolf(float f) { return f >= -9223372036854775808.0f && f < 9223372036854775808.0f ? (int64_t)f : 7; }
static inline f64 mn(f64 a, f64 b) { return __builtin_fmin(a, b) + 0.0; }
static inline f64 mx(f64 a, f64 b) { return __builtin_fmax(a, b) + 0.0; }
static inline f64 cs(f64 a, f64 b) { return __builtin_copysign(a, b != b ? 1.0 : b); }
static inline vf cv(vf a) { return __builtin_convertvector((vi)a & (a == a) & (((vi)a & 0x7ff0000000000000) != 0), vf); }
static inline vf vsel(vi m, vf a, vf b) { return (vf)((m & (vi)a) | (~m & (vi)b)); }
static f64 A[4][140] __attribute__((aligned(16))); static float F[140]; static i32 I[140]; static u8 B[140]; static i16 H[140];
static NI void init(void) { for (int k = 0; k < 4; k++) for (int i = 0; i < 140; i++) { u32 q = rnd(), s = rnd() & 31; u64 r = (u64)q << 32 | rnd();
    A[k][i] = s < 12 ? (f64)((int64_t)r >> 30) / 65536 : s < 20 ? (f64)((int64_t)r >> 56) : s < 23 ? tof(r) : s < 26 ? (f64)(int64_t)r / (1 << (q & 15)) : s == 26 ? 0 : s == 27 ? -0.0 : s == 28 ? tof(r & 0x800fffffffffffff) : s == 29 ? tof((r & 0x8000000000000000) | 0x7ff0000000000000) : s == 30 ? tof(0x7ff8000000000000) : tof((r & 0x801fffffffffffff) + 0x0010000000000000); }
  for (int k = 0; k < 4; k++) for (int i = 0; i < 140; i++) if (A[k][i] != A[k][i]) A[k][i] = tof(0x7ff8000000000000);     // 信号を出す NaN は、PC の fmax で扱いが違う
  for (int i = 0; i < 140; i++) { u32 r = rnd(), s = rnd() & 15; memcpy(F + i, &r, 4); if (s < 12 || F[i] != F[i]) F[i] = (float)((int)r >> 8) / 64; I[i] = (int)rnd() >> (rnd() & 31); B[i] = rnd(); H[i] = rnd(); } }
static NI u32 hash(void) { u32 h = 2166136261u; for (int k = 0; k < 4; k++) for (int i = 0; i < 140; i++) { u64 u = tou(A[k][i]); h = (h ^ (u32)u) * 16777619u; h ^= h >> 13; h = (h ^ (u32)(u >> 32)) * 16777619u; h ^= h >> 13; } for (int i = 0; i < 140; i++) { h = (h ^ touf(F[i])) * 16777619u; h ^= h >> 13; h = (h ^ I[i] ^ B[i] << 8 ^ H[i] << 16) * 16777619u; h ^= h >> 13; } return h; }
'''
def dbl(t):                                  # 作った float の本体を double に
    t = re.sub(r'(?<![\w.])(-?\d[\d.]*(?:e-?\d+)?)f\b', r'\1', t).replace('1.2e-38', 'tof(0x0010000000000000)').replace('1e30', '1e300')
    return re.sub(r'(__builtin_(?:fma|fabs|floor|ceil|trunc|rint|sqrt))f\(', r'\1(', t).replace('f32', 'f64')
LN = 2 if DBL else 4                         # ベクトルの要素の数
CMP = ['<', '>', '<=', '>=', '==', '!=']
def cst(R): return R.choice(['0.0f', '-0.0f', '1.0f', '0.5f', '-1.0f', '2.0f', '3.1415927f', '1e-3f', '255.0f', '16777216.0f', '1e30f', '-1e-30f', '1.2e-38f', f'{R.uniform(-100, 100):.4f}f', f'{R.randrange(-1000, 1000)}.0f'])
class S:                                     # 1つずつの式
    def __init__(s, R, div=True): s.R = R; s.div = div
    def f(s, d, vf, vi):
        R = s.R; r = R.random()
        if d <= 0 or r < .1: return cst(R) if R.random() < .25 else R.choice(vf)
        a = lambda k=1: s.f(d - k, vf, vi)
        if r < .55: return f'({a()} {R.choice("+-*+-*" + ("/" if s.div else ""))} {a()})'
        if r < .62: return f'__builtin_fmaf({a()}, {a()}, {R.choice(["", "- "])}{a()})'
        if r < .67: return f'(- {a()})'
        if r < .71: return f'__builtin_fabsf({a()})'
        if r < .78: return f'{R.choice(["mn", "mx"])}({a()}, {a()})'
        if r < .84: return f'__builtin_{R.choice(["floor", "ceil", "trunc", "rint"])}f({a()})'
        if r < .87 and s.div: return f'__builtin_sqrtf({a()})'
        if r < .9: return f'cs({a()}, {a()})'
        if r < .95: return f'({s.c(d - 1, vf, vi)} ? {a()} : {a()})'
        if DBL and R.random() < .7: return R.choice([f'(f64)(float){a()}', f'(f64)(float){a()}', f'(f64)((int64_t){s.i(d - 1, vf, vi)} * 123456789123)', f'(f64)((u64)(u32){s.i(d - 1, vf, vi)} * 4294967311)', f'(f64)(float)((int64_t){s.i(d - 1, vf, vi)} * 98765432101)', f'(f64)(float)((u64)(u32){s.i(d - 1, vf, vi)} * 4294967311)'])
        return R.choice([f'(f32){s.i(d - 1, vf, vi)}', f'(f32)(u32){s.i(d - 1, vf, vi)}'])
    def c(s, d, vf, vi):
        R = s.R; r = R.random(); x = f'({s.f(d - 1, vf, vi)} {R.choice(CMP)} {s.f(d - 1, vf, vi)})'
        if r < .12: return f'(!{x})'
        if r < .2: return f'__builtin_isnan({s.f(d - 1, vf, vi)})'
        if r < .3: return f'({x} {R.choice(["&&", "||"])} {s.f(d - 1, vf, vi)} {R.choice(CMP)} {s.f(d - 1, vf, vi)})'
        if r < .4: return f'({s.i(d - 1, vf, vi)} {R.choice(CMP)} {s.i(d - 1, vf, vi)})'
        return x
    def i(s, d, vf, vi):
        R = s.R; r = R.random()
        if d <= 0 or r < .3: return R.choice(vi)
        if r < .6: return f'toi({s.f(d - 1, vf, vi)})'
        if DBL and r < .66: return R.choice([f'(int)(tol({s.f(d - 1, vf, vi)}) >> {R.randrange(33)})', f'(int)(toul({s.f(d - 1, vf, vi)}) >> {R.randrange(33)})', f'(int)(tolf((float){s.f(d - 1, vf, vi)}) >> {R.randrange(33)})'])
        if r < .7: return f'(int)tow({s.f(d - 1, vf, vi)})'
        if r < .8: return f'({s.c(d - 1, vf, vi)} ? {s.i(d - 1, vf, vi)} : {s.i(d - 1, vf, vi)})'
        return f'({s.i(d - 1, vf, vi)} {R.choice("+-^&")} {s.i(d - 1, vf, vi)})'
    def scalar(s, k):
        R = s.R; vf = ['a', 'b', 'c', 'd']; vi = ['i', 'j']; m = R.randrange(9)
        b = f'f32 x = {s.f(4, vf, vi)}; int y = {s.i(3, vf, vi)};\n  if ({s.c(3, vf + ["x"], vi + ["y"])}) x = {s.f(3, vf + ["x"], vi)}; else {{ y = {s.i(2, vf, vi)}; p[1] = {s.f(2, vf + ["x"], vi)}; }}\n  p[0] = x; I[{m}] = y; return x;'
        return (f'NI f32 f{k}(f32 a, f32 b, int i, f32 c, f32 d, int j, f32 *p) {{ {b} }}\n',
                f'for (int t = 0; t < 100; t++) A[3][t % 32] = f{k}(A[0][t], A[1][t], I[t], A[2][t], A[0][t + 7], H[t], A[3] + 40 + t % 50);')
    def loop(s, k):
        R = s.R; vf = ['a[i]', 'b[i]', 'c[i]', 'k', '(f32)H[i]' if R.random() < .3 else 'a[i]', '(f32)B[i]' if R.random() < .3 else 'b[i]']; vi = ['I[i]', 'i', 'H[i]', 'B[i]']; n = R.choice([1, 3, 4, 7, 16, 30, 64, 100, 128]); r = R.random(); e = s.f(3, vf, vi)
        if DBL and R.random() < .3: vf += ['(f64)F[i]'] * 3; e = s.f(3, vf, vi)
        b = f'F[i] = (float){e};' if DBL and R.random() < .2 else f'd[i] = {e};' if r < .55 else f'if ({s.c(2, vf, vi)}) d[i] = {e};' if r < .75 else f'I[i] = {s.i(3, vf, vi[:3])};' if r < .85 else f'{{ f32 v = {e}; B[i] = v > 0 ? v < 255.0f ? (u8)v : 255 : 0; }}' if r < .92 else f'{{ f32 v = {e}; H[i] = v > -32768.0f && v < 32767.0f ? (i16)v : 5; }}'
        al = [R.choice([0, 0, 4, 1, 2, 3, 8]) for _ in range(4)]
        return (f'NI void f{k}(f32 *restrict a, f32 *restrict b, f32 *restrict c, f32 *restrict d, f32 k, int n) {{ for (int i = 0; i < {"n" if R.random() < .5 else n}; i++) {b} }}\n',
                f'f{k}({", ".join(f"A[{i}] + {al[i]}" for i in range(4))}, {cst(R)}, {n});')
class V:                                     # ベクトル型の式
    def __init__(s, R): s.R = R
    def f(s, d, vs):
        R = s.R; r = R.random(); a = lambda: s.f(d - 1, vs)
        if d <= 0 or r < .12: return R.choice(vs) if R.random() < .75 else '((vf){%s})' % ', '.join([cst(R)] * LN if R.random() < .5 else [cst(R) if R.random() < .7 else 'k' for _ in range(LN)])
        if r < .5: return f'({a()} {R.choice("+-*+-*/")} {a()})'
        if r < .57: return f'(- {a()})'
        if r < .7: return f'vsel({s.m(d - 1, vs)}, {a()}, {a()})'
        if r < .85: return f'(vf)__builtin_shufflevector((vi){a()}, (vi){a()}, {", ".join(str(R.randrange(2 * LN)) for _ in range(LN))})'
        if r < .9: return f'cv({a()})'
        if r < .95: return f'ins({a()}, {R.randrange(LN)}, ext({a()}, {R.randrange(LN)}))'
        return f'ins({a()}, j & {LN - 1}, ext({a()}, j >> 2 & {LN - 1}))'
    def m(s, d, vs):
        R = s.R; x = f'(vi)({s.f(d - 1, vs)} {R.choice(CMP)} {s.f(d - 1, vs)})'
        return f'({x} {R.choice("&|^")} {s.m(d - 1, vs)})' if R.random() < .2 and d > 0 else f'(~{x})' if R.random() < .15 else f'({x})'
    def fn(s, k):
        R = s.R; o = [R.choice([0, 1, 2, 3, 4]) for _ in range(5)]; w = R.random() < .3
        return (f'static inline vf ins{k}(vf v) {{ return v; }}\nNI vf g{k}(vf a, vf b, f32 k, vf c, vf d, int j) {{ return {s.f(4, ["a", "b", "c", "d"])}; }}\nNI void f{k}(f32 *p, f32 *q, int j) {{ vf a, b, c, d; memcpy(&a, p + {o[0]}, 16); memcpy(&b, p + {4 + o[1]}, 16); memcpy(&c, q + {o[2]}, 16); d = *(vf *)(q + 8); a = g{k}(a, b, q[1], c, d, j); memcpy(A[3] + {R.randrange(20)} + j % 90, &a, {R.choice([16, 16, 8] if DBL else [16, 16, 12, 8, 4])}); }}\n',
                f'for (int t = 0; t < 100; t += 4) f{k}(A[0] + t, A[1] + t, t * 5 + 3);')
VT = 'static inline vf ins(vf v, int i, f32 x) { v[i] = x; return v; } static inline f32 ext(vf v, int i) { return v[i]; }\n'
def one(i):
    R = random.Random(f'{"fd" if DBL else "fp"}{seed}/{i}'); K = 12; fs = [(S(R).scalar, S(R).loop, S(R, False).loop, V(R).fn)[k % 4](k) for k in range(K)]; body = HEAD + VT + ''.join(f for f, _ in fs)
    if DBL: body = HEAD_D + dbl(VT + ''.join(f for f, _ in fs)); fs = [(f, dbl(c)) for f, c in fs]
    main = lambda chk: 'int main(void) { u32 h; SETUP;\n' + ''.join(f'  rs = {k + 1}; init(); {c} h = hash(); {chk.replace("@", str(k))}\n' for k, (_, c) in enumerate(fs)) + '  return 0; }\n'
    p = f'{G}/{"fd" if DBL else "fp"}{seed}_{i:03}'; open(p + '.h.c', 'w').write(body + main('printf("0x%08xu,", h);'))
    r = subprocess.run(['gcc', '-O0', '-w', '-fwrapv', '-mfma', '-mavx2', '-ffp-contract=off', '-fno-math-errno', '-frounding-math', p + '.h.c', '-o', p + '.exe', '-lm'], capture_output=True, text=True)
    if r.returncode: return f'{p}: {r.stderr[:300]}'
    w = subprocess.run([p + '.exe'], capture_output=True, text=True).stdout; os.remove(p + '.exe'); os.remove(p + '.h.c')
    open(p + '.c', 'w').write(body + f'static const u32 want[] = {{{w}}};\n' + main('if (h != want[@]) { printf("#@ "); return 1; }'))
if __name__ == '__main__':
    with ThreadPoolExecutor(30) as ex: bad = [x for x in ex.map(one, range(n)) if x]
    print(n, '個', *bad[:5], f'作れない {len(bad)}', sep='\n' if bad else ' ')
