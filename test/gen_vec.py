#!/usr/bin/env python3
"""gen_vec.py 個数 [seed] -- 一口命令の試験。build/gen/ に vloop_N.c (自動ベクトル化されるループ) と vext_N.c (ベクトル型の式) を書く
答えは PC で出して埋め込む: ループは gcc -O0、ベクトル型は clang -O0 (x86)。どちらも結果のメモリを混ぜた数で比べる"""
import os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
D = os.path.dirname(os.path.abspath(__file__)); G = D + '/build/gen'; os.makedirs(G, exist_ok=True); n = int(sys.argv[1]); seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1
CL = 'clang'   # PC 用の clang
IT = [f'{s}{w}' for w in (8, 16, 32, 64) for s in 'iu']; W = {t: int(t[1:]) for t in IT}
HEAD = '''/* { dg-options "-fwrapv" } */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef int8_t i8; typedef uint8_t u8; typedef int16_t i16; typedef uint16_t u16; typedef int32_t i32; typedef uint32_t u32; typedef int64_t i64; typedef uint64_t u64;
#define NI __attribute__((noinline))
static u8 mem[4][4096 + 64] __attribute__((aligned(64)));
static u64 rs = 1; static u8 rnd(void) { rs = rs * 6364136223846793005ull + 1442695040888963407ull; u8 v = rs >> 56; return (rs >> 50 & 15) == 0 ? 0 : (rs >> 50 & 15) == 1 ? 255 : (rs >> 50 & 15) == 2 ? 128 : v; }
static NI void init(void) { for (int k = 0; k < 4; k++) for (int i = 0; i < 4160; i++) mem[k][i] = rnd(); }
static NI u32 hash(void) { u32 h = 2166136261u; for (int k = 0; k < 4; k++) for (int i = 0; i < 4160; i++) { h = (h ^ mem[k][i]) * 16777619u; h ^= h >> 13; } return h; }
'''
def cst(R, t):
    w = W[t]; return f'(({t}){R.choice([0, 1, 2, 3, 5, 7, 15, 16, 100, 127, 128, 255, 256, 1000, 32767, 65535, 65536, (1 << (w - 1)) - 1, 1 << (w - 1), (1 << w) - 1, R.getrandbits(w)]) & ((1 << w) - 1)}ull)'
class Loop:
    def __init__(s, R): s.R = R
    def ex(s, t, d, vs):
        R = s.R; r = R.random()
        if d <= 0 or r < .12:
            v = R.choice(vs)
            return cst(R, t) if R.random() < .25 else v[0] if v[1] == t else f'({t}){v[0]}'
        if r < .25: u = R.choice(IT); return f'({t})({s.ex(u, d - 1, vs)})'
        A, B = s.ex(t, d - 1, vs), s.ex(t, d - 1, vs); w = W[t]
        if r < .4: u = R.choice(IT); return f'(({u}){s.ex(u, d - 2, vs)} {R.choice(["<", ">", "==", "!=", "<=", ">="])} ({u}){s.ex(u, d - 2, vs)} ? {A} : {B})'
        if r < .5: return f'({t})(({t}){A} {R.choice(["<", ">"])} ({t}){B} ? {A} : {B})'
        if r < .62: return f'({t})(({t}){A} {R.choice(["<<", ">>"])} ' + (f'{R.randrange(w)})' if R.random() < .7 else f'(({t}){B} & {w - 1}))')
        if r < .66: return f'({t})(({t}){A} {R.choice("/%")} {R.choice([3, 5, 7, 10, 16, 100])})'
        if r < .7: return f'({t})~{A}'
        return f'({t})(({t}){A} {R.choice(["+", "-", "*", "&", "|", "^", "+", "-"])} ({t}){B})'
    def fn(s, k):
        R = s.R; ts = [R.choice(IT) for _ in range(4)] if R.random() < .5 else [R.choice(IT)] * 4; ass = R.random() < .4
        n = R.choice([1, 7, 15, 16, 17, 31, 64, 100, 128, 200, 256]); al = [0 if ass else R.randrange(0, 64, W[t] // 8) for t in ts]
        P = [f'({t} *)__builtin_assume_aligned(p{i}, 16)' if ass else f'({t} *)p{i}' for i, t in enumerate(ts)]
        vs = [(f'{"abcd"[i]}[i]', ts[i]) for i in range(4)] + [('i', 'i32'), ('k', 'i32')]; kind = R.random(); b = ''
        st = R.choice([1, 1, 1, 1, 2, 3, 4]) if n <= 128 else 1; ix = f'i * {st}' if st > 1 else 'i'; vs = [(v.replace('[i]', f'[{ix}]') if v != 'i' else v, t) for v, t in vs]
        if kind < .55: b = f'd[{ix}] = {s.ex(ts[3], 3, vs)};'
        elif kind < .75: b = f'if ({s.ex("i32", 2, vs)}) d[{ix}] = {s.ex(ts[3], 2, vs)};'
        elif kind < .85: b = f'd[{ix}] = {s.ex(ts[3], 2, vs)}; c[{ix}] = {s.ex(ts[2], 2, vs)};'
        if kind >= .85 or R.random() < .3:
            rt = R.choice(IT); op = R.choice(['+', '^', '|', '&', 'max', 'min']); e = s.ex(rt, 2, vs)
            b += f' {{ {rt} e = {e}; r = ' + (f'e {">" if op == "max" else "<"} r ? e : r;' if op in ('max', 'min') else f'r {op} e;') + ' }'; ret = f'{rt} r = {cst(R, rt)};', 'return r;'
        else: ret = '', 'return 0;'
        cnt = 'n' if R.random() < .5 else str(n)
        return (f'NI u64 f{k}(void *restrict p0, void *restrict p1, void *restrict p2, void *restrict p3, int n, int k) {{ {ts[0]} *restrict a = {P[0]}; {ts[1]} *restrict b = {P[1]}; {ts[2]} *restrict c = {P[2]}; {ts[3]} *restrict d = {P[3]}; {ret[0]}\n  for (int i = 0; i < {cnt}; i++) {{ {b} }}\n  {ret[1]} }}\n',
                f'f{k}({", ".join(f"mem[{i}] + {al[i]}" for i in range(4))}, {n}, {R.randrange(-300, 300)})')
class Ext:
    def __init__(s, R): s.R = R
    def ex(s, t, d, vs):
        R = s.R; r = R.random(); N = 128 // W[t]
        if d <= 0 or r < .15:
            if R.random() < .25: return '((v%s){%s})' % (t, ', '.join([cst(R, t)] * N if R.random() < .5 else [cst(R, t) for _ in range(N)]))
            v = R.choice(vs); return v[0] if v[1] == t else f'(v{t}){v[0]}'
        if r < .27: u = R.choice(IT); return f'(v{t})({s.ex(u, d - 1, vs)})'
        A, B = s.ex(t, d - 1, vs), s.ex(t, d - 1, vs)
        if r < .47:
            k = R.random()
            if k < .2: m = [(i + R.randrange(1)) for i in range(N)]; o = R.randrange(2 * N); m = [(i + o) % (2 * N) for i in m]
            elif k < .3: m = [R.randrange(2 * N)] * N
            elif k < .4: h = R.randrange(2) * N // 2; m = [x for i in range(N // 2) for x in (i + h, i + h + N)]
            elif k < .5: m = [N - 1 - i for i in range(N)]
            elif k < .6: h = R.randrange(2); m = [i * 2 + h for i in range(N)]
            elif k < .7: m = [i + N * R.randrange(2) for i in range(N)]
            else: m = [R.randrange(2 * N) if R.random() < .9 else -1 for _ in range(N)]
            m = [x if x >= 0 else 0 for x in m]
            if R.random() < .15: B = f'((v{t}){{0}})'
            return f'__builtin_shufflevector({A}, {B}, {", ".join(map(str, m))})'
        if r < .57: return f'(v{t})({A} {R.choice(["<", ">", "==", "!=", "<=", ">="])} {B})'
        if r < .67: return f'({A} {R.choice(["<<", ">>"])} ' + (f'{R.randrange(W[t])})' if R.random() < .5 else f'({B} & {W[t] - 1}))')
        if r < .72: return f'ins{t}({A}, {R.randrange(N)}, ({t})ext{t}({B}, {R.randrange(N)}))' if R.random() < .5 else f'ins{t}({A}, k & {N - 1}, ext{t}({B}, k >> 2 & {N - 1}))'
        if r < .77: u = R.choice([x for x in IT if W[x] != W[t]]); M = 128 // W[u]; return (f'__builtin_convertvector(__builtin_shufflevector({s.ex(u, d - 1, vs)}, (v{u}){{0}}, {", ".join(str(i) for i in range(N))}), v{t})' if M > N else f'(v{t})__builtin_shufflevector(__builtin_convertvector({s.ex(u, d - 1, vs)}, h{t}{M}), (h{t}{M}){{0}}, {", ".join(str(min(i, M)) for i in range(N))})')
        if r < .8: return f'(~{A})'
        if r < .84: C = s.ex(t, d - 2, vs); return f'({A} < {C} ? {A} : {B})' if False else f'((v{t})({A} < {C}) & {A} | ~(v{t})({A} < {C}) & {B})'
        return f'({A} {R.choice(["+", "-", "*", "&", "|", "^"])} {B})'
    def fn(s, k):
        R = s.R; ts = [R.choice(IT) for _ in range(4)]; vs = [('abcd'[i], ts[i]) for i in range(4)]; al = [R.choice([0, 0, 1, 2, 4, 8, 9, 16, 20]) for _ in range(5)]
        ld = ''.join(f'v{ts[i]} {"abcd"[i]}; ' + (f'{"abcd"[i]} = *(v{ts[i]} *)(m + {i * 32});' if R.random() < .5 else f'memcpy(&{"abcd"[i]}, m + {i * 32 + al[i]}, 16);') + '\n  ' for i in range(4))
        t = R.choice(IT); u = R.choice(IT); o = 256 + 16 * R.randrange(20) + al[4]
        return (f'NI v{t} g{k}(v{ts[0]} a, v{ts[1]} b, v{ts[2]} c, v{ts[3]} d, int k) {{ return {s.ex(t, 3, vs)}; }}\nNI u64 f{k}(u8 *m, int k) {{ {ld}v{t} r = g{k}(a, b, c, d, k); v{u} q = {s.ex(u, 2, vs)}; memcpy(m + {o}, &r, 16); memcpy(m + {o + 32}, &q, {R.choice([16, 16, 8, 4])}); return 0; }}\n', f'f{k}(mem[{R.randrange(4)}] + {32 * R.randrange(8)}, {R.randrange(256)})')
VT = ''.join(f'typedef {t} v{t} __attribute__((vector_size(16), may_alias));\nstatic inline v{t} ins{t}(v{t} v, int i, {t} x) {{ v[i] = x; return v; }} static inline {t} ext{t}(v{t} v, int i) {{ return v[i]; }}\n' for t in IT) + ''.join(f'typedef {t} h{t}{N} __attribute__((ext_vector_type({N})));\n' for t in IT for N in (2, 4, 8, 16))
def one(a):
    kind, i = a; R = random.Random(f'{kind}{seed}/{i}'); g = (Loop if kind == 'vloop' else Ext)(R); K = 12; fs = [g.fn(k) for k in range(K)]
    body = HEAD + (VT if kind == 'vext' else '') + ''.join(f for f, _ in fs)
    main = lambda chk: 'int main(void) { u32 h; int bad = 0; init();\n' + ''.join(f'  h = (u32){c}; h = h * 31 + hash(); {chk.replace("@", str(k))}\n' for k, (_, c) in enumerate(fs)) + '  return bad; }\n'
    p = f'{G}/{kind}{seed}_{i:03}'; open(p + '.h.c', 'w').write(body + main('printf("0x%08xu,", h);'))
    r = subprocess.run((['gcc'] if kind == 'vloop' else [CL]) + ['-O0', '-w', '-fwrapv', p + '.h.c', '-o', p + '.exe'], capture_output=True, text=True)
    if r.returncode: return f'{p}: {r.stderr[:300]}'
    w = subprocess.run([p + '.exe'], capture_output=True, text=True).stdout; os.remove(p + '.exe'); os.remove(p + '.h.c')
    open(p + '.c', 'w').write(body + f'static const u32 want[] = {{{w}}};\n' + main('if (h != want[@]) { printf("#@ "); return 1; }'))
if __name__ == '__main__':
    with ThreadPoolExecutor(30) as ex: bad = [x for x in ex.map(one, [(k, i) for k in ('vloop', 'vext') for i in range(n)]) if x]
    print(n * 2, '個', *bad[:5], f'作れない {len(bad)}', sep='\n' if bad else ' ')
