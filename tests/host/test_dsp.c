/*
 * Host unit tests for source/dsp.c (PowerQuad FFT, cosine, accelerometer).
 *
 * The real PowerQuad cannot run on a PC, so fakes.c replaces it with an
 * exact fixed-point DFT. The point is to check the code around the engine:
 * fixed-point scaling, the engine-gain calibration, the real-FFT symmetry,
 * the normalisation of the inverse, the argument checks.
 *
 * Usage: test_dsp <0|1>   1 = the fake engine scales its output by 1/N
 */
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>

#include "board.h"
#include "fsl_powerquad.h"
#include "dsp.h"

/* sysdep.h maps the math functions to their float versions (FLOAT32):
 * the reference computations below must stay in double. */
#undef fabs
#undef cos
#undef sin

/* Accepted relative errors. The engine works in 32-bit fixed point; when it
 * scales its output by 1/N, a round trip through two transforms loses a few
 * more bits (about 2e-5 at 512 points), still far below what a float32
 * calculator displays. */
#define TOL_FFT        1e-5
#define TOL_ROUNDTRIP  1e-4

extern jmp_buf fake_error_jump;
extern char fake_error_text[256];

static Calc calc_instance;
static Calc *cc = &calc_instance;
static int failures = 0;

#define CHECK(cond, ...)                                     \
    do {                                                     \
        if (!(cond)) {                                       \
            failures++;                                      \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);    \
            printf(__VA_ARGS__);                             \
            printf("\n");                                    \
        }                                                    \
    } while (0)

static header *vector(int n, int complex_values, double amplitude, unsigned seed)
{
    header *hd = complex_values ? new_cmatrix(cc, 1, n, "") : new_matrix(cc, 1, n, "");
    real *m = matrixof(hd);
    srand(seed);
    for (int i = 0; i < (complex_values ? 2 * n : n); i++)
        m[i] = (real)(amplitude * (2.0 * rand() / RAND_MAX - 1.0));
    return hd;
}

/* reference DFT in double: X[k] = sum x[t] exp(sign 2i pi k t / n) */
static void ref_dft(const real *x, int n, int complex_values, int sign, double *out)
{
    const double pi = 3.14159265358979323846;
    for (int k = 0; k < n; k++) {
        double re = 0.0, im = 0.0;
        for (int t = 0; t < n; t++) {
            double xr = complex_values ? x[2 * t] : x[t];
            double xi = complex_values ? x[2 * t + 1] : 0.0;
            double a = sign * 2.0 * pi * (double)((long)k * t % n) / n;
            re += xr * cos(a) - xi * sin(a);
            im += xr * sin(a) + xi * cos(a);
        }
        out[2 * k] = re;
        out[2 * k + 1] = im;
    }
}

/* max |a-b| / max |b| over 2n values */
static double rel_error(const real *a, const double *b, int count)
{
    double emax = 0.0, bmax = 0.0;
    for (int i = 0; i < count; i++) {
        if (fabs(a[i] - b[i]) > emax) emax = fabs(a[i] - b[i]);
        if (fabs(b[i]) > bmax) bmax = fabs(b[i]);
    }
    return bmax > 0.0 ? emax / bmax : emax;
}

static void test_fft(int n, int complex_values, double amplitude)
{
    static double ref[2 * 512];
    header *x = vector(n, complex_values, amplitude, (unsigned)(n * 7 + complex_values));
    header *X;

    if (setjmp(fake_error_jump)) {
        CHECK(0, "pqfft n=%d raised: %s", n, fake_error_text);
        return;
    }
    X = mpqfft(cc, x);
    CHECK(X->type == s_cmatrix && dimsof(X)->c == n && dimsof(X)->r == 1, "pqfft n=%d: wrong result shape", n);
    ref_dft(matrixof(x), n, complex_values, -1, ref);
    double e = rel_error(matrixof(X), ref, 2 * n);
    CHECK(e < TOL_FFT, "pqfft n=%d %s amp=%g: relative error %.2e", n, complex_values ? "complex" : "real", amplitude, e);

    /* round trip: pqifft(pqfft(x)) == x */
    header *y = mpqifft(cc, X);
    real *xm = matrixof(x), *ym = matrixof(y);
    double emax = 0.0, xmax = 0.0;
    for (int i = 0; i < n; i++) {
        double xr = complex_values ? xm[2 * i] : xm[i];
        double xi = complex_values ? xm[2 * i + 1] : 0.0;
        emax = fmax(emax, fmax(fabs(ym[2 * i] - xr), fabs(ym[2 * i + 1] - xi)));
        xmax = fmax(xmax, fmax(fabs(xr), fabs(xi)));
    }
    CHECK(emax / xmax < TOL_ROUNDTRIP, "pqifft(pqfft(x)) n=%d: relative error %.2e", n, emax / xmax);
}

static void test_ifft_real_spectrum(void)
{
    static double ref[2 * 64];
    header *X = vector(64, 0, 3.0, 99);
    if (setjmp(fake_error_jump)) {
        CHECK(0, "pqifft raised: %s", fake_error_text);
        return;
    }
    header *x = mpqifft(cc, X);
    ref_dft(matrixof(X), 64, 0, +1, ref);
    for (int i = 0; i < 128; i++) ref[i] /= 64.0;
    double e = rel_error(matrixof(x), ref, 128);
    CHECK(e < TOL_FFT, "pqifft of a real spectrum: relative error %.2e", e);
}

static void expect_error(header *arg, header *(*f)(Calc *, header *), const char *what)
{
    if (setjmp(fake_error_jump)) {
        printf("  ok   %s -> \"%s\"\n", what, fake_error_text);
        return;
    }
    f(cc, arg);
    CHECK(0, "%s: no error raised", what);
}

static void test_cos(void)
{
    header *x = new_matrix(cc, 2, 6, "");
    real *m = matrixof(x);
    for (int i = 0; i < 12; i++) m[i] = (real)(i * 3.14159265358979 / 12.0 - 2.0);
    if (setjmp(fake_error_jump)) {
        CHECK(0, "pqcos raised: %s", fake_error_text);
        return;
    }
    header *y = mpqcos(cc, x);
    CHECK(y->type == s_matrix && dimsof(y)->r == 2 && dimsof(y)->c == 6, "pqcos: wrong result shape");
    for (int i = 0; i < 12; i++)
        CHECK(fabs(matrixof(y)[i] - cos(m[i])) < 1e-6, "pqcos element %d", i);
    header *s = mpqcos(cc, new_real(cc, (real)(3.14159265358979 / 3.0), ""));
    CHECK(s->type == s_real && fabs(*realof(s) - 0.5) < 1e-6, "pqcos(pi/3) = %g", (double)*realof(s));
}

static void test_accel(void)
{
    fake_accel_raw[0] = -512;  /* -0.5 g */
    fake_accel_raw[1] = 256;   /* +0.25 g */
    fake_accel_raw[2] = 1024;  /* +1 g */
    if (setjmp(fake_error_jump)) {
        CHECK(0, "accel raised: %s", fake_error_text);
        return;
    }
    header *a = maccel(cc, NULL);
    real *m = matrixof(a);
    CHECK(a->type == s_matrix && dimsof(a)->c == 3, "accel: wrong result shape");
    CHECK(m[0] == (real)-0.5 && m[1] == (real)0.25 && m[2] == (real)1.0,
          "accel = [%g %g %g]", (double)m[0], (double)m[1], (double)m[2]);
    CHECK(fake_accel_ctrl1 & 1, "accel: sensor left in standby");
}

int main(int argc, char **argv)
{
    fake_pq_divide_by_n = (argc > 1 && argv[1][0] == '1');
    printf("PowerQuad fake: output %s\n", fake_pq_divide_by_n ? "scaled by 1/N" : "not scaled");

    for (int n = 16; n <= 512; n *= 2) {
        test_fft(n, 0, 1.0);
        test_fft(n, 1, 1.0);
    }
    test_fft(256, 0, 32767.0);  /* audio-like amplitude */
    test_fft(64, 1, 1e-3);      /* small values: the scaling must not lose them */
    test_ifft_real_spectrum();

    expect_error(new_matrix(cc, 1, 8, ""), mpqfft, "pqfft of 8 points");
    expect_error(new_matrix(cc, 1, 24, ""), mpqfft, "pqfft of 24 points");
    expect_error(new_matrix(cc, 1, 1024, ""), mpqfft, "pqfft of 1024 points");
    expect_error(new_matrix(cc, 2, 16, ""), mpqfft, "pqfft of a 2x16 matrix");

    test_cos();
    test_accel();

    CHECK(fake_pq_saturations == 0, "the engine saturated %d times", fake_pq_saturations);
    CHECK(fake_pq_format_errors == 0, "%d transforms ran without the q31 machine format", fake_pq_format_errors);

    printf("%s (%d failure%s)\n", failures ? "FAILED" : "PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
