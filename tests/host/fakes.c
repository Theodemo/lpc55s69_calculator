/*
 * Fakes for the host unit tests of source/dsp.c:
 *  - a PowerQuad that computes exact DFTs in int64 and returns them in
 *    int32, optionally scaled by 1/N, with junk in the upper half of a
 *    real FFT (only bins 0..N/2 are meaningful);
 *  - an MMA8652FC accelerometer behind the board I2C helpers;
 *  - the few calc stack functions that dsp.c calls.
 */
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "fsl_powerquad.h"
#include "funcs.h"

/* ------------------------------------------------------------------ */
/* PowerQuad                                                            */
/* ------------------------------------------------------------------ */
POWERQUAD_Type fake_pq;
int fake_pq_divide_by_n = 0;
int fake_pq_saturations = 0;
int fake_pq_format_errors = 0;
static pq_format_t machine = kPQ_Float;

void PQ_GetDefaultConfig(pq_config_t *config)
{
    memset(config, 0, sizeof(*config));
    config->inputAFormat = kPQ_Float;
    config->inputBFormat = kPQ_Float;
    config->outputFormat = kPQ_Float;
    config->tmpFormat = kPQ_Float;
    config->machineFormat = kPQ_Float;
    config->tmpBase = (uint32_t *)0xE0000000u;
}

void PQ_SetConfig(POWERQUAD_Type *base, const pq_config_t *config)
{
    (void)base;
    machine = config->machineFormat;
}

void PQ_WaitDone(POWERQUAD_Type *base) { (void)base; }

void PQ_CosF32(float *pSrc, float *pDst) { *pDst = cosf(*pSrc); }

static int32_t to_int32(double v)
{
    double r = nearbyint(v);
    if (r > 2147483647.0) { fake_pq_saturations++; return INT32_MAX; }
    if (r < -2147483648.0) { fake_pq_saturations++; return INT32_MIN; }
    return (int32_t)r;
}

/* in: n complex (re, im) or n real values; out: n complex (re, im) */
static void dft(uint32_t n, const int32_t *in, int real_in, int sign, int32_t *out, uint32_t bins)
{
    const double pi = 3.14159265358979323846;
    double scale = fake_pq_divide_by_n ? 1.0 / n : 1.0;

    if (machine != kPQ_32Bit) fake_pq_format_errors++;
    for (uint32_t k = 0; k < n; k++) {
        if (k >= bins) {               /* not computed by the engine */
            out[2 * k] = 0x7EADBEEF;
            out[2 * k + 1] = -0x7EADBEEF;
            continue;
        }
        double re = 0.0, im = 0.0;
        for (uint32_t t = 0; t < n; t++) {
            double xr = real_in ? in[t] : in[2 * t];
            double xi = real_in ? 0.0 : in[2 * t + 1];
            double a = sign * 2.0 * pi * (double)((k * t) % n) / n;
            re += xr * cos(a) - xi * sin(a);
            im += xr * sin(a) + xi * cos(a);
        }
        out[2 * k] = to_int32(re * scale);
        out[2 * k + 1] = to_int32(im * scale);
    }
}

void PQ_TransformCFFT(POWERQUAD_Type *b, uint32_t n, void *in, void *out) { (void)b; dft(n, in, 0, -1, out, n); }
void PQ_TransformRFFT(POWERQUAD_Type *b, uint32_t n, void *in, void *out) { (void)b; dft(n, in, 1, -1, out, n / 2 + 1); }
void PQ_TransformIFFT(POWERQUAD_Type *b, uint32_t n, void *in, void *out) { (void)b; dft(n, in, 0, +1, out, n); }

/* ------------------------------------------------------------------ */
/* MMA8652FC                                                            */
/* ------------------------------------------------------------------ */
int16_t fake_accel_raw[3] = {0, 0, 1024};
uint8_t fake_accel_ctrl1 = 0;

void BOARD_Accel_I2C_Init(void) {}

status_t BOARD_Accel_I2C_Send(uint8_t dev, uint32_t reg, uint8_t regsize, uint32_t value)
{
    (void)regsize;
    if (dev != 0x1D) return kStatus_Fail;
    if (reg == 0x2A) fake_accel_ctrl1 = (uint8_t)value;
    return kStatus_Success;
}

status_t BOARD_Accel_I2C_Receive(uint8_t dev, uint32_t reg, uint8_t regsize, uint8_t *rx, uint8_t len)
{
    (void)regsize;
    if (dev != 0x1D) return kStatus_Fail;
    if (reg == 0x0D && len == 1) { rx[0] = 0x4A; return kStatus_Success; }
    if (reg == 0x01 && len == 6) {
        for (int i = 0; i < 3; i++) {
            uint16_t v = (uint16_t)(fake_accel_raw[i] * 16); /* left-justified */
            rx[2 * i] = (uint8_t)(v >> 8);
            rx[2 * i + 1] = (uint8_t)v;
        }
        return kStatus_Success;
    }
    return kStatus_Fail;
}

/* ------------------------------------------------------------------ */
/* calc stack                                                           */
/* ------------------------------------------------------------------ */
jmp_buf fake_error_jump;
char fake_error_text[256];

void cc_error(Calc *cc, char *s, ...)
{
    va_list ap;
    (void)cc;
    va_start(ap, s);
    vsnprintf(fake_error_text, sizeof(fake_error_text), s, ap);
    va_end(ap);
    longjmp(fake_error_jump, 1);
}

header *getvalue(Calc *cc, header *hd) { (void)cc; return hd; }

void getmatrix(header *hd, int *r, int *c, real **m)
{
    if (hd->type == s_real || hd->type == s_complex) {
        *r = *c = 1;
        *m = realof(hd);
    } else {
        *r = dimsof(hd)->r;
        *c = dimsof(hd)->c;
        *m = matrixof(hd);
    }
}

static header *alloc(stacktyp type, size_t size)
{
    header *hd = calloc(1, sizeof(header) + size);
    hd->type = type;
    hd->size = (int)(sizeof(header) + size);
    return hd;
}

header *new_real(Calc *cc, real x, char *name)
{
    (void)cc; (void)name;
    header *hd = alloc(s_real, sizeof(real));
    *realof(hd) = x;
    return hd;
}

header *new_matrix(Calc *cc, int rows, int cols, char *name)
{
    (void)cc; (void)name;
    header *hd = alloc(s_matrix, matrixsize(cols, rows));
    dimsof(hd)->r = rows;
    dimsof(hd)->c = cols;
    return hd;
}

header *new_cmatrix(Calc *cc, int rows, int cols, char *name)
{
    (void)cc; (void)name;
    header *hd = alloc(s_cmatrix, cmatrixsize(cols, rows));
    dimsof(hd)->r = rows;
    dimsof(hd)->c = cols;
    return hd;
}

header *pushresults(Calc *cc, header *result) { (void)cc; return result; }

/* used by the software fft() of dsp.c, which the tests do not call */
void make_complex(Calc *cc, header *hd) { (void)cc; (void)hd; abort(); }
void c_add(cplx x, cplx y, cplx z) { z[0] = x[0] + y[0]; z[1] = x[1] + y[1]; }
void c_mul(cplx x, cplx y, cplx z)
{
    real re = x[0] * y[0] - x[1] * y[1];
    z[1] = x[0] * y[1] + x[1] * y[0];
    z[0] = re;
}
void c_copy(cplx x, cplx y) { y[0] = x[0]; y[1] = x[1]; }
