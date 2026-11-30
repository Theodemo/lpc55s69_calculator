#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>

#include "board.h"
#include "fsl_powerquad.h"

#include "dsp.h"
#include "funcs.h"

/****************************************************************
 *	FFT
 ****************************************************************/
int nn;
cplx *ff,*zz,*fh;

static void rfft (LONG m0, LONG p0, LONG q0, LONG n)
/***** rfft 
	make a fft on x[m],x[m+q0],...,x[m+(p0-1)*q0] (p points).
	one has xi_p0 = xi_n^n = zz[n] ; i.e., p0*n=nn.
*****/
{	LONG p,q,m,l;
	LONG mh,ml;
	int found=0;
	cplx sum,h;
	if (p0==1) return;
//	if (test_key()==escape) cc_error("fft interrupted")
	if (p0%2==0) {
		p=p0/2; q=2;
	} else {
		q=3;
		while (q*q<=p0) {
			if (p0%q==0) {
				found=1; break;
			}
			q+=2;
		}
		if (found) p=p0/q;
		else { q=p0; p=1; }
	}
	if (p>1) for (m=0; m<q; m++) 
		rfft((m0+m*q0)%nn,p,q*q0,nn/p);
	mh=m0;
	for (l=0; l<p0; l++) {
		ml=l%p;
		c_copy(ff[(m0+ml*q*q0)%nn],sum);
		for (m=1; m<q; m++) {
			c_mul(ff[(m0+(m+ml*q)*q0)%nn],zz[(n*l*m)%nn],h);
			c_add(sum,h,sum);
		}
		sum[0]/=q; sum[1]/=q;
		c_copy(sum,fh[mh]);
		mh+=q0; if (mh>=nn) mh-=nn;
	}
	for (l=0; l<p0; l++) {
		c_copy(fh[m0],ff[m0]);
		m0+=q0; if (m0>=nn) mh-=nn;
	}
}

static void fft (Calc *cc, real *a, int n, int signum)
{	cplx z;
	real h;
	int i;
	
	if (n==0) return;
	nn=n;

	char *ram=cc->newram;
	ff=(cplx *)a;
	zz=(cplx *)ram;
	ram+=n*sizeof(cplx);
	fh=(cplx *)ram;
	ram+=n*sizeof(cplx);
	if (ram>cc->udfstart)  cc_error(cc,"Memory overflow!");
	
	/* compute zz[k]=e^{-2*pi*i*k/n}, k=0,...,n-1 */
	h=2*M_PI/n; z[0]=cos(h); z[1]=signum*sin(h);
	zz[0][0]=1; zz[0][1]=0;
	for (i=1; i<n; i++) {
		if (i%16) { zz[i][0]=cos(i*h); zz[i][1]=signum*sin(i*h); }
		else c_mul(zz[i-1],z,zz[i]);
	}
	rfft(0,n,1,1);
	if (signum==1)
		for (i=0; i<n; i++) {
			ff[i][0]*=n; ff[i][1]*=n;
		}
}

header* mfft (Calc *cc, header *hd)
{	header *st=hd,*result;
	real *m,*mr;
	int r,c;
	hd=getvalue(cc,hd);
	if (hd->type==s_real || hd->type==s_matrix)	{
		make_complex(cc,st); hd=st;
	}
	getmatrix(hd,&r,&c,&m);
	if (r!=1) cc_error(cc,"row vector expected");
	result=new_cmatrix(cc,1,c,"");
	mr=matrixof(result);
    memmove((char *)mr,(char *)m,(ULONG)2*c*sizeof(real));
	fft(cc,mr,c,-1);
	return pushresults(cc,result);
}

header* mifft (Calc *cc, header *hd)
{	header *st=hd,*result;
	real *m,*mr;
	int r,c;
	hd=getvalue(cc,hd);
	if (hd->type==s_real || hd->type==s_matrix) {
		make_complex(cc,st); hd=st;
	}
	getmatrix(hd,&r,&c,&m);
	if (r!=1) cc_error(cc,"row vector expected");
	result=new_cmatrix(cc,1,c,"");
	mr=matrixof(result);
    memmove((char *)mr,(char *)m,(ULONG)2*c*sizeof(real));
	fft(cc,mr,c,1);
	return pushresults(cc,result);
}

/****************************************************************
 *	accelerometer: MMA8652FC on I2C4 (FLEXCOMM4), address 0x1D
 ****************************************************************/
#define MMA_ADDR			0x1DU
#define MMA_OUT_X_MSB		0x01U	/* X, Y, Z: 2 bytes each, MSB first */
#define MMA_WHO_AM_I		0x0DU
#define MMA_XYZ_DATA_CFG	0x0EU	/* full-scale range */
#define MMA_CTRL_REG1		0x2AU	/* bit 0: ACTIVE */
#define MMA8652_ID			0x4AU
#define MMA8653_ID			0x5AU	/* same registers, 10 bits */

static bool accel_ready=false;

static bool accel_init(void)
{
	uint8_t id=0;

	BOARD_Accel_I2C_Init();
	if (BOARD_Accel_I2C_Receive(MMA_ADDR,MMA_WHO_AM_I,1,&id,1)!=kStatus_Success) return false;
	if (id!=MMA8652_ID && id!=MMA8653_ID) return false;
	/* the configuration can only change in standby: standby, +/-2 g, active */
	if (BOARD_Accel_I2C_Send(MMA_ADDR,MMA_CTRL_REG1,1,0x00)!=kStatus_Success) return false;
	if (BOARD_Accel_I2C_Send(MMA_ADDR,MMA_XYZ_DATA_CFG,1,0x00)!=kStatus_Success) return false;
	if (BOARD_Accel_I2C_Send(MMA_ADDR,MMA_CTRL_REG1,1,0x01)!=kStatus_Success) return false;
	return true;
}

/* accel() --> [ax, ay, az] in g */
header* maccel (Calc *cc, header *hd)
{
	header *result;
	real *m;
	uint8_t buf[6];

	if (!accel_ready) {
		accel_ready=accel_init();
		if (!accel_ready) cc_error(cc,"accel: no accelerometer answering on I2C4");
	}
	if (BOARD_Accel_I2C_Receive(MMA_ADDR,MMA_OUT_X_MSB,1,buf,6)!=kStatus_Success)
		cc_error(cc,"accel: I2C read error");

	result=new_matrix(cc,1,3,"");
	m=matrixof(result);
	for (int i=0; i<3; i++) {
		/* left-justified two's complement: 12 significant bits,
		   1024 counts per g in the +/-2 g range */
		int16_t v=(int16_t)(((uint16_t)buf[2*i]<<8) | buf[2*i+1]);
		m[i]=(real)(v>>4)/(real)1024.0;
	}
	return result;
}

/****************************************************************
 *	PowerQuad: hardware DSP coprocessor of the LPC55S69
 ****************************************************************/

/* pqcos(x) --> cos(x), element by element, computed by the PowerQuad
 *   (floating-point coprocessor instructions, input in radians) */
header* mpqcos(Calc* cc, header* hd) {
	header *result=NULL;
	real *m, *mr;
	int r, c;
	float x, y;

	hd=getvalue(cc,hd);
	if (hd->type==s_real) {
		x=(float)*realof(hd);
		PQ_CosF32(&x,&y);
		result=new_real(cc,(real)y,"");
	} else if (hd->type==s_matrix) {
		getmatrix(hd,&r,&c,&m);
		result=new_matrix(cc,r,c,"");
		mr=matrixof(result);
		for (int i=0; i<r*c; i++) {
			x=(float)m[i];
			PQ_CosF32(&x,&y);
			mr[i]=(real)y;
		}
	} else {
		cc_error(cc,"pqcos: real value or real matrix expected");
	}
	return pushresults(cc,result);
}

/* The FFT engine works on 16 to 512 points, in 32-bit fixed point:
 * the internal ("machine") format must be q31 for the transforms, while
 * every other PowerQuad function runs in float. */
#define PQ_FFT_MIN			16
#define PQ_FFT_MAX			512
#define PQ_FFT_ORDER_MAX	9		/* log2(PQ_FFT_MAX) */

static int32_t fft_out[2*PQ_FFT_MAX];	// 512 complex points (re, im)
static int32_t fft_in[2*PQ_FFT_MAX];

typedef enum { PQ_RFFT=0, PQ_CFFT, PQ_IFFT } pq_transform_t;

/* log2(n) if n is a power of 2 that the engine accepts, else -1 */
static int fft_order(int n)
{
	int k=0;
	if (n<PQ_FFT_MIN || n>PQ_FFT_MAX || (n & (n-1))) return -1;
	while ((1<<k)<n) k++;
	return k;
}

static void pq_set_format(pq_format_t format)
{
	pq_config_t cfg;
	PQ_GetDefaultConfig(&cfg);		/* float everywhere, tmp buffer in the private RAM */
	cfg.inputAFormat=format;
	cfg.inputBFormat=format;
	cfg.outputFormat=format;
	cfg.tmpFormat=format;
	cfg.machineFormat=format;
	PQ_SetConfig(POWERQUAD,&cfg);
}

/* run one transform on fft_in --> fft_out, then go back to float */
static void pq_run(pq_transform_t t, int n)
{
	pq_set_format(kPQ_32Bit);
	switch (t) {
	case PQ_RFFT: PQ_TransformRFFT(POWERQUAD,(uint32_t)n,fft_in,fft_out); break;
	case PQ_CFFT: PQ_TransformCFFT(POWERQUAD,(uint32_t)n,fft_in,fft_out); break;
	case PQ_IFFT: PQ_TransformIFFT(POWERQUAD,(uint32_t)n,fft_in,fft_out); break;
	}
	PQ_WaitDone(POWERQUAD);
	pq_set_format(kPQ_Float);
}

/* Gain of the engine compared to the plain (unnormalised) transform.
 * In fixed point the engine may scale its output down to avoid overflow,
 * by a power of two that depends on the transform and the length.
 * We measure it once with an impulse: the transform of an impulse of
 * amplitude A is flat, every bin equals A. */
#define PQ_CAL_AMPLITUDE	(1<<24)

static float pq_gain[3][PQ_FFT_ORDER_MAX+1];	/* 0 = not measured yet */

static float pq_engine_gain(Calc *cc, pq_transform_t t, int n, int order)
{
	if (pq_gain[t][order]==0.0f) {
		float g;
		memset(fft_in,0,sizeof(fft_in));
		fft_in[0]=PQ_CAL_AMPLITUDE;
		pq_run(t,n);
		g=(float)fft_out[0]/(float)PQ_CAL_AMPLITUDE;
		if (!(g>0.0f)) cc_error(cc,"PowerQuad: calibration failed");
		pq_gain[t][order]=ldexpf(1.0f,(int)lrintf(log2f(g)));	/* nearest power of 2 */
	}
	return pq_gain[t][order];
}

/* Largest power of two s such that max|x| * s <= 2^30 / n:
 * a transform of n points can grow by a factor n, so this keeps one bit
 * of margin below the int32 limit, and keeps as many bits as possible. */
static float fixed_scale(const real *x, int count, int n)
{
	float vmax=0.0f, a;
	int e;

	for (int i=0; i<count; i++) {
		a=fabsf((float)x[i]);
		if (a>vmax) vmax=a;
	}
	if (vmax==0.0f) return 1.0f;
	frexpf(((float)(1<<30)/(float)n)/vmax,&e);	/* = f * 2^e, 0.5 <= f < 1 */
	return ldexpf(1.0f,e-1);
}

/* get a row vector argument whose length suits the engine */
static header* fft_arg(Calc *cc, header *hd, char *name, int *n, int *order, real **m)
{
	int r;

	hd=getvalue(cc,hd);
	if (hd->type!=s_matrix && hd->type!=s_cmatrix)
		cc_error(cc,"%s: row vector expected",name);
	getmatrix(hd,&r,n,m);
	if (r!=1) cc_error(cc,"%s: row vector expected",name);
	*order=fft_order(*n);
	if (*order<0) cc_error(cc,"%s: the length must be a power of 2 from 16 to 512",name);
	return hd;
}

/* pqfft(x) --> X[k] = sum_n x[n].exp(-2i.pi.k.n/N), on the PowerQuad.
 *   Same result as N*fft(x): fft() of calc is normalised by 1/N. */
header* mpqfft (Calc *cc, header *hd)
{
	header *result;
	real *m, *mr;
	int n, order;
	float scale, k;

	hd=fft_arg(cc,hd,"pqfft",&n,&order,&m);
	result=new_cmatrix(cc,1,n,"");
	mr=matrixof(result);

	if (hd->type==s_matrix) {
		/* real signal: real FFT */
		k=pq_engine_gain(cc,PQ_RFFT,n,order);		/* before filling fft_in */
		scale=fixed_scale(m,n,n);
		for (int i=0; i<n; i++) fft_in[i]=(int32_t)lrintf((float)m[i]*scale);
		pq_run(PQ_RFFT,n);
		k=1.0f/(k*scale);
		/* bins 0..N/2 from the engine, the others by symmetry:
		   for a real signal, X[N-k] = conj(X[k]) */
		for (int i=0; i<=n/2; i++) {
			mr[2*i]  =(real)((float)fft_out[2*i]*k);
			mr[2*i+1]=(real)((float)fft_out[2*i+1]*k);
		}
		for (int i=n/2+1; i<n; i++) {
			mr[2*i]  = mr[2*(n-i)];
			mr[2*i+1]=-mr[2*(n-i)+1];
		}
	} else {
		/* complex signal: complex FFT on (re, im) pairs */
		k=pq_engine_gain(cc,PQ_CFFT,n,order);
		scale=fixed_scale(m,2*n,n);
		for (int i=0; i<2*n; i++) fft_in[i]=(int32_t)lrintf((float)m[i]*scale);
		pq_run(PQ_CFFT,n);
		k=1.0f/(k*scale);
		for (int i=0; i<2*n; i++) mr[i]=(real)((float)fft_out[i]*k);
	}
	return pushresults(cc,result);
}

/* pqifft(X) --> x[n] = 1/N sum_k X[k].exp(2i.pi.k.n/N), on the PowerQuad.
 *   Normalised, so that pqifft(pqfft(x)) gives x back. */
header* mpqifft (Calc* cc, header* hd)
{
	header *result;
	real *m, *mr;
	int n, order;
	float scale, k;

	hd=fft_arg(cc,hd,"pqifft",&n,&order,&m);
	result=new_cmatrix(cc,1,n,"");
	mr=matrixof(result);

	k=pq_engine_gain(cc,PQ_IFFT,n,order);
	if (hd->type==s_matrix) {			/* real spectrum: zero imaginary parts */
		scale=fixed_scale(m,n,n);
		for (int i=0; i<n; i++) {
			fft_in[2*i]  =(int32_t)lrintf((float)m[i]*scale);
			fft_in[2*i+1]=0;
		}
	} else {
		scale=fixed_scale(m,2*n,n);
		for (int i=0; i<2*n; i++) fft_in[i]=(int32_t)lrintf((float)m[i]*scale);
	}
	pq_run(PQ_IFFT,n);
	k=1.0f/(k*scale*(float)n);
	for (int i=0; i<2*n; i++) mr[i]=(real)((float)fft_out[i]*k);
	return pushresults(cc,result);
}

