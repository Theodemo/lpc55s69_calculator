/*
 * Host-side stand-in for the NXP PowerQuad driver, used only by the unit
 * tests in tests/host. It exposes the few types and functions that
 * source/dsp.c uses; fake_powerquad.c implements them in plain C.
 */
#ifndef FAKE_FSL_POWERQUAD_H
#define FAKE_FSL_POWERQUAD_H

#include <stdint.h>

typedef struct { int unused; } POWERQUAD_Type;
extern POWERQUAD_Type fake_pq;
#define POWERQUAD (&fake_pq)

typedef enum { kPQ_16Bit = 0, kPQ_32Bit = 1, kPQ_Float = 2 } pq_format_t;

typedef struct {
    pq_format_t inputAFormat;
    int8_t inputAPrescale;
    pq_format_t inputBFormat;
    int8_t inputBPrescale;
    pq_format_t outputFormat;
    int8_t outputPrescale;
    pq_format_t tmpFormat;
    int8_t tmpPrescale;
    pq_format_t machineFormat;
    uint32_t *tmpBase;
} pq_config_t;

void PQ_GetDefaultConfig(pq_config_t *config);
void PQ_SetConfig(POWERQUAD_Type *base, const pq_config_t *config);
void PQ_TransformCFFT(POWERQUAD_Type *base, uint32_t length, void *pData, void *pResult);
void PQ_TransformRFFT(POWERQUAD_Type *base, uint32_t length, void *pData, void *pResult);
void PQ_TransformIFFT(POWERQUAD_Type *base, uint32_t length, void *pData, void *pResult);
void PQ_WaitDone(POWERQUAD_Type *base);
void PQ_CosF32(float *pSrc, float *pDst);

/* test controls */
extern int fake_pq_divide_by_n;   /* 1: the engine scales its output by 1/N */
extern int fake_pq_saturations;   /* outputs clipped to int32 */
extern int fake_pq_format_errors; /* transforms started without the q31 machine format */

#endif
