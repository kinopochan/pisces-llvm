#!/usr/bin/env python3
"""mc_check.py -- LLVM (llvm-mc) の符号と書き方が、命令の表 isa.py と同じかを調べる
  1. 全部の命令で、欄をでたらめに埋めた語を逆アセンブルし、表の書き方から作った文と比べる。その文を組み直して元の語に戻るかも見る
  2. でたらめな語で、表に無い語を LLVM も知らないと言うか"""
import os, random, re, subprocess, sys
D = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.environ.get('PISCES', D + '/../../pisces') + '/isa'); sys.dont_write_bytecode = True
import isa
B = os.environ.get('PISCES_LLVM', D + '/../llvm-project') + '/build/bin/llvm-mc'
random.seed(int(sys.argv[1]) if len(sys.argv) > 1 else 1)
def run(args, text): return subprocess.run([B, '--triple=pisces', *args], input=text, capture_output=True, text=True)
def dis(ws):
    r = run(['--disassemble', '--show-encoding'], ''.join(' '.join(f'0x{b:02x}' for b in w.to_bytes(4, 'little')) + '\n' for w in ws))
    out = {}
    for l in r.stdout.splitlines():
        m = re.match(r'\s*(.*?)\s*; encoding: \[(.*)\]', l)
        if m: out[int.from_bytes(bytes(int(x, 16) for x in m[2].split(',')), 'little')] = re.sub(r'\s+', ' ', m[1])
    return out
def fields(f, x):
    v = {}
    for c in 'abdinszw':
        bs = [x >> (31 - i) & 1 for i, k in enumerate(f) if k == c]
        if bs: v[c] = int(''.join(map(str, bs)), 2); v[c + 'n'] = len(bs)
    return v
def sx(v, n): return v - (1 << n) if v >> (n - 1) else v
want = {}
for g, name, syn, f, ws, *_ in isa.T:
    for w in (ws or ' '):
        for z in (range(isa.WC[w]) if name == 'ext' else (0,)):
            for k in range(40):
                p = f.replace('ww', f'{isa.WC[w]:02b}', 1) if w != ' ' else f
                if name == 'ext': p = p.replace('zz', f'{z:02b}')
                x = 0
                for i, c in enumerate(p):
                    b = int(c) if c in '01' else random.getrandbits(1) if k > 3 else k & 1
                    x |= b << (31 - i)
                if name in ('shli', 'shri', 'sari') and x & 63 >= 8 << isa.WC[w]: x &= ~63 | (8 << isa.WC[w]) - 1
                v = fields(p, x)
                t = syn
                if name == 'ext': t = f'{"sext" if v["s"] else "zext"}.{w}.{"bhw"[z]} rd, ra'
                elif w != ' ': t = re.sub(r'^([a-z]+)\.[bhwd]\b', lambda m: f'{m[1]}.{w}', t)
                t = re.sub(r'\br([dab])\b', lambda m: f'r{v[m[1]]}', t)
                if '行き先' in t: t = t.replace('行き先', str(sx(v['i'], 20) * 4))
                if '特殊' in t: t = t.replace('特殊', str(v['n']))
                if 'i' in v: t = re.sub(r'\bimm\b', lambda m: str(sx(v['i'], v['in'])), t)
                if 'n' in v: t = re.sub(r'\bn\b', str(v['n']), t)
                want[x] = t
ALIAS = [(r'^ori\.d (r\d+), (r\d+), 0$', r'mv \1, \2'), (r'^jr 0\(r2\)$', 'ret'), (r'^mv r0, r0$', 'nop')]
got = dis(want); bad = 0
for x, t in want.items():
    e = t
    for a, b in ALIAS: e = re.sub(a, b, e)
    if got.get(x) != e:
        bad += 1
        if bad < 20: print(f'{x:08x} 表 [{e}]  LLVM [{got.get(x)}]')
xs = list(want); r = run(['--show-encoding'], ''.join(want[x] + '\n' for x in xs))
enc = [int.from_bytes(bytes(int(y, 16) for y in m.split(',')), 'little') for m in re.findall(r'encoding: \[(.*)\]', r.stdout)]
if len(enc) != len(xs): print('組めない文がある:', r.stderr[:600]); bad += 1
else:
    for x, y in zip(xs, enc):
        if x != y: bad += 1; print(f'組み直すと違う: {want[x]}  {x:08x} -> {y:08x}') if bad < 20 else None
rnd = [random.getrandbits(32) for _ in range(60000)] + [0, 0xffffffff] + [random.choice(xs) ^ 1 << random.randrange(32) for _ in range(60000)]
g = dis(rnd); okw = lambda x: bool(isa.decode(x)); n = 0
for x in set(rnd):
    sh = x >> 28 == 9 and x >> 12 & 3 and (x & 63) >= 8 << (x >> 26 & 3)      # ずらす量が幅以上: 回路は余りを見るが、書き方には無い
    if okw(x) != (x in g) and not sh:
        n += 1
        if n < 10: print(f'{x:08x} 表 {isa.decode(x)}  LLVM {g.get(x)}')
print(f'{len(want)} 語の書き方と符号、でたらめ {len(set(rnd))} 語: ', '合った' if not bad + n else f'違い {bad} + {n}'); sys.exit(bool(bad + n))
