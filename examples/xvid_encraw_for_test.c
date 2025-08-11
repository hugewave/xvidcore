#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#ifndef WIN32
#include <sys/time.h>
#else
#include <windows.h>
#include <vfw.h>
#include <time.h>
#define XVID_AVI_INPUT
#define XVID_AVI_OUTPUT
#endif

#include "xvid.h"
#include "portab.h" /* for pthread */

#ifdef XVID_MKV_OUTPUT
#include "matroska.cpp"
#endif

#undef READ_PNM

//#define USE_APP_LEVEL_THREADING /* Should xvid_encraw app use multi-threading? */

/*****************************************************************************
 *                            Quality presets
 ****************************************************************************/

// Equivalent to vfw's pmvfast_presets
static const int motion_presets[] = {
	/* quality 0 */
	0,

	/* quality 1 */
	0,

	/* quality 2 */
	0,

	/* quality 3 */
	0,

	/* quality 4 */
	0 | XVID_ME_HALFPELREFINE16 | 0,

	/* quality 5 */
	0 | XVID_ME_HALFPELREFINE16 | 0 | XVID_ME_ADVANCEDDIAMOND16,

	/* quality 6 */
	XVID_ME_HALFPELREFINE16 | XVID_ME_EXTSEARCH16 |	XVID_ME_HALFPELREFINE8 | 0 | XVID_ME_USESQUARES16

};
#define ME_ELEMENTS (sizeof(motion_presets)/sizeof(motion_presets[0]))

static const int vop_presets[] = {
	/* quality 0 */
	0,

	/* quality 1 */
	0,

	/* quality 2 */
	0,

	/* quality 3 */
	0,

	/* quality 4 */
	0,

	/* quality 5 */
	XVID_VOP_INTER4V,

	/* quality 6 */
	XVID_VOP_INTER4V,

};
#define VOP_ELEMENTS (sizeof(vop_presets)/sizeof(vop_presets[0]))

/*****************************************************************************
 *                     Command line global variables
 ****************************************************************************/

#define MAX_ZONES   64
#define MAX_ENC_INSTANCES 4
#define MAX_XDIM 4096
#define MAX_YDIM 4096
#define DEFAULT_QUANT 400
#define DEFAULT_BITRATE 700000 /* bitrate expressed in bps, not kbps */
#define DEFAULT_INTERLACING 1  /* 1:BFF, 2:TFF */
#define DEFAULT_SSIM 2
#define DEFAULT_PROGRESS 10    /* show progress every 10 frames by default */

typedef struct
{
	int frame;

	int type;
	int mode;
	int modifier;

	unsigned int greyscale;
	unsigned int chroma_opt;
	unsigned int bvop_threshold;
	unsigned int cartoon_mode;
} zone_t;

typedef struct
{
	int count;
	int size;
	int quants[32];
} frame_stats_t;

typedef struct
{
	pthread_t handle;       /* thread's handle */

	int start_num;          /* begin/end of sequence */
	int stop_num; 
	
	char *outfilename;      /* output filename */
	char *outavifilename;   /* output avi filename */
	char *outmkvfilename;   /* output mkv filename */
	char *statsfilename1;   /* pass1 statsfile */

	int input_num; 

	int totalsize;          /* encoder stats */
	double totalenctime; 
	float totalPSNR[3];
 	frame_stats_t framestats[7];
} enc_sequence_data_t;

/* Maximum number of frames to encode */
#define ABS_MAXFRAMENR -1 /* no limit */

#ifndef READ_PNM
#define IMAGE_SIZE(x,y) ((x)*(y)*3/2)
#else
#define IMAGE_SIZE(x,y) ((x)*(y)*3)
#endif

#define MAX(A,B) ( ((A)>(B)) ? (A) : (B) )
#define SMALL_EPS (1e-10)

#define SWAP(a) ( (((a)&0x000000ff)<<24) | (((a)&0x0000ff00)<<8) | \
                  (((a)&0x00ff0000)>>8)  | (((a)&0xff000000)>>24) )

static zone_t ZONES[MAX_ZONES];
static 	int NUM_ZONES = 0;

static 	int ARG_NUM_APP_THREADS = 1;
static 	int ARG_CPU_FLAGS = 0;
static 	int ARG_SSIM = -1;
static 	char* ARG_SSIM_PATH = NULL;
static 	int ARG_DUMP = 0;
static 	int ARG_LUMIMASKING = 0;
static 	int ARG_BITRATE = 0;
static 	int ARG_TARGETSIZE = 0;
static 	int ARG_SINGLE = 1;
static 	char *ARG_PASS1 = 0;
static 	char *ARG_PASS2 = 0;
//static int ARG_QUALITY = ME_ELEMENTS - 1;
static 	int ARG_QUALITY = 6;
static 	float ARG_FRAMERATE = 0.f;
static 	int ARG_DWRATE = 25;
static 	int ARG_DWSCALE = 1;
static 	int ARG_MAXFRAMENR = ABS_MAXFRAMENR;
static 	int ARG_MAXKEYINTERVAL = 300;
static 	int ARG_STARTFRAMENR = 0;
static 	char *ARG_INPUTFILE = NULL;
static 	int ARG_INPUTTYPE = 0;
static 	int ARG_SAVEMPEGSTREAM = 0;
static 	int ARG_SAVEINDIVIDUAL = 0;
static 	char *ARG_OUTPUTFILE = NULL;
static 	char *ARG_AVIOUTPUTFILE = NULL;
static 	char *ARG_MKVOUTPUTFILE = NULL;
static 	char *ARG_TIMECODEFILE = NULL;
static 	int XDIM = 0;
static 	int YDIM = 0;
static 	int ARG_BQRATIO = 150;
static 	int ARG_BQOFFSET = 100;
static	int ARG_MAXBFRAMES = 2;
static 	int ARG_DEBUG = 0;
static 	int ARG_QTYPE = 0;
static 	int ARG_QMATRIX = 0;
static 	int ARG_INTERLACING = 0;
static 	int ARG_VHQMODE = 1;
static 	int ARG_QMETRIC = 0;
static 	int ARG_PAR = 1;
static 	int ARG_PARHEIGHT;
static 	int ARG_PARWIDTH;
static 	int ARG_QUANTS[6] = {2, 31, 2, 31, 2, 31};
static 	int ARG_FRAMEDROP = 0;
static 	double ARG_CQ = 0;
static 	int ARG_FULL1PASS = 0;
static 	int ARG_REACTION = 16;
static 	int ARG_AVERAGING = 100;
static 	int ARG_SMOOTHER = 100;
static 	int ARG_KBOOST = 10;
static 	int ARG_KREDUCTION = 20;
static 	int ARG_KTHRESH = 1;
static  int ARG_CHIGH = 0;
static 	int ARG_CLOW = 0;
static 	int ARG_OVERSTRENGTH = 5;
static 	int ARG_OVERIMPROVE = 5;
static 	int ARG_OVERDEGRADE = 5;
static 	int ARG_OVERHEAD = 0;
static 	int ARG_VBVSIZE = 0;
static 	int ARG_VBVMAXRATE = 0;
static 	int ARG_VBVPEAKRATE = 0;
static 	int ARG_THREADS = 0;
static 	int ARG_SLICES = 1;
static 	int ARG_PROGRESS = 0;
static 	int ARG_COLORSPACE = XVID_CSP_YV12;
	/* the path where to save output */
static char filepath[256] = "./";

/* on/off options */
static  int ARG_USE_ASSEMBLER = 1;
static  int ARG_TURBO         = 0;
static  int ARG_BVHQ          = 0;
static  int ARG_QPEL          = 0;
static  int ARG_GMC           = 0;
static  int ARG_PACKED        = 1;
static  int ARG_CLOSED_GOP    = 1;
static  int ARG_STATS         = 0;
static  int ARG_PSNRHVSM      = 0;
static  int ARG_VOPDEBUG      = 0;
static  int ARG_CHROMAME      = 1;
static  int ARG_TRELLIS       = 1;

static 	unsigned char qmatrix_intra[64];
static 	unsigned char qmatrix_inter[64];

/****************************************************************************
 *                     Nasty global vars ;-)
 ***************************************************************************/

static const int height_ratios[] = {1, 1, 11, 11, 11, 33};
static const int width_ratios[] = {1, 1, 12, 10, 16, 40};

const char userdata_start_code[] = "\0\0\x01\xb2";

// Helper function to read one frame from raw MPEG4 stream
int read_mpeg4_frame(FILE *fp, unsigned char **frame_buf, int *frame_size);

// Helper function to horizontally expand YUV frame
void expand_yuv_horizontal(unsigned char *src_y, unsigned char *src_u, unsigned char *src_v,
	unsigned char *dst_y, unsigned char *dst_u, unsigned char *dst_v,
	int width, int height);

int main(int argc, char *argv[]) {
	if (argc < 4) {
		printf("Usage: %s input.m4v output.yuv output_expanded.m4v\n", argv[0]);
		return 1;
	}

	FILE *fin = fopen(argv[1], "rb");
	FILE *fyuv = fopen(argv[2], "wb");
	FILE *fout = fopen(argv[3], "wb");
	if (!fin || !fyuv || !fout) {
		printf("File open error\n");
		return 1;
	}

	// Xvid global init
	xvid_gbl_init_t xvid_gbl_init;
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init));
	xvid_gbl_init.version = XVID_VERSION;
	xvid_global(NULL, XVID_GBL_INIT, &xvid_gbl_init, NULL);
    // Decoder create
    xvid_dec_create_t dec_create;
    memset(&dec_create, 0, sizeof(dec_create));
    dec_create.version = XVID_VERSION;
    void *dec_handle;
    xvid_decore(NULL, XVID_DEC_CREATE, &dec_create, &dec_handle);

    // Encoder create (will be done after getting width/height from decoder)
    void *enc_handle = NULL;
    int enc_created = 0;

    unsigned char *frame_buf = NULL;
    int frame_size;
    int frame_num = 0;
    unsigned char *yuv[3] = {NULL, NULL, NULL};
    int y_stride = 0, uv_stride = 0;
    int width = 0, height = 0;

	while (read_mpeg4_frame(fin, &frame_buf, &frame_size)) {
		// Decode
		xvid_dec_frame_t dec_frame;
		memset(&dec_frame, 0, sizeof(dec_frame));
		dec_frame.version = XVID_VERSION;
		dec_frame.bitstream = frame_buf;
		dec_frame.length = frame_size;

		// Allocate output buffers for YUV
		if (frame_num == 0) {
			// First frame: decode to get width/height
			dec_frame.output.plane[0] = NULL;
			dec_frame.output.stride[0] = 0;
			xvid_dec_stats_t dec_stats;
			memset(&dec_stats, 0, sizeof(dec_stats));
			dec_stats.version = XVID_VERSION;
			xvid_decore(dec_handle, XVID_DEC_DECODE, &dec_frame, &dec_stats);
			width = dec_stats.data.vol.width;
			height = dec_stats.data.vol.height;
			y_stride = width;
			uv_stride = width / 2;
			yuv[0] = (unsigned char*)malloc(width * height);
			yuv[1] = (unsigned char*)malloc((width / 2) * (height / 2));
			yuv[2] = (unsigned char*)malloc((width / 2) * (height / 2));
		}
		dec_frame.output.plane[0] = yuv[0];
		dec_frame.output.plane[1] = yuv[1];
		dec_frame.output.plane[2] = yuv[2];
		dec_frame.output.stride[0] = y_stride;
		dec_frame.output.stride[1] = uv_stride;
		dec_frame.output.stride[2] = uv_stride;
		xvid_decore(dec_handle, XVID_DEC_DECODE, &dec_frame, NULL);
	};
//        // Write YUV to file
//        fwrite(yuv[0], 1, width*height, fyuv);
//        fwrite(yuv[1], 1, (width/2)*(height/2), fyuv);
//        fwrite(yuv[2], 1, (width/2)*(height/2), fyuv);
//
//        // Expand horizontally
//        int exp_width = width * 2;
//        int exp_uv_width = exp_width / 2;
//        unsigned char *exp_y = (unsigned char*)malloc(exp_width * height);
//        unsigned char *exp_u = (unsigned char*)malloc(exp_uv_width * (height/2));
//        unsigned char *exp_v = (unsigned char*)malloc(exp_uv_width * (height/2));
//        expand_yuv_horizontal(yuv[0], yuv[1], yuv[2], exp_y, exp_u, exp_v, width, height);
//
//        // Create encoder if not yet
//        if (!enc_created) {
//            xvid_enc_create_t enc_create;
//            memset(&enc_create, 0, sizeof(enc_create));
//            enc_create.version = XVID_VERSION;
//            enc_create.width = exp_width;
//            enc_create.height = height;
//            enc_create.profile = XVID_PROFILE_AS_L4;
//            xvid_encore(NULL, XVID_ENC_CREATE, &enc_create, &enc_handle);
//            enc_created = 1;
//        }
//
//        // Encode expanded YUV
//        xvid_enc_frame_t enc_frame;
//        memset(&enc_frame, 0, sizeof(enc_frame));
//        enc_frame.version = XVID_VERSION;
//        enc_frame.input.csp = XVID_CSP_I420;
//        enc_frame.input.plane[0] = exp_y;
//        enc_frame.input.plane[1] = exp_u;
//        enc_frame.input.plane[2] = exp_v;
//        enc_frame.input.stride[0] = exp_width;
//        enc_frame.input.stride[1] = exp_width / 2;
//        enc_frame.input.stride[2] = exp_width / 2;
//        unsigned char out_buf[1024*1024];
//        enc_frame.bitstream = out_buf;
//        enc_frame.length = sizeof(out_buf);
//        int out_len = xvid_encore(enc_handle, XVID_ENC_ENCODE, &enc_frame, NULL);
//        if (out_len > 0) {
//            fwrite(out_buf, 1, out_len, fout);
//        }
//
//        free(frame_buf);
//        free(exp_y); free(exp_u); free(exp_v);
//        frame_num++;
//    }

    // Cleanup
    if (enc_created) xvid_encore(enc_handle, XVID_ENC_DESTROY, NULL, NULL);
    xvid_decore(dec_handle, XVID_DEC_DESTROY, NULL, NULL);
    free(yuv[0]); free(yuv[1]); free(yuv[2]);
    fclose(fin); fclose(fyuv); fclose(fout);

    printf("Processed %d frames\n", frame_num);
    return 0;
};

//
// Helper function to read one frame from raw MPEG4 stream
int read_mpeg4_frame(FILE *fp, unsigned char **frame_buf, int *frame_size) {
    // This is a simplified example: assumes each frame is prefixed with 4-byte size
    unsigned char size_buf[4];
    if (fread(size_buf, 1, 4, fp) != 4) return 0;
    *frame_size = size_buf[0] | (size_buf[1]<<8) | (size_buf[2]<<16) | (size_buf[3]<<24);
    *frame_buf = (unsigned char*)malloc(*frame_size);
    if (fread(*frame_buf, 1, *frame_size, fp) != *frame_size) {
        free(*frame_buf);
        return 0;
    }
    return 1;
}

// Helper function to horizontally expand YUV frame
void expand_yuv_horizontal(unsigned char *src_y, unsigned char *src_u, unsigned char *src_v,
                           unsigned char *dst_y, unsigned char *dst_u, unsigned char *dst_v,
                           int width, int height) {
    int i, j;
    // Y plane
    for (i = 0; i < height; i++) {
        for (j = 0; j < width; j++) {
            dst_y[i*width*2 + j*2]     = src_y[i*width + j];
            dst_y[i*width*2 + j*2 + 1] = src_y[i*width + j];
        }
    }
    // U/V planes (assuming 4:2:0)
    int half_w = width / 2, half_h = height / 2;
    for (i = 0; i < half_h; i++) {
        for (j = 0; j < half_w; j++) {
            dst_u[i*half_w*2 + j*2]     = src_u[i*half_w + j];
            dst_u[i*half_w*2 + j*2 + 1] = src_u[i*half_w + j];
            dst_v[i*half_w*2 + j*2]     = src_v[i*half_w + j];
            dst_v[i*half_w*2 + j*2 + 1] = src_v[i*half_w + j];
        }
    }
}
