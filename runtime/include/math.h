#ifndef _MATH_H
#define _MATH_H
#define HUGE_VAL __builtin_huge_val()
#define INFINITY __builtin_inff()
#define NAN __builtin_nanf("")
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define signbit(x) __builtin_signbit(x)
#define M_PI 3.14159265358979323846
double fabs(double); float fabsf(float); double floor(double); float floorf(float); double ceil(double); double trunc(double); double fmod(double, double); double sqrt(double); float sqrtf(float); float sinf(float); float cosf(float); float tanf(float); float ceilf(float); float truncf(float); float fmaxf(float, float); float fminf(float, float); double copysign(double, double); double pow(double, double); double fmax(double, double); double fmin(double, double); int ilogb(double); double sin(double); double cos(double); double exp(double); double log(double); double log2(double); double exp2(double); double exp10(double); double log10(double); double tan(double);
double asin(double); double acos(double); double atan(double); double atan2(double, double); double sinh(double); double cosh(double); double tanh(double);
double hypot(double, double); double cbrt(double); double expm1(double); double log1p(double); double rint(double); double round(double); long lround(double);
double frexp(double, int *); double ldexp(double, int); double scalbn(double, int); double modf(double, double *);
#define isfinite(x) __builtin_isfinite(x)
float asinf(float); float acosf(float); float atanf(float); float atan2f(float, float); float expf(float); float logf(float); float powf(float, float); float fmodf(float, float); float hypotf(float, float); float roundf(float);
#endif
