/* malloc.c -- 大きさごとの空きの列と、隣どうしをまとめる印。確保も返却も、ほぼ決まった手間で済む
 *   1つの前に16バイト: 大きさ (頭も入れた、16の倍数。[0] = 使用中) と、すぐ前の塊の大きさ。後ろの端は、使用中の印を付けた番兵 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef struct ch { size_t n, prev; struct ch *next, *back; } ch;
#define NB 96                                                             /* 0〜63: 16バイトきざみ、64〜: 2の累乗ごと */
#define NX(c, n) ((ch *)((char *)(c) + (n)))
#define LIMIT ((char *)0xf800000)                                         /* ここから上はスタック */
extern char __heap_start[];
__attribute__((weak)) char *__heap_hole[2];                               /* ここには置かない (下, 上)。使うプログラムが中身を入れて置き換える。0 なら無い */
static ch *bin[NB]; static unsigned long map[2]; static ch *end_;         /* end_: 後ろの番兵 */
static int idx(size_t n) { n >>= 4; return n < 64 ? n : 64 + 57 - __builtin_clzl(n); }
static void unlink_(ch *c, size_t n)
{
    int i = idx(n);
    if (c->next) c->next->back = c->back;
    if (c->back) c->back->next = c->next; else if (!(bin[i] = c->next)) map[i >> 6] &= ~(1ul << (i & 63));
}
static void put(ch *c, size_t n)                                          /* 空きとして列へ */
{
    int i = idx(n);
    c->n = n; NX(c, n)->prev = n; c->back = 0; if ((c->next = bin[i])) bin[i]->back = c;
    bin[i] = c; map[i >> 6] |= 1ul << (i & 63);
}
static ch *grow(size_t n)                                                 /* 番兵の所から広げる。すぐ前が空きなら、つなげて使う */
{
    ch *c = end_; size_t have = 0;
    if (!c) { c = end_ = (ch *)(((uintptr_t)__heap_start + 15) & ~15ul); c->n = 1; c->prev = 1; }
    char *lo = __heap_hole[0], *hi = __heap_hole[1], *from = (char *)c - (c->prev & 1 ? 0 : c->prev);
    if ((char *)c < lo && lo - from < (long)n + 32) {                     /* 穴の手前に入らない: 手前の残りは空きにし、穴は「使用中の塊」にして飛び越す */
        ch *w = (ch *)(lo - 16); size_t k = lo - 16 - from;
        if (!(c->prev & 1)) unlink_((ch *)from, c->prev);
        w->prev = 1; if (k >= 32) put((ch *)from, k); else if (k) { ((ch *)from)->n = k | 1; w->prev = k | 1; }
        w->n = (hi - lo + 16) | 1; c = end_ = (ch *)hi; c->prev = w->n; c->n = 1;
    }
    if (c->prev && !(c->prev & 1)) { ch *p = (ch *)((char *)c - c->prev); have = c->prev; if (LIMIT - (char *)p < (long)n + 16) return 0; unlink_(p, have); c = p; }
    else if (LIMIT - (char *)c < (long)n + 16) return 0;
    end_ = NX(c, n); end_->n = 1; c->n = n; return c;
}
void *malloc(size_t w)
{
    size_t n; ch *c = 0; int i;
    if (w > 0xf000000) return 0;
    n = (w + 31) & ~15ul; if (n < 32) n = 32;
    i = idx(n);
    if (i >= 64) for (c = bin[i]; c && c->n < n; c = c->next) ;           /* 同じ2の累乗の中は順に見る */
    else c = bin[i];
    if (!c) {
        unsigned long m = 0; i++;
        if (i < 64) { m = map[0] >> i << i; if (m) c = bin[__builtin_ctzl(m)]; else i = 64; }
        if (!c && i < NB && (m = map[1] >> (i - 64) << (i - 64))) c = bin[64 + __builtin_ctzl(m)];
    }
    if (c) { size_t h = c->n; unlink_(c, h); if (h - n >= 32) put(NX(c, n), h - n); else n = h; }
    else if (!(c = grow(n))) return 0;
    c->n = n | 1; NX(c, n)->prev = n | 1;
    return (char *)c + 16;
}
void free(void *p)
{
    ch *c = (ch *)((char *)p - 16), *d; size_t n;
    if (!p) return;
    n = c->n & ~1ul; d = NX(c, n);
    if (!(d->n & 1)) { size_t k = d->n; unlink_(d, k); n += k; }
    if (!(c->prev & 1)) { size_t k = c->prev; c = (ch *)((char *)c - k); unlink_(c, k); n += k; }
    put(c, n);
}
void *calloc(size_t a, size_t b) { void *p; if (b && a > ~0ul / b) return 0; p = malloc(a * b); return p ? memset(p, 0, a * b) : 0; }
void *realloc(void *p, size_t w)
{
    ch *c = (ch *)((char *)p - 16), *d; size_t n, o; void *q;
    if (!p) return malloc(w);
    if (w > 0xf000000) return 0;
    n = (w + 31) & ~15ul; if (n < 32) n = 32;
    o = c->n & ~1ul; d = NX(c, o);
    if (n > o && !(d->n & 1) && o + d->n >= n) { size_t k = d->n; unlink_(d, k); o += k; c->n = o | 1; NX(c, o)->prev = o | 1; }        /* 後ろの空きへ伸ばす */
    if (n <= o) { if (o - n >= 64) { c->n = n | 1; d = NX(c, n); d->n = (o - n) | 1; d->prev = n | 1; free((char *)d + 16); } return p; }
    if (!(q = malloc(w))) return 0;
    memcpy(q, p, o - 16); free(p); return q;
}
