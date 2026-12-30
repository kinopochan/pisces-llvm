#!/usr/bin/env python3
"""gen.py 種類 個数 [--seed N] -- 自分で作る試験。build/gen/種類_番号.c に書く (test/run.sh が組んで走らせる)
  rnd  乱数の C (整数 8〜64bit、float / double、配列、構造体、ループ、switch、関数呼び出し)
  args 引数と戻り値 (型と数を乱数で、構造体の値渡し、可変長引数)
  edge 演算 x 型 x 端の値 (変数どうし、定数との演算、分岐)
答えは PC の gcc -O0 で出して表として埋め込む。どの演算も「両辺を同じ型にそろえ、結果もその型に戻す」ので int の幅によらない。
signed のあふれは -fwrapv の意味 (dg-options に書く)。合わない検査の番号と値を画面に出して [EXIT 1] で終わる"""
import argparse, os, random, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
D = os.path.dirname(os.path.abspath(__file__)); G = D + '/build/gen'; os.makedirs(G, exist_ok=True)
ap = argparse.ArgumentParser(); ap.add_argument('kind', choices=['rnd', 'args', 'edge']); ap.add_argument('n', type=int); ap.add_argument('--seed', type=int, default=1); a = ap.parse_args()
IT = ['i8', 'u8', 'i16', 'u16', 'i32', 'u32', 'i64', 'u64']; FT = ['f32', 'f64']; W = {t: int(t[1:]) for t in IT + FT}
HEAD = '''/* { dg-options "-fwrapv -ffp-contract=off" } */
/* gen.py %s --seed %d の %d 番 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
typedef int8_t i8; typedef uint8_t u8; typedef int16_t i16; typedef uint16_t u16; typedef int32_t i32; typedef uint32_t u32; typedef int64_t i64; typedef uint64_t u64; typedef float f32; typedef double f64;
#define NI __attribute__((noinline))
static u32 hs;
static NI void hb(u32 v) { hs = (hs ^ v) * 16777619u; hs ^= hs >> 13; }
static void h_i(u64 v) { hb((u32)v); hb((u32)(v >> 32)); }
static void h_f32(f32 f) { u32 v; memcpy(&v, &f, 4); if ((v & 0x7fffffffu) > 0x7f800000u) v = 0x7fc00000u; hb(v); }
static void h_f64(f64 f) { u64 v; memcpy(&v, &f, 8); if ((v & 0x7fffffffffffffffull) > 0x7ff0000000000000ull) v = 0x7ff8000000000000ull; h_i(v); }
%s
static int nbad;
static NI void chk(int i)
{
#ifdef HOST
    printf("0x%%08xu,\\n", hs);
#else
    if (hs != want[i]) { nbad++; if (nbad < 8) printf("#%%d %%lx != %%lx ", i, (unsigned long)hs, (unsigned long)want[i]); }
#endif
    hs = 2166136261u;
}
'''
def hcall(t, e): return f'h_{t}({e});' if t in FT else f'h_i((u64)({e}));'
def const(R, t):
    if t in FT: return R.choice(['0.0', '-0.0', '1.0', '-1.0', '0.5', '3.25', '-1000.0', '1e9', '1.0e-3', '65536.0', '0.1']) + ('f' if t == 'f32' else '')
    w = W[t]; v = R.choice([0, 1, 2, 3, 7, 10, 100, 127, 128, 255, 256, 257, 1000, 32767, 32768, 65535, 65536, 65537, 1 << (w - 1), (1 << (w - 1)) - 1, (1 << w) - 1, R.getrandbits(w), R.getrandbits(w), 1 << R.randrange(w)]) & ((1 << w) - 1)
    return f'(({t})0x{v:x}ull)'

class Rnd:
    def __init__(s, R): s.R = R; s.fn = []; s.out = []; s.nv = 0; s.ar = {}
    def cast(s, t, e, frm):
        if frm == t: return e
        if t in IT and frm in FT: return f'(({e}) > -1e2f && ({e}) < 1e2f ? ({t})({"i32" if t in ("u8","u16","u32","u64","i8") else t})({e}) : ({t})77)' if len(e) < 40 else const(s.R, t)
        return f'({t})({e})'
    def ex(s, t, d, vs):
        R = s.R; r = R.random()
        if d <= 0 or r < .18:
            c = [v for v in vs if v[1] == t] or vs
            if c and R.random() < .75: v = R.choice(c); return s.cast(t, v[0], v[1])
            return const(R, t)
        if r < .24: u = R.choice(IT + (FT if R.random() < .3 else [])); return s.cast(t, '(' + s.ex(u, d - 1, vs) + ')', u)
        if r < .34 and s.ar: n = R.choice(list(s.ar)); u, k = s.ar[n]; return s.cast(t, f'{n}[(u8)({s.ex("u8", d - 2, vs)}) & {k - 1}]', u)
        if r < .48: return f'({s.cond(d - 1, vs)} ? {s.ex(t, d - 1, vs)} : {s.ex(t, d - 1, vs)})'
        A = s.ex(t, d - 1, vs)
        if t in FT: return f'({t})({A} {R.choice("+-*+-*/")} {s.ex(t, d - 1, vs)})'
        if r < .54: return f'({t}){R.choice("~-")}{A}' if A[0] == '(' else f'({t})(~{A})'
        if r < .66:
            n = str(R.randrange(W[t])) if R.random() < .7 else f'((u8)({s.ex("u8", d - 2, vs)}) & {W[t] - 1})'
            return f'({t})({A} {R.choice(["<<", ">>"])} {n})'
        if r < .74:
            op = R.choice('/%')
            if R.random() < .6:
                k = R.choice([2, 3, 5, 7, 8, 10, 16, 100, 127] + ([255, 1000, 4096, 10000] if W[t] > 8 else []) + ([65536, 1000000, 1000000007] if W[t] > 16 else [])); k = min(k, (1 << (W[t] - 1)) - 1); return f'({t})({A} {op} ({t}){k})'
            return f'({t})({A} {op} ({t})(({s.ex(t, d - 1, vs)} & ({t})0x7f) | ({t})1))'
        return f'({t})({A} {R.choice("+-*&|^+-*")} {s.ex(t, d - 1, vs)})'
    def cond(s, d, vs):
        R = s.R; t = R.choice(IT + (FT if R.random() < .25 else []))
        if d > 1 and R.random() < .25: return f'({s.cond(d - 1, vs)} {R.choice(["&&", "||"])} {s.cond(d - 1, vs)})'
        return f'({s.ex(t, d - 1, vs)} {R.choice(["<", ">", "<=", ">=", "==", "!="])} {s.ex(t, d - 1, vs)})'
    def new(s): s.nv += 1; return f'v{s.nv}'
    def block(s, vs, depth, n, ind, loopv=()):
        R = s.R; o = []; vs = list(vs)
        for _ in range(n):
            r = R.random(); w = [v for v in vs if v[0] not in loopv and v[0][0] in 'va']
            if r < .30 or not w: v = s.new(); t = R.choice(IT + (FT if R.random() < .3 else [])); o.append(f'{ind}{t} {v} = {s.ex(t, 3, vs)};'); vs.append((v, t))
            elif r < .52: v = R.choice(w); o.append(f'{ind}{v[0]} = {s.ex(v[1], 3, vs)};')
            elif r < .57 and s.fn:      # 呼び出しは 1 文に 1 つだけ (配列を書く関数なので、式の途中だと計算の順で答えが変わる)
                n_, rt, at = R.choice(s.fn); v = s.new(); o.append(f'{ind}{rt} {v} = {n_}({", ".join(s.ex(x, 1, vs) for x in at)});'); vs.append((v, rt))
            elif r < .62 and s.ar: k = R.choice(list(s.ar)); u, m = s.ar[k]; o.append(f'{ind}{k}[(u8)({s.ex("u8", 1, vs)}) & {m - 1}] = {s.ex(u, 2, vs)};')
            elif r < .76 and depth: o += [f'{ind}if ({s.cond(2, vs)}) {{'] + s.block(vs, depth - 1, R.randint(1, 3), ind + '  ', loopv) + ([f'{ind}}} else {{'] + s.block(vs, depth - 1, R.randint(1, 3), ind + '  ', loopv) if R.random() < .6 else []) + [ind + '}']
            elif r < .90 and depth:
                v = s.new(); t = R.choice(['i8', 'u8', 'i16', 'u16', 'i32', 'u32']); c = R.randint(1, 9)
                h = R.choice([f'for ({t} {v} = 0; {v} < {c}; {v}++)', f'for ({t} {v} = {c}; {v} > 0; {v}--)', f'for ({t} {v} = 0; {v} != {c * 3}; {v} += 3)'])
                o += [f'{ind}{h} {{'] + s.block(vs + [(v, t)], depth - 1, R.randint(1, 3), ind + '  ', tuple(loopv) + (v,)) + ([f'{ind}  if ({s.cond(1, vs + [(v, t)])}) {R.choice(["break", "continue"])};'] if R.random() < .3 else []) + [ind + '}']
            elif depth:
                v = R.choice(w); o.append(f'{ind}switch ((u8)({s.ex("u8", 2, vs)}) % {R.choice([4, 7, 11])}) {{')
                for k in range(R.randint(3, 9)): o.append(f'{ind}case {k}: {v[0]} = {s.ex(v[1], 1, vs)};' + (' break;' if R.random() < .8 else ''))
                o.append(f'{ind}default: {v[0]} = {s.ex(v[1], 1, vs)}; }}')
            else: v = R.choice(w); o.append(f'{ind}{v[0]} = {s.ex(v[1], 2, vs)};')
        s.vs = vs
        return o
    def gen(s):
        R = s.R; o = []
        for i in range(R.randint(2, 4)): t = R.choice(IT + FT[:1]); k = R.choice([4, 8, 16]); s.ar[f'g{i}'] = (t, k); o.append(f'static {t} g{i}[{k}] = {{ {", ".join(const(R, t) for _ in range(k))} }};')
        m = ['int main(void)\n{\n    hs = 2166136261u;']; nc = 0
        for i in range(8):
            at = [R.choice(IT + (FT if R.random() < .4 else [])) for _ in range(R.randint(1, 6))]; rt = R.choice(IT + FT[:1]); vs = [(f'a{k}', t) for k, t in enumerate(at)]
            b = s.block(vs, 2, R.randint(3, 7), '    ')
            o += [f'static {R.choice(["NI ", "NI ", ""])}{rt} f{i}({", ".join(f"{t} {v}" for v, t in vs)})\n{{'] + b + [f'    return {s.ex(rt, 3, s.vs)};\n}}']
            for _ in range(6): m.append('    ' + hcall(rt, f'f{i}({", ".join(const(R, t) for t in at)})') + f' chk({nc});'); nc += 1
            s.fn.append((f'f{i}', rt, at))
        for n, (t, k) in s.ar.items(): m.append(f'    for (int i = 0; i < {k}; i++) {hcall(t, f"{n}[i]")} chk({nc});'); nc += 1
        return o + m, nc

def gen_args(R):
    o = []; m = ['int main(void)\n{\n    hs = 2166136261u;']; nc = 0; st = []
    for i in range(6):
        f = [(R.choice(IT + FT), R.choice([0, 0, 0, 3])) for _ in range(R.randint(1, 5))]; st.append(f)
        o.append(f'typedef struct {{ ' + ' '.join(f'{t} m{k}{f"[{c}]" if c else ""};' for k, (t, c) in enumerate(f)) + f' }} s{i};')
        o.append(f'static void h_s{i}(s{i} *p) {{ ' + ' '.join(hcall(t, f'p->m{k}') if not c else ' '.join(hcall(t, f'p->m{k}[{j}]') for j in range(c)) for k, (t, c) in enumerate(f)) + ' }')
    def val(t): return const(R, t) if t[0] != 's' else f'(({t}){{ ' + ', '.join(const(R, u) if not c else '{ ' + ', '.join(const(R, u) for _ in range(c)) + ' }' for u, c in st[int(t[1:])]) + ' })'
    def hsh(t, v): return f'h_{t}(&{v});' if t[0] == 's' else hcall(t, v)
    for i in range(20):
        at = [R.choice(IT + FT) if R.random() < .8 else f's{R.randrange(6)}' for _ in range(R.randint(1, 11))]; rt = R.choice(IT + FT + [f's{R.randrange(6)}'] * 3)
        same = [k for k, t in enumerate(at) if t == rt]; ret = f'a{R.choice(same)}' if same else val(rt)
        o.append(f'static NI {rt} f{i}({", ".join(f"{t} a{k}" for k, t in enumerate(at))})\n{{\n    ' + ' '.join(hsh(t, f'a{k}') for k, t in enumerate(at)) + f'\n    return {ret};\n}}')
        call = f'f{i}({", ".join(val(t) for t in at)})'
        if R.random() < .4: o.append(f'static {rt} (*volatile p{i})({", ".join(at)}) = f{i};'); call = 'p' + call[1:]
        m.append(f'    {{ {rt} r = {call}; {hsh(rt, "r")} }} chk({nc});'); nc += 1
    for i in range(10):
        fx = [R.choice(IT + FT) for _ in range(R.randint(1, 4))]; va = [R.choice(['i32', 'u32', 'i64', 'u64', 'f64'] + [f's{R.randrange(6)}']) for _ in range(R.randint(1, 9))]
        o.append(f'static NI i16 w{i}(const char *q, va_list ap)\n{{\n    i16 n = 0; (void)q;\n' + '\n'.join(f'    {{ {t} x = va_arg(ap, {t}); {hsh(t, "x")} n++; }}' for t in va) + '\n    return n;\n}')
        o.append(f'static NI i16 v{i}({", ".join(f"{t} a{k}" for k, t in enumerate(fx))}, ...)\n{{\n    va_list ap, aq; i16 n; va_start(ap, a{len(fx) - 1}); va_copy(aq, ap); ' + ' '.join(hcall(t, f'a{k}') for k, t in enumerate(fx)) + f'\n    n = w{i}("", ap); n += w{i}("", aq); va_end(ap); va_end(aq); return n;\n}}')
        m.append(f'    h_i((u64)v{i}({", ".join(val(t) for t in fx + va)})); chk({nc});'); nc += 1
    return o + m, nc

def gen_edge(R, idx):
    t = IT[idx % 8]; w = W[t]; M = (1 << w) - 1; vs = sorted({v & M for b in range(0, w, 4 if w > 16 else 2) for v in ((1 << b), (1 << b) - 1, (1 << b) + 1, -(1 << b))} | {M >> 1, (M >> 1) + 1, M, M - 1, 0x5555555555555555 & M, 0xAAAAAAAAAAAAAAAA & M}); vs = R.sample(vs, min(len(vs), 22))
    o = [f'#define N {len(vs)}', f'static {t} e[N] = {{ ' + ', '.join(f'({t})0x{v:x}ull' for v in vs) + ' };']; m = ['int main(void)\n{\n    hs = 2166136261u;']; nc = 0
    ops = [('+', 0), ('-', 0), ('*', 0), ('&', 0), ('|', 0), ('^', 0), ('/', 1), ('%', 1), ('<<', 2), ('>>', 2)] + [(c, 3) for c in ('<', '>', '<=', '>=', '==', '!=')]
    def bexp(op, k, A, B): return f'(({t}){A} {op} ({t}){B})' if k == 3 else f'({t})(({t}){A} {op} ' + (f'(({t}){B} & {w - 1}))' if k == 2 else f'({t}){B})')
    def ok(k, B): return f'if (({t}){B} == 0' + (f' || ({t}){B} == ({t})-1' if t[0] == 'i' else '') + ') continue; ' if k == 1 else ''
    for q, (op, k) in enumerate(ops):
        o.append(f'static NI {t} o{q}({t} a, {t} b) {{ return {bexp(op, k, "a", "b")}; }}')
        o.append(f'static NI i16 b{q}({t} a, {t} b) {{ if ({bexp(op, k, "a", "b")}) return 5; return 9; }}')
        m.append(f'    for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) {{ {ok(k, "e[j]")}h_i((u64)o{q}(e[i], e[j])); h_i((u64)b{q}(e[i], e[j])); }} chk({nc});'); nc += 1
        for c in R.sample(vs, 6):
            if k == 1 and c in (0, M): continue
            C = f'0x{c:x}ull'; n = f'c{q}_{c:x}'; o.append(f'static NI {t} {n}({t} a) {{ return {bexp(op, k, "a", C)}; }}')
            if k != 2 and op not in '/%': o.append(f'static NI {t} {n}r({t} a) {{ return {bexp(op, k, C, "a")}; }}')
            m.append(f'    for (int i = 0; i < N; i++) {{ h_i((u64){n}(e[i]));' + (f' h_i((u64){n}r(e[i]));' if k != 2 and op not in '/%' else '') + f' }} chk({nc});'); nc += 1
    for u in IT + FT:
        o.append(f'static NI {u} to_{u}({t} a) {{ return ({u})a; }}'); m.append(f'    for (int i = 0; i < N; i++) {hcall(u, f"to_{u}(e[i])")} chk({nc});'); nc += 1
    o += [f'static NI void m{i}(void)\n{{\n' + '\n'.join(m[1:][i * 8:i * 8 + 8]) + '\n}' for i in range((len(m) + 6) // 8)]      # 1 つの main だと 24 KB を超える
    return o + [m[0]] + [f'    m{i}();' for i in range((len(m) + 6) // 8)], nc

def one(i):
    R = random.Random(f'{a.kind}/{a.seed}/{i}'); L, nc = Rnd(R).gen() if a.kind == 'rnd' else gen_args(R) if a.kind == 'args' else gen_edge(R, i)
    f = f'{G}/{a.kind}{a.seed}_{i:03d}'; body = '\n'.join(L) + '\n    return nbad != 0;\n}\n'
    open(f + '.h.c', 'w').write('#define HOST\n' + HEAD % (a.kind, a.seed, i, '') + body)
    subprocess.run(['gcc', '-O0', '-w', '-fwrapv', '-ffp-contract=off', '-fsanitize=shift,bounds,float-cast-overflow', '-o', f + '.exe', f + '.h.c'], check=True)
    p = subprocess.run([f + '.exe'], capture_output=True, text=True, timeout=20); os.unlink(f + '.exe'); os.unlink(f + '.h.c')
    if p.returncode or p.stderr or p.stdout.count('\n') != nc: return f'{f}: PC で動かない {p.returncode} {p.stderr[:200]} {p.stdout.count(chr(10))}/{nc}'
    open(f + '.c', 'w').write(HEAD % (a.kind, a.seed, i, f'static const u32 want[{nc}] = {{\n{p.stdout}}};') + body)
with ThreadPoolExecutor(8) as ex: bad = [x for x in ex.map(one, range(a.n)) if x]
print(f'{a.kind}: {a.n - len(bad)} 個', *bad[:5], sep='\n  ')
