/* IRIX o32 interfaces missing from the Open64 scalar build. */
#include <errno.h>
#include <svr4_math.h>

extern double fabs(double), frexp(double, int *), ldexp(double, int);
extern int _finite(double);
extern double _logb(double), _modf(double, double *), _sqrt_d(double);
extern float _sqrt_s(float);
extern double __log(double), __log1p(double), __exp(double), __hypot(double, double);
extern float __hypotf(float, float);
extern const double __libm_inf_d, __libm_qnan_d;
extern const float __libm_qnan_f;

#pragma weak fabsf = __fabsf
#pragma weak copysign = __copysign
#pragma weak sqrt = __sqrt
#pragma weak sqrtf = __sqrtf
#pragma weak fsqrt = __sqrtf
#pragma weak ceil = __ceil
#pragma weak ceilf = __ceilf
#pragma weak fceil = __ceilf
#pragma weak floor = __floor
#pragma weak floorf = __floorf
#pragma weak ffloor = __floorf
#pragma weak trunc = __trunc
#pragma weak truncf = __truncf
#pragma weak ftrunc = __truncf
#pragma weak rint = __rint
#pragma weak c_abs_ = __c_abs_
#pragma weak z_abs_ = __z_abs_

int __finite(double x) { return _finite(x); }
double __logb(double x) { return _logb(x); }

/* IRIX exports this entry as a strong symbol. Open64 makes it weak. */
extern double __drem(double, double);
double __remainder(double x, double y) { return __drem(x, y); }

float __fabsf(float x)
{
    union { float f; unsigned u; } a;
    a.f = x;
    a.u &= 0x7fffffff;
    return a.f;
}

double __copysign(double x, double y)
{
    union { double d; unsigned w[2]; } a, b;
    a.d = x;
    b.d = y;
    a.w[0] = (a.w[0] & 0x7fffffff) | (b.w[0] & 0x80000000);
    return a.d;
}

double __sqrt(double x)
{
    if (x >= 0.0) return _sqrt_d(x);
    errno = EDOM;
    return __libm_qnan_d;
}

float __sqrtf(float x)
{
    if (x >= 0.0f) return _sqrt_s(x);
    errno = EDOM;
    return __libm_qnan_f;
}

double __trunc(double x)
{
    double i;
    /* SGI o32 trunc clears both words for |x| < 1, even for -0.
       libc modf preserves the sign, which would also change ceil. */
    if (fabs(x) < 1.0) return 0.0;
    _modf(x, &i);
    return i;
}

double __floor(double x)
{
    double i = __trunc(x);
    return x < i ? i - 1.0 : i;
}

double __ceil(double x)
{
    double i = __trunc(x);
    return x > i ? i + 1.0 : i;
}

float __floorf(float x) { return (float)__floor(x); }
float __ceilf(float x) { return (float)__ceil(x); }
float __truncf(float x) { return (float)__trunc(x); }

/* At 2^52 one ulp is 1. Use the current FCSR rounding mode on addition. */
double __rint(double x)
{
    volatile double y;
    double shift;
    if (!(fabs(x) < 4503599627370496.0)) return x;
    shift = __copysign(4503599627370496.0, x);
    /* SGI preserves an input of -0. For all other small arguments the
       subtraction determines the zero sign, including +0 rounded down. */
    if (x == 0.0 && shift < 0.0) return x;
    y = shift + x;
    return y - shift;
}

float __c_abs_(const float *z) { return __hypotf(z[0], z[1]); }
double __z_abs_(const double *z) { return __hypot(z[0], z[1]); }

#pragma weak asinh = __asinh
#pragma weak acosh = __acosh
#pragma weak atanh = __atanh
#pragma weak cbrt = __cbrt

/* Avoid cancellation near zero and overflow when squaring large inputs. */
static const double ln2 = 0.69314718055994530942;

double __asinh(double x)
{
    double a = fabs(x), y;
    if (a < 1.e-10) return x;
    if (a > 1.e10) y = __log(a) + ln2;
    else y = __log1p(a + a * a / (1.0 + __hypot(1.0, a)));
    return __copysign(y, x);
}

double __acosh(double x)
{
    double t = x - 1.0;
    if (x < 1.0) {
        errno = EDOM;
        return __libm_qnan_d;
    }
    if (x > 1.e10) return __log(x) + ln2;
    return __log1p(t + __sqrt(t * (x + 1.0)));
}

double __atanh(double x)
{
    double a = fabs(x);
    if (a < 1.e-10) return x;
    if (a > 1.0) {
        errno = EDOM;
        return __libm_qnan_d;
    }
    if (a == 1.0) {
        errno = ERANGE;
        return __copysign(__libm_inf_d, x);
    }
    return __copysign(0.5 * __log1p(2.0 * a / (1.0 - a)), x);
}

double __cbrt(double x)
{
    double a, y;
    int e;
    if (x == 0.0 || !_finite(x)) return x;
    a = frexp(fabs(x), &e);
    a = ldexp(a, e % 3);
    y = __exp(__log(a) / 3.0);
    y += (a / (y * y) - y) / 3.0;
    return __copysign(ldexp(y, e / 3), x);
}

/* Historical reduced-argument kernels used by old statically compiled
 * callers. Keep the correction terms separate from the leading terms. */
#pragma weak exp__E = __exp__E
#pragma weak log__L = __log__L
double __exp__E(double x, double c)
{
    /* exp(x+c) - 1 - x, |x| <= log(2)/2, c is the reduction tail. */
    int i;
    double t = 1.0;
    for (i = 16; i >= 3; --i) t = 1.0 + x * t / i;
    return (0.5 * x * x) * t + c * __exp(x);
}

double __log__L(double z)
{
    /* 2*(atanh(s)/s - 1), z = s*s <= (sqrt(2)-1)^4. */
    int i;
    double t = 0.0;
    for (i = 25; i >= 3; i -= 2) t = 2.0 / i + z * t;
    return z * t;
}

/* SVR4 error entry points used by pre-6.5 o32 objects. */
#pragma weak matherr = __matherr
#pragma weak set_arg_val = __set_arg_val
#pragma weak set_res_val = __set_res_val
#pragma weak set_err_val = __set_err_val
#pragma weak gamma_err_val = __gamma_err_val
#pragma weak hypot_err_val = __hypot_err_val
struct exception;
int __matherr(struct exception *p) { return 0; }

double __set_arg_val(int type, const char *name, double x, double y,
                     double result, int error)
{
    if (x != x || y != y) {
        errno = EDOM;
        return __libm_qnan_d;
    }
    errno = error;
    return result;
}

double __set_res_val(int type, const char *name, double x, double result, int error)
{
    return __set_arg_val(type, name, x, 0, result, error);
}

double __set_err_val(int type, const char *name, double x, int error, int negative)
{
    double result = negative ? -__libm_inf_d : __libm_inf_d;
    if (type == DOMAIN) result = __libm_qnan_d;
    if (type == UNDERFLOW) result = 0;
    return __set_res_val(type, name, x, result, error);
}

double __gamma_err_val(int type, const char *name, double x, int error)
{
    errno = error;
    return __libm_inf_d;
}

double __hypot_err_val(int type, const char *name, double x, double y, int error)
{
    errno = error;
    return __libm_inf_d;
}
