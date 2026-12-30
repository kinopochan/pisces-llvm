/* math.c -- double の数学関数。誤差は数 ulp (三角関数は |x| < 1e6 くらいまで)。とても小さい数 (非正規化数) は 0 */
#include <math.h>
typedef union { double d; long i; } du;
static const double L2H = 0x1.62e42fefa39efp-1, L2L = 0x1.abc9e3b39803fp-56;
static double ldx(double v, long e) {                                     /* v * 2^e */
  if (e > 1023) { v *= 0x1p1023; e -= 1023; if (e > 1023) e = 1023; }
  if (e < -1022) return v * 0;
  return v * (du){.i = (e + 1023) << 52}.d;
}
static double er(double r) {                                              /* e^r、|r| <= ln2 / 2 */
  double y = 1 / 6227020800.0;
  static const double c[] = {1 / 479001600.0, 1 / 39916800.0, 1 / 3628800.0, 1 / 362880.0, 1 / 40320.0, 1 / 5040.0, 1 / 720.0, 1 / 120.0, 1 / 24.0, 1 / 6.0, 0.5, 1, 1};
  for (int i = 0; i < 13; i++) y = y * r + c[i];
  return y;
}
double exp(double x) {
  if (x != x) return x;
  if (x > 709.79) return INFINITY;
  if (x < -708.4) return 0;
  double n = __builtin_floor(x * 1.4426950408889634 + 0.5);
  return ldx(er((x - n * L2H) - n * L2L), n);
}
static double exp2_(double x, double lo) {                                /* 2^(x + lo) */
  if (x != x) return x;
  if (x >= 1024) return INFINITY;
  if (x < -1022) return 0;
  double n = __builtin_floor(x + 0.5), r = x - n;
  return ldx(er(r * L2H + (r * L2L + lo * L2H)), n);
}
/* 仮数を √½〜√2 に寄せて、ln(m) = 2 (s + s^3/3 + ...)、s = (m-1)/(m+1) */
static double lg(double x, double *e) {
  du u = {x}; long k = (u.i >> 52) - 1023; u.i = (u.i & 0xfffffffffffff) | 1023l << 52;
  if (u.d > 1.4142135623730951) u.d *= 0.5, k++;
  double f = u.d - 1, s = f / (2 + f), z = s * s, y = 1 / 25.0;
  for (int i = 23; i >= 3; i -= 2) y = y * z + 1.0 / i;
  *e = k;
  double h = 0.5 * f * f;                                                 /* f - f²/2 + s (f²/2 + 2z(...)): 頭の f に誤差を乗せない */
  return f - (h - s * (h + 2 * z * y));
}
/* pow 用: 同じ級数で、頭の 2s を s と s の誤差に分ける。*lo に下の桁 */
static double lg2(double x, double *e, double *lo) {
  du u = {x}; long k = (u.i >> 52) - 1023; u.i = (u.i & 0xfffffffffffff) | 1023l << 52;
  if (u.d > 1.4142135623730951) u.d *= 0.5, k++;
  double f = u.d - 1, t = 2 + f, tl = f - (t - 2), s = f / t, sl = (__builtin_fma(-s, t, f) - s * tl) / t, z = s * s, y = 1 / 25.0;
  for (int i = 23; i >= 3; i -= 2) y = y * z + 1.0 / i;
  *e = k;
  double h = 2 * s, m = 2 * s * z * y, r = h + m;
  *lo = (h - r) + m + 2 * sl;
  return r;
}
static int lsp(double x, double *r) {                                     /* 特別な値 */
  if (x != x) { *r = x; return 1; }
  if (!(__builtin_fabs(x) >= 0x1p-1022)) { *r = -INFINITY; return 1; }
  if (x < 0) { *r = NAN; return 1; }
  if (x == INFINITY) { *r = x; return 1; }
  return 0;
}
double log(double x) { double e, r; if (lsp(x, &r)) return r; r = lg(x, &e); return e * L2H + (r + e * L2L); }
double log2(double x) { double e, r; if (lsp(x, &r)) return r; r = lg(x, &e); return e + r * 1.4426950408889634; }
double log10(double x) { double e, r; if (lsp(x, &r)) return r; r = lg(x, &e); return e * 0.30102999566398120 + r * 0.43429448190325183; }
double pow(double x, double y) {
  if (y == 0 || x == 1) return 1;
  if (x != x || y != y) return x + y;
  double ay = __builtin_fabs(y); int in = __builtin_floor(y) == y, odd = in && ay < 0x1p53 && ((long)ay & 1);
  if (in && ay <= 64) {                                                   /* 小さい整数乗は掛けるだけ (3^4 などがぴったり合う) */
    double r = 1, b = x; for (long n = ay; n; n >>= 1, b *= b) if (n & 1) r *= b;
    return y < 0 ? 1 / r : r;
  }
  if (x < 0 && !in && x != -INFINITY) return NAN;
  double ax = __builtin_fabs(x), r;
  if (ay == INFINITY) r = ax == 1 ? 1 : (ax > 1) == (y > 0) ? INFINITY : 0;
  else if (ax < 0x1p-1022 || ax == INFINITY) r = (ax == INFINITY) == (y > 0) ? INFINITY : 0;
  else {
    double e, ll, l = lg2(ax, &e, &ll), a = l * 1.4426950408889634, al = __builtin_fma(l, 1.4426950408889634, -a) + l * 2.0355273740931033e-17 + ll * 1.4426950408889634;
    double h = e + a, lo = (e - h) + a + al;                              /* log2 を2つに分けて持つ */
    double p = y * h, pl = __builtin_fma(y, h, -p) + y * lo;
    r = exp2_(p, pl);
  }
  return x < 0 && odd ? -r : r;
}
static double trig(double x, long q) {
  if (x - x != 0) return NAN;
  if (__builtin_fabs(x) > 1e9) x = fmod(x, 6.2831853071795865);            /* ここから先は正しくない。-1〜1 には収まる */
  double n = __builtin_floor(x * 0.63661977236758134 + 0.5);
  double r = __builtin_fma(-n, 0x1.921fb54442d18p0, x), t = n * 0x1.1a62633145c07p-54; q += (long)n;
  double y = r - t, z = y * y, w = (r - y) - t;
  if (q & 1) {
    double c = z * (-1 / 6402373705728000.0); static const double k[] = {1 / 20922789888000.0, -1 / 87178291200.0, 1 / 479001600.0, -1 / 3628800.0, 1 / 40320.0, -1 / 720.0, 1 / 24.0};
    for (int i = 0; i < 7; i++) c = i ? c * z + k[i] : c + k[i];
    double h = 0.5 * z, a = 1 - h; y = a + (((1 - a) - h) + (z * z * c - y * w));
  } else {
    double s = -1 / 121645100408832000.0; static const double k[] = {1 / 355687428096000.0, -1 / 1307674368000.0, 1 / 6227020800.0, -1 / 39916800.0, 1 / 362880.0, -1 / 5040.0, 1 / 120.0, -1 / 6.0};
    for (int i = 0; i < 8; i++) s = s * z + k[i];
    y = y + (y * z * s + w * (1 - 0.5 * z));
  }
  return q & 2 ? -y : y;
}
double sin(double x) { return x == 0 ? x : trig(x, 0); }
double cos(double x) { return trig(x, 1); }
double tan(double x) { return x == 0 ? x : trig(x, 0) / trig(x, 1); }
double exp2(double x) { return exp2_(x, 0); }                             /* pow(2, x) はコンパイラがこれに変える */
double exp10(double x) { return pow(10, x); }
