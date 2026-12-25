/* Native o32 test. Run with checkcis.s so both FP return registers are read. */
#include <errno.h>
#include <math.h>
#include <stdio.h>

extern int swapINX(int), swapRM(int);
extern double exp__E(double, double), log__L(double);
extern double z_abs_(const double *);
extern float c_abs_(const float *);
extern void checkcis(double, double *);
extern double __sqrt(double);
extern float __sqrtf(float);
extern double __set_arg_val(int, const char *, double, double, double, int);
extern double __set_res_val(int, const char *, double, double, int);
extern double __set_err_val(int, const char *, double, int, int);
extern double __gamma_err_val(int, const char *, double, int);
extern double __hypot_err_val(int, const char *, double, double, int);
extern double __remainder(double, double);
extern double __logb(double);
extern int __finite(double);
extern const double __libm_inf_d, __libm_neginf_d, __libm_qnan_d;
extern const float __libm_inf_f, __libm_neginf_f, __libm_qnan_f;
static int failures;
static int checks;

static void check(const char *name, double got, double want, double tolerance)
{
    ++checks;
    if (!(fabs(got - want) <= tolerance)) {
        printf("libm %s got %.17g expected %.17g\n", name, got, want);
        ++failures;
    }
}

#define NEAR(x,y,t) check(#x, (x), (y), (t))
#define EXACT(x,y) NEAR(x,y,0)

/* A numeric comparison alone cannot distinguish the two IEEE zeros. */
static void zero(const char *name, double value, unsigned sign)
{
    union { double d; unsigned w[2]; } result;
    result.d = value;
    ++checks;
    if (result.w[0] != (sign << 31) || result.w[1] != 0) {
        printf("libm %s got %08x%08x expected %c0\n", name,
               result.w[0], result.w[1], sign ? '-' : '+');
        ++failures;
    }
}
#define POSZERO(x) zero(#x, (x), 0)
#define NEGZERO(x) zero(#x, (x), 1)

int main(void)
{
    double z[4] = {3, 4};
    float c[2] = {3, 4};
    struct __cabs_s zd = {3, 4};
    struct __fcabs_s zf = {3, 4};
    int mode, sticky;
    volatile double x = 0.5, seven = 7., two = 2.;
    union { unsigned bits[2]; double d; } negative_zero = {{0x80000000, 0}};
    double err;

    NEAR(sin(x), 0.479425538604203, 1.e-15);
    NEAR(cos(x), 0.8775825618903727, 1.e-15);
    NEAR(atan2(1., -1.), 2.356194490192345, 1.e-14);
    NEAR(exp(1.), 2.718281828459045, 1.e-14);
    NEAR(log(2.), 0.6931471805599453, 1.e-15);
    NEAR(pow(2., 10.), 1024., 1.e-12);
    NEAR(log1p(expm1(1.e-12)), 1.e-12, 1.e-26);
    NEAR(asin(x), 0.5235987755982989, 1.e-15);
    NEAR(acos(x), 1.0471975511965977, 1.e-15);
    NEAR(atan(x), 0.4636476090008061, 1.e-15);
    NEAR(tan(x), 0.5463024898437905, 1.e-15);
    NEAR(sinh(x), 0.5210953054937474, 1.e-15);
    NEAR(cosh(x), 1.1276259652063807, 1.e-15);
    NEAR(tanh(x), 0.4621171572600097, 1.e-15);
    NEAR(log10(x), -0.3010299956639812, 1.e-15);
    NEAR(asinh(x), 0.48121182505960347, 1.e-15);
    NEAR(acosh(2.), 1.3169578969248167, 1.e-14);
    NEAR(atanh(x), 0.5493061443340549, 1.e-15);
    NEAR(cbrt(-27.), -3., 1.e-15);
    NEAR(cbrt(1.e-300), 1.e-100, 1.e-114);
    NEAR(asinh(-1.e100), -230.95165647996452, 1.e-12);
    NEAR(acosh(1.e100), 230.95165647996452, 1.e-12);
    NEAR(atanh(1.e-18), 1.e-18, 1.e-33);
    NEAR(erf(0.5), 0.5204998778130465, 1.e-14);
    NEAR(erfc(x), 0.4795001221869535, 1.e-14);
    NEAR(j0(12.), 0.04768931079683354, 1.e-14);
    NEAR(j1(1.), 0.4400505857449335, 1.e-14);
    NEAR(jn(3, 1.), 0.0195633539826684, 1.e-14);
    NEAR(y0(1.), 0.0882569642156770, 1.e-14);
    NEAR(y1(1.), -0.7812128213002887, 1.e-14);
    NEAR(yn(2, 1.), -1.6506826068162544, 1.e-14);
    NEAR(lgamma(5.), 3.1780538303479458, 1.e-14);
    NEAR(gamma(-0.5), 1.2655121234846454, 1.e-14);
    EXACT(signgam, -1.);
    NEAR(exp__E(0.25,0.), 0.034025416687741484, 1.e-16);
    NEAR(log__L(0.01), 0.006706954621511613, 1.e-16);

    EXACT(sqrt(9.), 3.);
    EXACT(sqrtf(16.0f), 4.);
    EXACT(hypot(3., 4.), 5.);
    EXACT(hypotf(3.f, 4.f), 5.);
    EXACT(cabs(zd), 5.);
    EXACT(fcabs(zf), 5.);
    EXACT(z_abs_(z), 5.);
    EXACT(c_abs_(c), 5.);
    EXACT(fmod(-7., 2.), -1.);
    EXACT(remainder(seven, two), -1.);
    EXACT(__remainder(seven, two), -1.);
    EXACT(drem(5., two), 1.);
    EXACT(drem(3., two), -1.);
    EXACT(drem(7.5, two), -0.5);
    EXACT(ceil(-1.25), -1.);
    EXACT(floor(-1.25), -2.);
    EXACT(trunc(-1.25), -1.);
    EXACT(ceilf(1.25f), 2.);
    EXACT(floorf(-1.25f), -2.);
    EXACT(truncf(-1.25f), -1.);
    EXACT(fabsf(-1.25f), 1.25);
    EXACT(fmodf(-7.f, 2.f), -1.);
    EXACT(copysign(1., negative_zero.d), -1.);
    /* Match the Foundation o32 results, including negative zero inputs. */
    POSZERO(ceil(-0.25));
    POSZERO(ceilf(-0.25f));
    POSZERO(trunc(-0.25));
    POSZERO(truncf(-0.25f));
    POSZERO(floor(0.25));
    POSZERO(floorf(0.25f));
    POSZERO(ceil(negative_zero.d));
    POSZERO(ceilf((float)negative_zero.d));
    POSZERO(trunc(negative_zero.d));
    POSZERO(truncf((float)negative_zero.d));
    POSZERO(floor(negative_zero.d));
    POSZERO(floorf((float)negative_zero.d));
    EXACT(floor(-0.25), -1.);
    EXACT(floorf(-0.25f), -1.);
    EXACT(ceil(0.25), 1.);
    EXACT(ceilf(0.25f), 1.);
    EXACT(__logb(128.), 7.);
    EXACT(__finite(x), 1.);
    NEAR(sinf(0.5f), 0.47942554, 1.e-7);
    NEAR(cosf(0.5f), 0.87758256, 1.e-7);
    NEAR(tanf(0.5f), 0.54630249, 1.e-7);
    NEAR(asinf(0.5f), 0.52359878, 1.e-7);
    NEAR(acosf(0.5f), 1.04719755, 1.e-7);
    NEAR(atanf(0.5f), 0.46364761, 1.e-7);
    NEAR(atan2f(1.f, -1.f), 2.35619449, 2.e-7);
    NEAR(sinhf(0.5f), 0.52109531, 1.e-7);
    NEAR(coshf(0.5f), 1.12762597, 1.e-7);
    NEAR(tanhf(0.5f), 0.46211716, 1.e-7);
    NEAR(expf(1.f), 2.71828183, 2.e-7);
    NEAR(logf(2.f), 0.69314718, 1.e-7);
    NEAR(log10f(0.5f), -0.30103000, 1.e-7);
    NEAR(log1pf(expm1f(1.e-7f)), 1.e-7, 1.e-13);
    NEAR(powf(2.0f, 3.0f), 8., 1.e-6);
    checkcis(x, z);
    NEAR(z[0], cos(x), 1.e-15);
    NEAR(z[1], sin(x), 1.e-15);
    NEAR(z[2], cos(x), 1.e-15);
    NEAR(z[3], sin(x), 1.e-15);
    mode = swapRM(0);
    EXACT(rint(2.5), 2.);
    POSZERO(rint(-0.25));
    POSZERO(rint(0.25));
    POSZERO(rint(0.0));
    NEGZERO(rint(negative_zero.d));
    EXACT(swapRM(1), 0.);
    POSZERO(rint(-0.25));
    POSZERO(rint(0.25));
    POSZERO(rint(0.0));
    NEGZERO(rint(negative_zero.d));
    EXACT(swapRM(2), 1.);
    EXACT(rint(2.25), 3.);
    POSZERO(rint(-0.25));
    EXACT(rint(0.25), 1.);
    POSZERO(rint(0.0));
    NEGZERO(rint(negative_zero.d));
    EXACT(swapRM(3), 2.);
    EXACT(rint(-2.25), -3.);
    EXACT(rint(-0.25), -1.);
    NEGZERO(rint(0.25));
    NEGZERO(rint(0.0));
    NEGZERO(rint(negative_zero.d));
    EXACT(swapRM(mode), 3.);
    sticky = swapINX(0);
    EXACT(swapINX(1), 0.);
    EXACT(swapINX(0), 1.);
    swapINX(sticky);
    errno = 0;
    err = __sqrt(-1.);
    EXACT(errno, EDOM);
    EXACT(err != err, 1.);
    errno = 0;
    err = __sqrtf(-1.0f);
    EXACT(errno, EDOM);
    EXACT(err != err, 1.);
    EXACT(__finite(err), 0.);
    EXACT(__finite(__libm_inf_d), 0.);
    EXACT(__libm_inf_d > 0. && __libm_neginf_d == -__libm_inf_d, 1.);
    EXACT(__libm_qnan_d != __libm_qnan_d, 1.);
    EXACT(__finite(__libm_inf_f), 0.);
    EXACT(__libm_inf_f > 0.f && __libm_neginf_f == -__libm_inf_f, 1.);
    EXACT(__libm_qnan_f != __libm_qnan_f, 1.);
    /* The old o32 interfaces carry their error codes on the stack. */
    errno = 0;
    err = __set_arg_val(DOMAIN, "check", 1., 2., 3., EDOM);
    EXACT(errno, EDOM);
    EXACT(err, 3.);
    err = __set_res_val(UNDERFLOW, "check", 1., -2., ERANGE);
    EXACT(errno, ERANGE);
    EXACT(err, -2.);
    err = __set_err_val(DOMAIN, "check", 1., EDOM, 0);
    EXACT(errno, EDOM);
    EXACT(err != err, 1.);
    err = __set_err_val(OVERFLOW, "check", 1., ERANGE, 1);
    EXACT(errno, ERANGE);
    EXACT(err < 0. && !__finite(err), 1.);
    err = __gamma_err_val(SING, "gamma", 0., EDOM);
    EXACT(errno, EDOM);
    EXACT(err > 0. && !__finite(err), 1.);
    err = __hypot_err_val(OVERFLOW, "hypot", 1., 2., ERANGE);
    EXACT(errno, ERANGE);
    EXACT(err > 0. && !__finite(err), 1.);
    printf("IP64 libm checks=%d failures=%d\n", checks, failures);
    return failures != 0;
}
