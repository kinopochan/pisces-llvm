/* math2.c -- double の数学関数の続き: 逆三角関数、双曲線関数、指数と仮数の出し入れ、fmod。誤差は数 ulp */
#include <math.h>
typedef union { double d; unsigned long u; } du;
#define ABS __builtin_fabs
/* atan(i/16) を上下2つに分けて */
static const double at[17][2] = { {0x0.0p+0, 0x0.0p+0}, {0x1.ff55bb72cfdeap-5, -0x1.c934d86d23f1dp-60}, {0x1.fd5ba9aac2f6ep-4, -0x1.cd37686760c17p-59},
    {0x1.7b97b4bce5b02p-3, 0x1.347b0b4f881cap-58}, {0x1.f5b75f92c80ddp-3, 0x1.8ab6e3cf7afbdp-57}, {0x1.362773707ebccp-2, -0x1.963a544b672d8p-57},
    {0x1.6f61941e4def1p-2, -0x1.c63aae6f6e918p-56}, {0x1.a64eec3cc23fdp-2, -0x1.24dec1b50b7ffp-56}, {0x1.dac670561bb4fp-2, 0x1.a2b7f222f65e2p-56},
    {0x1.0657e94db30d0p-1, -0x1.d5b495f6349e6p-56}, {0x1.1e00babdefeb4p-1, -0x1.928df287a668fp-58}, {0x1.345f01cce37bbp-1, 0x1.1021137c71102p-55},
    {0x1.4978fa3269ee1p-1, 0x1.2419a87f2a458p-56}, {0x1.5d58987169b18p-1, 0x1.0028e4bc5e7cap-57}, {0x1.700a7c5784634p-1, -0x1.8c34d25aadef6p-56},
    {0x1.819d0b7158a4dp-1, -0x1.bf76229d3b917p-56}, {0x1.921fb54442d18p-1, 0x1.1a62633145c07p-55} };
static const double PH = 0x1.921fb54442d18p+0, PL = 0x1.1a62633145c07p-54;               /* pi/2 */
static double at2(double y, double x)                                     /* 0 <= y, 0 <= x。atan(y / x) */
{
    int sw = y > x, i; double a = sw ? x : y, b = sw ? y : x, q, n, d, t, tl, z, r, h, l;
    if (b == 0) return 0;
    if (a == __builtin_inf()) q = 1, a = b = 1; else { if (b > 0x1p1000) a *= 0x1p-60, b *= 0x1p-60; else if (b < 0x1p-900) a *= 0x1p100, b *= 0x1p100; q = a / b; }
    if (b == __builtin_inf()) q = 0, a = 0, b = 1;
    i = q * 16 + 0.5; h = i / 16.0;                                       /* tan(A - B) = (q - h) / (1 + q h) */
    n = __builtin_fma(-h, b, a); d = __builtin_fma(h, a, b); t = n / d; tl = __builtin_fma(-t, d, n) / d; z = t * t;
    r = t * z * (-1 / 3.0 + z * (1 / 5.0 + z * (-1 / 7.0 + z * (1 / 9.0 + z * (-1 / 11.0 + z * (1 / 13.0))))));
    h = at[i][0]; l = at[i][1] + tl + r;
    if (sw) { double s = PH - h, e = PH - s - h; return s - (t - (e + PL - l)); }
    return h + (t + l);
}
double atan2(double y, double x)
{
    if (x != x || y != y) return x + y;
    double r = at2(ABS(y), ABS(x)); if (__builtin_signbit(x)) r = x == 0 && y == 0 ? 2 * PH : 2 * PH - (r - 2 * PL); else if (y == 0) r = 0;
    return __builtin_copysign(r, y);
}
double atan(double x) { return x == 0 || x != x ? x : __builtin_copysign(at2(ABS(x), 1), x); }
double asin(double x) { double a = ABS(x); return !(a <= 1) ? NAN : a < 0x1p-27 ? x : __builtin_copysign(at2(a, __builtin_sqrt((1 - a) * (1 + a))), x); }
double acos(double x) { double a = ABS(x), r; if (!(a <= 1)) return NAN; r = at2(__builtin_sqrt((1 - a) * (1 + a)), a); return x < 0 ? 2 * PH - (r - 2 * PL) : r; }
double hypot(double x, double y)
{
    double a = ABS(x), b = ABS(y), s = 1;
    if (a == __builtin_inf() || b == __builtin_inf()) return __builtin_inf();
    if (a < b) { double t = a; a = b; b = t; }
    if (a > 0x1p500) a *= 0x1p-600, b *= 0x1p-600, s = 0x1p600; else if (a < 0x1p-400) a *= 0x1p600, b *= 0x1p600, s = 0x1p-600;
    return s * __builtin_sqrt(__builtin_fma(a, a, b * b));
}
double expm1(double x) { if (ABS(x) > 0.3) return exp(x) - 1; double y = 1 / 1307674368000.0; static const double c[] = {1 / 87178291200.0, 1 / 6227020800.0, 1 / 479001600.0, 1 / 39916800.0, 1 / 3628800.0, 1 / 362880.0, 1 / 40320.0, 1 / 5040.0, 1 / 720.0, 1 / 120.0, 1 / 24.0, 1 / 6.0, 0.5}; for (int i = 0; i < 13; i++) y = y * x + c[i]; return x + x * x * y; }
double log1p(double x) { double u = 1 + x; return u == 0 ? -INFINITY : u == 1 || u == __builtin_inf() ? x : log(u) + (x - (u - 1)) / u; }
double sinh(double x) { double a = ABS(x), r; if (a > 709) { r = exp(a / 2); r = r / 2 * r; } else { double t = expm1(a); r = (t + t / (t + 1)) / 2; } return __builtin_copysign(r, x); }
double cosh(double x) { double a = ABS(x), t; if (a > 709) { t = exp(a / 2); return t / 2 * t; } t = exp(a); return (t + 1 / t) / 2; }
double tanh(double x) { double a = ABS(x), t; if (x != x) return x; if (a > 22) return __builtin_copysign(1, x); t = expm1(2 * a); return __builtin_copysign(t / (t + 2), x); }
double cbrt(double x) { double a = ABS(x), r; if (!(a > 0) || a == __builtin_inf()) return x; r = pow(a, 1 / 3.0); r -= (r * r * r - a) / (3 * r * r); return __builtin_copysign(r, x); }
double rint(double x) { return __builtin_rint(x); }
double round(double x) { double t = __builtin_trunc(x); return __builtin_copysign(ABS(x - t) >= 0.5 ? t + __builtin_copysign(1, x) : t, x); }
long lround(double x) { return round(x); }
double frexp(double x, int *e)
{
    du u = {x}; int k = u.u >> 52 & 2047; unsigned long m = u.u << 12 >> 12;
    *e = 0; if (k == 2047 || (!k && !m)) return x;
    if (!k) { int s = __builtin_clzl(m) - 11; m = m << s << 12 >> 12; k = 1 - s; }      /* 非正規化数 */
    *e = k - 1022; u.u = (u.u >> 63 << 63) | 1022ul << 52 | m; return u.d;
}
double ldexp(double x, int e)
{
    if (e > 1023) { x *= 0x1p1023; e -= 1023; if (e > 1023) { x *= 0x1p1023; e -= 1023; if (e > 1023) e = 1023; } }
    else if (e < -1022) { x *= 0x1p-1022 * 0x1p53; e += 1022 - 53; if (e < -1022) { x *= 0x1p-1022 * 0x1p53; e += 1022 - 53; if (e < -1022) e = -1022; } }
    return x * (du){.u = (unsigned long)(e + 1023) << 52}.d;
}
double scalbn(double x, int e) { return ldexp(x, e); }
double modf(double x, double *i) { *i = __builtin_trunc(x); return __builtin_copysign(ABS(x) == __builtin_inf() ? 0 : x - *i, x); }
double fmod(double x, double y)                                           /* 割り算の筆算。答えはぴったり */
{
    du a = {x}, b = {y}; unsigned long s = a.u >> 63 << 63, m, n; int e, f;
    a.u ^= s; b.u = b.u << 1 >> 1;
    if (x != x || y != y || a.u >> 52 == 2047 || !b.u) return NAN;
    if (a.u < b.u) return x;
    e = a.u >> 52; f = b.u >> 52; m = a.u << 12 >> 12; n = b.u << 12 >> 12;
    if (e) m |= 1ul << 52; else e = 1;
    if (f) n |= 1ul << 52; else f = 1;
    while (e > f) { int k = e - f > 11 ? 11 : e - f; m = (m % n) << k; e -= k; }         /* m < 2^53 なので、1度に11桁ずつ */
    m %= n; if (!m) return (du){.u = s}.d;
    while (!(m >> 52) && f > 1) { int k = __builtin_clzl(m) - 11; if (k > f - 1) k = f - 1; m <<= k; f -= k; }
    if (m >> 52) m += (unsigned long)(f - 1) << 52;
    a.u = s | m; return a.d;
}
/* float 版: double で計算して丸める */
#define F1(n) float n##f(float x) { return n(x); }
#define F2(n) float n##f(float x, float y) { return n(x, y); }
F1(asin) F1(acos) F1(atan) F1(exp) F1(log) F1(round) F2(atan2) F2(pow) F2(fmod) F2(hypot)
