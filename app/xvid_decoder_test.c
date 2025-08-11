#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifndef WIN32
#include <sys/time.h>
#else
#include <time.h>
#endif

#include "xvid.h"
#include "portab.h" /* for pthread */

/*****************************************************************************
 *               Global vars in module and constants
 ****************************************************************************/

#define USE_PNM 0
#define USE_TGA 1
#define USE_YUV 2

static int XDIM = 0;
static int YDIM = 0;
static int ARG_SAVEDECOUTPUT = 0;
static int ARG_SAVEMPEGSTREAM = 0;
static char *ARG_INPUTFILE = NULL;
static int CSP = XVID_CSP_I420;
static int BPP = 1;
static int FORMAT = USE_YUV;
static int POSTPROC = 0;
static 	int ARG_THREADS = 0;

static char filepath[256] = "./";

#define BUFFER_SIZE (2*1024*1024)

static const int display_buffer_bytes = 0;

#define MIN_USEFUL_BYTES 1

//enc parameters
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

typedef struct 
{
	xvid_dec_stats_t xvid_dec_stats;
	xvid_dec_create_t xvid_dec_create;
	unsigned char es_frm_buffer[16384]; /* buffer for the encoded stream */
	unsigned char yuv_buffer[204800]; /* YUV output buffer */
} xvid_decoder;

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
static 	int ARG_INPUTTYPE = 0;
static 	int ARG_SAVEINDIVIDUAL = 0;
static 	char *ARG_OUTPUTFILE = NULL;
static 	char *ARG_AVIOUTPUTFILE = NULL;
static 	char *ARG_MKVOUTPUTFILE = NULL;
static 	char *ARG_TIMECODEFILE = NULL;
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
static 	int ARG_SLICES = 1;
static 	int ARG_PROGRESS = 0;
static 	int ARG_COLORSPACE = XVID_CSP_YV12;
	/* the path where to save output */

/* on/off options */
static  int ARG_USE_ASSEMBLER = 1;
static  int ARG_TURBO         = 0;
static  int ARG_BVHQ          = 0;
static  int ARG_QPEL          = 0;
static  int ARG_GMC           = 0;
static  int ARG_PACKED        = 0;
static  int ARG_CLOSED_GOP    = 1;
static  int ARG_STATS         = 0;
static  int ARG_PSNRHVSM      = 0;
static  int ARG_VOPDEBUG      = 0;
static  int ARG_CHROMAME      = 1;
static  int ARG_TRELLIS       = 1;

static 	unsigned char qmatrix_intra[64];
static 	unsigned char qmatrix_inter[64];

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
 *               Local prototypes
 ****************************************************************************/

static double msecond();
static int dec_init(xvid_decoder *decoder, int use_assembler, int debug_level);

static int dec_main(xvid_decoder *decoder, unsigned char *istream,
					unsigned char *ostream,
					int istream_size);
static int dec_stop(xvid_decoder *decoder);

static int 
dec_frame(xvid_decoder *decoder, unsigned char *istream,
	unsigned char *ostream,
	int istream_size);

//encoding functions
/* Zone Related Functions */
static void apply_zone_modifiers(xvid_enc_frame_t * frame, int framenum);
static void prepare_cquant_zones();
void sort_zones(zone_t * zones, int zone_num, int * sel);
static void enc_gbl(int use_assembler);
static int  enc_init(void **enc_handle,int width,int height);
static int enc_main(void *enc_handle, unsigned char *image, unsigned char *bitstream,int width);

const char * type2str(int type)
{
    if (type==XVID_TYPE_IVOP)
        return "I";
    if (type==XVID_TYPE_PVOP)
        return "P";
    if (type==XVID_TYPE_BVOP)
        return "B";
    return "S";
}

struct block_info {
    int offset;
    int size;
};

void combine_yuv_h(unsigned char* p1_in,unsigned char* p2_in,unsigned char* p_out,int width,int height);
void combine_four_yuv_h(unsigned char* p1_in,unsigned char* p2_in,unsigned char* p3_in,unsigned char* p4_in, unsigned char* p_out,int width,int height);
void combine_yuv_v(unsigned char* p1_in,unsigned char* p2_in,unsigned char* p_out,int width,int height);
void what_the_problem();
void whatswrong();

/*****************************************************************************
 *        Main program
 ****************************************************************************/
int main(int argc, char *argv[])
{
	//whatswrong();
	//what_the_problem();
//	return 1;
	ARG_COLORSPACE = XVID_CSP_I420;
	ARG_FRAMERATE = 25.00f; /* default value */
	ARG_PACKED = 0;
	ARG_CQ = DEFAULT_QUANT;
	XDIM = 480;
	YDIM = 200;

	//unsigned char *in_fn_stream = "C:/work/ana_video/video_raw_4_test";
	unsigned char* in_fn_stream = "C:/download/video_data/sample_raw_half";
	unsigned char *in_stream_info = "C:/download/video_data/sample_raw_half_info";
	unsigned char *ot_fn_yuv = "C:/download/video_data/video_raw_4_test.yuv";
	unsigned char *out_dec_info = "C:/download/video_data/video_raw_4_test_dec_info.txt";

	unsigned char *out_fn_stream = "C:/download/video_data/encoded_video_stream";

	unsigned char *mp4_buffer = NULL;
	unsigned char *mp4_ptr = NULL;
	unsigned char *out_buffer = NULL;
	unsigned char *es_buffer = NULL;
	int useful_bytes;
	int chunk;

	xvid_decoder decoder_one;
	xvid_decoder decoder_two;

	double totaldectime;

	long totalsize;
	int status;

	int use_assembler = 1;
	int debug_level = 0;

	char filename[256];

	FILE *in_file;
	FILE *info_file = NULL;
	FILE *dec_fp = NULL;
	FILE *out_info_fp = NULL;
	FILE *out_file = NULL;

	int filenr;
	int i;
	int encoded_frm_num = 0;

	in_file = fopen(in_fn_stream, "rb");
	if (in_file == NULL)
	{
		fprintf(stderr, "Error opening input file %s\n", in_fn_stream);
		return (-1);
	}

	dec_fp = fopen(ot_fn_yuv, "wb");
	if (dec_fp == NULL)
	{
		fprintf(stderr, "Error opening output file %s\n", ot_fn_yuv);
		fclose(in_file);
		return (-1);
	}

	info_file = fopen(in_stream_info, "rb");
	if (info_file == NULL)
	{
		fprintf(stderr, "Error opening info file %s\n", in_stream_info);
		fclose(in_file);
		fclose(dec_fp);
		return (-1);
	}

	out_info_fp = fopen(out_dec_info, "w");

	/*stream for new imag*/
	out_file = fopen(out_fn_stream, "wb");

	/* Read the stream info */

	fseek(info_file, 0, SEEK_END);
	long info_file_size = ftell(info_file);
	fseek(info_file, 0, SEEK_SET);
	printf("Info file size: %ld bytes\n", info_file_size);

	int block_num = info_file_size / sizeof(struct block_info);

	void *dec_handle = NULL;
	out_buffer = (unsigned char *)malloc(BUFFER_SIZE);

	/* Memory for encoded mp4 stream */
	mp4_buffer = (unsigned char *)malloc(BUFFER_SIZE);
	mp4_ptr = mp4_buffer;

	/* Memory for re encoded mp4 stream */
	es_buffer = (unsigned char *)malloc(BUFFER_SIZE);
	if (!es_buffer)
		return -1;

	/*****************************************************************************
	 *        Xvid PART  Start
	 ****************************************************************************/
	/*init decoders*/
	status = dec_init(&decoder_one, use_assembler, debug_level);
	if (status)
	{
		fprintf(stderr,
				"Decore INIT problem, return value %d\n", status);
		return -1;
	}

	status = dec_init(&decoder_two, use_assembler, debug_level);
	if (status)
	{
		fprintf(stderr,
				"Decore INIT problem, return value %d\n", status);
		return -1;
	}

	/*init encoder*/
	xvid_gbl_init_t xvid_gbl_init;
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init));
	xvid_gbl_init.version = XVID_VERSION;
	xvid_gbl_init.debug = 0;
	xvid_gbl_init.cpu_flags = 0;
	/* Initialize Xvid core -- Should be done once per __process__ */
	xvid_global(NULL, XVID_GBL_INIT, &xvid_gbl_init, NULL);

	/* Internal structures (handles) for encoding */
	void *enc_handle = NULL;
	int width = 480 * 2;
	int height = 200;
	int result = enc_init(&enc_handle, width, height);
	if (result)
	{
		fprintf(stderr, "Encore INIT problem, return value %d\n", result);
		return;
	}

	useful_bytes = 0;

	for (int i = 0; i < block_num; i++)
	{
		struct block_info info;
		fread(&info, sizeof(struct block_info), 1, info_file);
		fseek(in_file, info.offset, SEEK_SET);
		fread(mp4_buffer, 1, info.size, in_file);
		memcpy(decoder_one.es_frm_buffer, mp4_buffer, info.size);
		memcpy(decoder_two.es_frm_buffer, mp4_buffer, info.size);
		useful_bytes = info.size;
		int used_bytes = dec_frame(&decoder_one, decoder_one.es_frm_buffer, decoder_one.yuv_buffer, useful_bytes);
		used_bytes = dec_frame(&decoder_two, decoder_two.es_frm_buffer, decoder_two.yuv_buffer, useful_bytes);
		unsigned char *p1 = decoder_one.yuv_buffer;
		unsigned char *p2 = decoder_one.yuv_buffer;

		// Calculate sizes for Y, U, V planes
		int new_xdim = XDIM * 2;
		int y_size = XDIM * YDIM;
		int uv_size = XDIM * YDIM / 4;
		int new_y_size = new_xdim * YDIM;
		int new_uv_size = new_xdim * YDIM / 4;

		// Combine Y plane horizontally
		for (int row = 0; row < YDIM; row++)
		{
			memcpy(out_buffer + row * new_xdim, p1 + row * XDIM, XDIM);
			memcpy(out_buffer + row * new_xdim + XDIM, p2 + row * XDIM, XDIM);
		}
		// Combine U plane horizontally
		for (int row = 0; row < YDIM / 2; row++)
		{
			memcpy(out_buffer + new_y_size + row * new_xdim / 2,
				   p1 + y_size + row * XDIM / 2, XDIM / 2);
			memcpy(out_buffer + new_y_size + row * new_xdim / 2 + XDIM / 2,
				   p2 + y_size + row * XDIM / 2, XDIM / 2);
		}
		// Combine V plane horizontally
		for (int row = 0; row < YDIM / 2; row++)
		{
			memcpy(out_buffer + new_y_size + new_uv_size + row * new_xdim / 2,
				   p1 + y_size + uv_size + row * XDIM / 2, XDIM / 2);
			memcpy(out_buffer + new_y_size + new_uv_size + row * new_xdim / 2 + XDIM / 2,
				   p2 + y_size + uv_size + row * XDIM / 2, XDIM / 2);
		}

		fwrite(out_buffer, 1, 3 * XDIM * 2 * YDIM / 2, dec_fp);
		int m4v_size = enc_main(enc_handle, out_buffer, es_buffer,new_xdim);
		if (m4v_size > 0)
		{
			/* Save ES stream */
			fwrite(es_buffer, 1, m4v_size, out_file);
		}
	}

	fclose(dec_fp);
	fclose(in_file);
	fclose(info_file);
	fclose(out_info_fp);
	fclose(out_file);
	return 1;
};

void combine_four_yuv_h(unsigned char* p1_in, unsigned char* p2_in, unsigned char* p3_in, unsigned char* p4_in, unsigned char* p_out, int width, int height)
{
	int new_xdim = width * 4;
	int y_size = width * height;
	int uv_size = width * height / 4;
	int new_y_size = new_xdim * height;
	int new_uv_size = new_xdim * height / 4;

	// Combine Y plane horizontally
	for (int row = 0; row < height; row++)
	{
		memcpy(p_out + row * new_xdim, p1_in + row * width, width);
		memcpy(p_out + row * new_xdim + width, p2_in + row * width, width);
		memcpy(p_out + row * new_xdim + 2 * width, p3_in + row * width, width);
		memcpy(p_out + row * new_xdim + 3 * width, p4_in + row * width, width);
	}
	// Combine U plane horizontally
	for (int row = 0; row < height / 2; row++)
	{
		memcpy(p_out + new_y_size + row * new_xdim / 2,
			   p1_in + y_size + row * width / 2, width / 2);
		memcpy(p_out + new_y_size + row * new_xdim / 2 + width / 2,
			   p2_in + y_size + row * width / 2, width / 2);
		memcpy(p_out + new_y_size + row * new_xdim / 2 + width,
			   p3_in + y_size + row * width / 2, width / 2);
		memcpy(p_out + new_y_size + row * new_xdim / 2 + width + width / 2,
			   p4_in + y_size + row * width / 2, width / 2);
	}
	// Combine V plane horizontally
	for (int row = 0; row < height / 2; row++)
	{
		memcpy(p_out + new_y_size + new_uv_size + row * new_xdim / 2,
			   p1_in + y_size + uv_size + row * width / 2, width / 2);
		memcpy(p_out + new_y_size + new_uv_size + row * new_xdim / 2 + width / 2,
			   p2_in + y_size + uv_size + row * width / 2, width / 2);
		memcpy(p_out + new_y_size + new_uv_size + row * new_xdim / 2 + width,
			   p3_in + y_size + uv_size + row * width / 2, width / 2);
		memcpy(p_out + new_y_size + new_uv_size + row * new_xdim / 2 + width + width / 2,
			   p4_in + y_size + uv_size + row * width / 2, width / 2);
	}
};

void combine_yuv_h(unsigned char* p1_in,unsigned char* p2_in,unsigned char* p_out,int width,int height)
{
		// Calculate sizes for Y, U, V planes
		int new_xdim = width * 2;
		int y_size = width * height;
		int uv_size = width * height / 4;
		int new_y_size = new_xdim * height;
		int new_uv_size = new_xdim * height / 4;

		// Combine Y plane horizontally
		for (int row = 0; row < height; row++)
		{
			memcpy(p_out + row * new_xdim, p1_in + row * width, width);
			memcpy(p_out + row * new_xdim + width, p2_in + row * width, width);
		}
		// Combine U plane horizontally
		for (int row = 0; row < height / 2; row++)
		{
			memcpy(p_out + new_y_size + row * new_xdim / 2,
				   p1_in + y_size + row * width / 2, width / 2);
			memcpy(p_out + new_y_size + row * new_xdim / 2 + width / 2,
				   p2_in + y_size + row * width / 2, width / 2);
		}
		// Combine V plane horizontally
		for (int row = 0; row < height / 2; row++)
		{
			memcpy(p_out + new_y_size + new_uv_size + row * new_xdim / 2,
				   p1_in + y_size + uv_size + row * width / 2, width / 2);
			memcpy(p_out + new_y_size + new_uv_size + row * new_xdim / 2 + width / 2,
				   p2_in + y_size + uv_size + row * width / 2, width / 2);
		}
};

void combine_yuv_v(unsigned char* p1_in, unsigned char* p2_in, unsigned char* p_out, int width, int height)
{
	int new_height = height * 2;
	int y_size = width * height;
	int uv_size = width * height / 4;
	int new_y_size = width * new_height;
	int new_uv_size = width * new_height / 4;

	// Combine Y plane vertically
	memcpy(p_out, p1_in, y_size);
	memcpy(p_out + y_size, p2_in, y_size);

	// Combine U plane vertically
	memcpy(p_out + new_y_size, p1_in + y_size, uv_size);
	memcpy(p_out + new_y_size + uv_size, p2_in + y_size, uv_size);

	// Combine V plane vertically
	memcpy(p_out + new_y_size + new_uv_size, p1_in + y_size + uv_size, uv_size);
	memcpy(p_out + new_y_size + new_uv_size + uv_size, p2_in + y_size + uv_size, uv_size);
};

void whatswrong()
{	
	ARG_COLORSPACE = XVID_CSP_I420;
	ARG_FRAMERATE = 25.00f; /* default value */
	ARG_PACKED = 0;
	ARG_CQ = DEFAULT_QUANT;
	XDIM = 480;
	YDIM = 200;

	unsigned char *in_fn_stream = "C:/work/ana_video/video_raw_4_test";
	//	unsigned char* in_fn_stream = "C:/download/video_data/enc.avi";
	unsigned char *in_stream_info = "C:/work/ana_video/video_raw_4_test_info";
	unsigned char *ot_fn_yuv = "C:/work/ana_video/video_raw_4_test.yuv";
	unsigned char *out_dec_info = "C:/work/ana_video/video_raw_4_test_dec_info.txt";

	unsigned char *out_fn_stream = "C:/work/ana_video/encoded_video_stream";

	unsigned char *mp4_buffer = NULL;
	unsigned char *mp4_ptr = NULL;
	unsigned char *out_buffer = NULL;
	unsigned char *es_buffer = NULL;
	int useful_bytes;
	int chunk;

	xvid_decoder decoder_one;
	xvid_decoder decoder_two;

	double totaldectime;

	long totalsize;
	int status;

	int use_assembler = 1;
	int debug_level = 0;

	char filename[256];

	FILE *in_file;
	FILE *info_file = NULL;
	FILE *dec_fp = NULL;
	FILE *out_info_fp = NULL;
	FILE *out_file = NULL;

	int filenr;
	int i;
	int encoded_frm_num = 0;

	in_file = fopen(in_fn_stream, "rb");
	if (in_file == NULL)
	{
		fprintf(stderr, "Error opening input file %s\n", in_fn_stream);
		return (-1);
	}

	dec_fp = fopen(ot_fn_yuv, "wb");
	if (dec_fp == NULL)
	{
		fprintf(stderr, "Error opening output file %s\n", ot_fn_yuv);
		fclose(in_file);
		return (-1);
	}

	info_file = fopen(in_stream_info, "rb");
	if (info_file == NULL)
	{
		fprintf(stderr, "Error opening info file %s\n", in_stream_info);
		fclose(in_file);
		fclose(dec_fp);
		return (-1);
	}

	out_info_fp = fopen(out_dec_info, "w");

	/*stream for new imag*/
	out_file = fopen(out_fn_stream, "wb");

	/* Read the stream info */

	fseek(info_file, 0, SEEK_END);
	long info_file_size = ftell(info_file);
	fseek(info_file, 0, SEEK_SET);
	printf("Info file size: %ld bytes\n", info_file_size);

	int block_num = info_file_size / sizeof(struct block_info);

	void *dec_handle = NULL;
	out_buffer = (unsigned char *)malloc(BUFFER_SIZE);

	/* Memory for encoded mp4 stream */
	mp4_buffer = (unsigned char *)malloc(BUFFER_SIZE);
	mp4_ptr = mp4_buffer;

	/* Memory for re encoded mp4 stream */
	es_buffer = (unsigned char *)malloc(BUFFER_SIZE);
	if (!es_buffer)
		return -1;

	/*****************************************************************************
	 *        Xvid PART  Start
	 ****************************************************************************/
	/*init decoders*/
	status = dec_init(&decoder_one, use_assembler, debug_level);
	if (status)
	{
		fprintf(stderr,
				"Decore INIT problem, return value %d\n", status);
		return -1;
	}

	status = dec_init(&decoder_two, use_assembler, debug_level);
	if (status)
	{
		fprintf(stderr,
				"Decore INIT problem, return value %d\n", status);
		return -1;
	}

	/*init encoder*/
	xvid_gbl_init_t xvid_gbl_init;
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init));
	xvid_gbl_init.version = XVID_VERSION;
	xvid_gbl_init.debug = 0;
	xvid_gbl_init.cpu_flags = 0;
	/* Initialize Xvid core -- Should be done once per __process__ */
	xvid_global(NULL, XVID_GBL_INIT, &xvid_gbl_init, NULL);

	/* Internal structures (handles) for encoding */
	void *enc_handle = NULL;
	int width = 480 * 2;
	int height = 200;
	int result = enc_init(&enc_handle, width, height);
	if (result)
	{
		fprintf(stderr, "Encore INIT problem, return value %d\n", result);
		return;
	}

	useful_bytes = 0;

	for (int i = 0; i < block_num; i++)
	{
		struct block_info info;
		fread(&info, sizeof(struct block_info), 1, info_file);
		fseek(in_file, info.offset, SEEK_SET);
		fread(mp4_buffer, 1, info.size, in_file);
		memcpy(decoder_one.es_frm_buffer, mp4_buffer, info.size);
		memcpy(decoder_two.es_frm_buffer, mp4_buffer, info.size);
		useful_bytes = info.size;
		int used_bytes = dec_frame(&decoder_one, decoder_one.es_frm_buffer, decoder_one.yuv_buffer, useful_bytes);
		used_bytes = dec_frame(&decoder_two, decoder_two.es_frm_buffer, decoder_two.yuv_buffer, useful_bytes);
		unsigned char *p1 = decoder_one.yuv_buffer;
		unsigned char *p2 = decoder_one.yuv_buffer;

		// Calculate sizes for Y, U, V planes
		int new_xdim = XDIM * 2;
		int y_size = XDIM * YDIM;
		int uv_size = XDIM * YDIM / 4;
		int new_y_size = new_xdim * YDIM;
		int new_uv_size = new_xdim * YDIM / 4;

		// Combine Y plane horizontally
		for (int row = 0; row < YDIM; row++)
		{
			memcpy(out_buffer + row * new_xdim, p1 + row * XDIM, XDIM);
			memcpy(out_buffer + row * new_xdim + XDIM, p2 + row * XDIM, XDIM);
		}
		// Combine U plane horizontally
		for (int row = 0; row < YDIM / 2; row++)
		{
			memcpy(out_buffer + new_y_size + row * new_xdim / 2,
				   p1 + y_size + row * XDIM / 2, XDIM / 2);
			memcpy(out_buffer + new_y_size + row * new_xdim / 2 + XDIM / 2,
				   p2 + y_size + row * XDIM / 2, XDIM / 2);
		}
		// Combine V plane horizontally
		for (int row = 0; row < YDIM / 2; row++)
		{
			memcpy(out_buffer + new_y_size + new_uv_size + row * new_xdim / 2,
				   p1 + y_size + uv_size + row * XDIM / 2, XDIM / 2);
			memcpy(out_buffer + new_y_size + new_uv_size + row * new_xdim / 2 + XDIM / 2,
				   p2 + y_size + uv_size + row * XDIM / 2, XDIM / 2);
		}

		fwrite(out_buffer, 1, 3 * XDIM * 2 * YDIM / 2, dec_fp);
		int m4v_size = enc_main(enc_handle, out_buffer, es_buffer,new_xdim);
		if (m4v_size > 0)
		{
			/* Save ES stream */
			fwrite(es_buffer, 1, m4v_size, out_file);
		}
	}

	fclose(dec_fp);
	fclose(in_file);
	fclose(info_file);
	fclose(out_info_fp);
	fclose(out_file);

};

void what_the_problem()
{
	ARG_COLORSPACE = XVID_CSP_I420;
	ARG_FRAMERATE = 25.00f; /* default value */
	ARG_CQ = DEFAULT_QUANT;
	XDIM = 960;
	YDIM = 200;
	ARG_SAVEMPEGSTREAM = 1;
	xvid_gbl_init_t xvid_gbl_init;
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init));
	xvid_gbl_init.version = XVID_VERSION;
	xvid_gbl_init.debug = 0;
	xvid_gbl_init.cpu_flags = 0;
	/* Initialize Xvid core -- Should be done once per __process__ */
	xvid_global(NULL, XVID_GBL_INIT, &xvid_gbl_init, NULL);

	/* Internal structures (handles) for encoding */
	void *enc_handle = NULL;
	int width = 960;
	int height = 200;
	int result = enc_init(&enc_handle, width, height);
	if (result)
	{
		fprintf(stderr, "Encore INIT problem, return value %d\n", result);
		return;
	}

	char *infilename = "C:/work/ana_video/video_raw_4_test_norm.yuv";
	char *outfilename = "C:/work/ana_video/teststream";

	int totalsize;

	unsigned char *mp4_buffer = NULL;
	unsigned char *in_buffer = NULL;

	int m4v_size;

	FILE *in_file = stdin;
	FILE *out_file = NULL;

	char filename[256];

	in_file = fopen(infilename, "rb");
	if (in_file == NULL)
	{
		fprintf(stderr, "Error opening input file %s\n", ARG_INPUTFILE);
		return;
	}
	fseek(in_file, 0 * IMAGE_SIZE(XDIM, YDIM), SEEK_SET);

	out_file = fopen(outfilename, "wb");
	if (out_file == NULL)
	{
		fprintf(stderr, "Error opening output file %s\n", outfilename);
		fclose(in_file);
		return;
	}

	in_buffer = (unsigned char *)malloc(4 * XDIM * YDIM);
	/* this should really be enough memory ! */
	mp4_buffer = (unsigned char *)malloc(IMAGE_SIZE(XDIM, YDIM) * 2);

	totalsize = 0;
	int size_yuv_img = IMAGE_SIZE(width, height);

	do
	{
		int len_readed = fread(in_buffer, 1, size_yuv_img, in_file);
		if (len_readed != size_yuv_img)
			break;

		m4v_size = enc_main(enc_handle, in_buffer, mp4_buffer,XDIM);

		if (m4v_size < 0)
			break;

		/* Update encoding time stats */
		totalsize += m4v_size;

		/*****************************************************************************
		 *                       Save stream to file
		 ****************************************************************************/
		if (m4v_size > 0 && ARG_SAVEMPEGSTREAM)
		{
			/* Save ES stream */
			fwrite(mp4_buffer, 1, m4v_size, out_file);
		}

	} while (1);

	int xerr = xvid_encore(enc_handle, XVID_ENC_DESTROY, NULL, NULL);

	if (in_file)
		fclose(in_file);
	if (out_file)
		fclose(out_file);
	
};

/*****************************************************************************
 *               "helper" functions
 ****************************************************************************/

/* return the current time in milli seconds */
static double
msecond()
{
#ifndef WIN32
	struct timeval tv;
	gettimeofday(&tv, 0);
	return ((double)tv.tv_sec * 1.0e3 + (double)tv.tv_usec * 1.0e-3);
#else
	clock_t clk;
	clk = clock();
	return (clk * 1000.0 / CLOCKS_PER_SEC);
#endif
}

/*****************************************************************************
 *              output functions
 ****************************************************************************/

static int write_image(char *prefix, unsigned char *image, int filenr)
{
	char filename[1024];
	char *ext;
	int ret;

	if (FORMAT == USE_PNM && BPP == 1)
	{
		ext = "pgm";
	}
	else if (FORMAT == USE_PNM && BPP == 3)
	{
		ext = "pnm";
	}
	else if (FORMAT == USE_YUV)
	{
		ext = "yuv";
	}
	else if (FORMAT == USE_TGA)
	{
		ext = "tga";
	}
	else
	{
		fprintf(stderr, "Bug: should not reach this path code -- please report to xvid-devel@xvid.org with command line options used");
		exit(-1);
	}

	if (FORMAT == USE_YUV)
	{
		sprintf(filename, "%s.%s", prefix, ext);

		if (!filenr)
		{
			FILE *fp = fopen(filename, "wb");
			fclose(fp);
		}
	}
	else
		sprintf(filename, "%s%05d.%s", prefix, filenr, ext);

	if (FORMAT == USE_PNM)
	{
		ret = write_pnm(filename, image);
	}
	else if (FORMAT == USE_YUV)
	{
		ret = write_yuv(filename, image);
	}
	else
	{
		ret = write_tga(filename, image);
	}

	return (ret);
}

/*****************************************************************************
 * Routines for decoding: init decoder, use, and stop decoder
 ****************************************************************************/

/* init decoder before first run */
static int
dec_init(xvid_decoder *decoder, int use_assembler, int debug_level)
{
	int ret;

	xvid_gbl_init_t xvid_gbl_init;
	xvid_gbl_info_t xvid_gbl_info;

	/* Reset the structure with zeros */
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init_t));
	memset(&decoder->xvid_dec_create, 0, sizeof(xvid_dec_create_t));
	memset(&xvid_gbl_info, 0, sizeof(xvid_gbl_info));

	/*------------------------------------------------------------------------
	 * Xvid core initialization
	 *----------------------------------------------------------------------*/

	xvid_gbl_info.version = XVID_VERSION;
	xvid_global(NULL, XVID_GBL_INFO, &xvid_gbl_info, NULL);

	if (xvid_gbl_info.build != NULL)
	{
		fprintf(stderr, "xvidcore build version: %s\n", xvid_gbl_info.build);
	}
	fprintf(stderr, "Bitstream version: %d.%d.%d\n", XVID_VERSION_MAJOR(xvid_gbl_info.actual_version), XVID_VERSION_MINOR(xvid_gbl_info.actual_version), XVID_VERSION_PATCH(xvid_gbl_info.actual_version));
	fprintf(stderr, "Detected CPU flags: ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_ASM)
		fprintf(stderr, "ASM ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_MMX)
		fprintf(stderr, "MMX ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_MMXEXT)
		fprintf(stderr, "MMXEXT ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_SSE)
		fprintf(stderr, "SSE ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_SSE2)
		fprintf(stderr, "SSE2 ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_SSE3)
		fprintf(stderr, "SSE3 ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_SSE41)
		fprintf(stderr, "SSE41 ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_3DNOW)
		fprintf(stderr, "3DNOW ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_3DNOWEXT)
		fprintf(stderr, "3DNOWEXT ");
	if (xvid_gbl_info.cpu_flags & XVID_CPU_TSC)
		fprintf(stderr, "TSC ");
	fprintf(stderr, "\n");
	fprintf(stderr, "Detected %d cpus,", xvid_gbl_info.num_threads);
	if (!ARG_THREADS)
		ARG_THREADS = xvid_gbl_info.num_threads;
	fprintf(stderr, " using %d threads.\n", ARG_THREADS);

	/* Version */
	xvid_gbl_init.version = XVID_VERSION;

	/* Assembly setting */
	if (use_assembler)
#ifdef ARCH_IS_IA64
		xvid_gbl_init.cpu_flags = XVID_CPU_FORCE | XVID_CPU_IA64;
#else
		xvid_gbl_init.cpu_flags = 0;
#endif
	else
		xvid_gbl_init.cpu_flags = XVID_CPU_FORCE;

	xvid_gbl_init.debug = debug_level;

	xvid_global(NULL, 0, &xvid_gbl_init, NULL);

	/*------------------------------------------------------------------------
	 * Xvid decoder initialization
	 *----------------------------------------------------------------------*/

	/* Version */
	decoder->xvid_dec_create.version = XVID_VERSION;

	/*
	 * Image dimensions -- set to 0, xvidcore will resize when ever it is
	 * needed
	 */
	decoder->xvid_dec_create.width = 0;
	decoder->xvid_dec_create.height = 0;

	decoder->xvid_dec_create.num_threads = ARG_THREADS;

	ret = xvid_decore(NULL, XVID_DEC_CREATE, &(decoder->xvid_dec_create), NULL);

	return (ret);
}

/* decode one frame  */
static int
dec_frame(xvid_decoder *decoder, unsigned char *istream,
		  unsigned char *ostream,
		  int istream_size)
{
	int used_bytes;
	int chunk = 0;
	int useful_bytes = istream_size;
	int totalsize = 0;
	unsigned char *mp4_ptr = istream;
	do
	{
		used_bytes = dec_main(decoder, mp4_ptr, ostream, useful_bytes);

		/* Update buffer pointers */
		if (used_bytes > 0)
		{
			mp4_ptr += used_bytes;
			useful_bytes -= used_bytes;
			/* Total size */
			totalsize += used_bytes;
		}

	} while (decoder->xvid_dec_stats.type <= 0 && useful_bytes > MIN_USEFUL_BYTES);

	return totalsize;
};

/* decode one frame  */
static int
dec_main(xvid_decoder *decoder, unsigned char *istream,
		 unsigned char *ostream,
		 int istream_size)
{

	int ret;

	xvid_dec_frame_t xvid_dec_frame;

	/* Reset all structures */
	memset(&xvid_dec_frame, 0, sizeof(xvid_dec_frame_t));
	memset(&decoder->xvid_dec_stats, 0, sizeof(xvid_dec_stats_t));

	/* Set version */
	xvid_dec_frame.version = XVID_VERSION;
	decoder->xvid_dec_stats.version = XVID_VERSION;

	/* No general flags to set */
	if (POSTPROC == 1)
		xvid_dec_frame.general = XVID_DEBLOCKY | XVID_DEBLOCKUV;
	else if (POSTPROC == 2)
		xvid_dec_frame.general = XVID_DEBLOCKY | XVID_DEBLOCKUV | XVID_DERINGY | XVID_DERINGUV;
	else
		xvid_dec_frame.general = 0;

	/* Input stream */
	xvid_dec_frame.bitstream = istream;
	xvid_dec_frame.length = istream_size;

	/* Output frame structure */
	xvid_dec_frame.output.plane[0] = ostream;
	xvid_dec_frame.output.stride[0] = XDIM * BPP;
	xvid_dec_frame.output.csp = CSP;

	ret = xvid_decore(decoder->xvid_dec_create.handle, XVID_DEC_DECODE, &xvid_dec_frame, &decoder->xvid_dec_stats);

	return (ret);
}

/* close decoder to release resources */
static int
dec_stop(xvid_decoder *decoder)
{
	int ret;

	ret = xvid_decore(decoder->xvid_dec_create.handle, XVID_DEC_DESTROY, NULL, NULL);

	return (ret);
};

void sort_zones(zone_t *zones, int zone_num, int *sel)
{
	int i, j;
	zone_t tmp;
	for (i = 0; i < zone_num; i++)
	{
		int cur = i;
		int min_f = zones[i].frame;
		for (j = i + 1; j < zone_num; j++)
		{
			if (zones[j].frame < min_f)
			{
				min_f = zones[j].frame;
				cur = j;
			}
		}
		if (cur != i)
		{
			tmp = zones[i];
			zones[i] = zones[cur];
			zones[cur] = tmp;
			if (i == *sel)
				*sel = cur;
			else if (cur == *sel)
				*sel = i;
		}
	}
}

/* constant-quant zones for fixed quant encoding */
static void
prepare_cquant_zones()
{

	int i = 0;
	if (NUM_ZONES == 0 || ZONES[0].frame != 0)
	{
		/* first zone does not start at frame 0 or doesn't exist */

		if (NUM_ZONES >= MAX_ZONES)
			NUM_ZONES--; /* we sacrifice last zone */

		ZONES[NUM_ZONES].frame = 0;
		ZONES[NUM_ZONES].mode = XVID_ZONE_QUANT;
		ZONES[NUM_ZONES].modifier = (int)ARG_CQ;
		ZONES[NUM_ZONES].type = XVID_TYPE_AUTO;
		ZONES[NUM_ZONES].greyscale = 0;
		ZONES[NUM_ZONES].chroma_opt = 0;
		ZONES[NUM_ZONES].bvop_threshold = 0;
		ZONES[NUM_ZONES].cartoon_mode = 0;
		NUM_ZONES++;

		sort_zones(ZONES, NUM_ZONES, &i);
	}

	/* step 2: let's change all weight zones into quant zones */

	for (i = 0; i < NUM_ZONES; i++)
		if (ZONES[i].mode == XVID_ZONE_WEIGHT)
		{
			ZONES[i].mode = XVID_ZONE_QUANT;
			ZONES[i].modifier = (int)((100 * ARG_CQ) / ZONES[i].modifier);
		}
}

#define FRAMERATE_INCR 1001

/* Gobal encoder init, once per process */
void enc_gbl(int use_assembler)
{
	xvid_gbl_init_t xvid_gbl_init;

	/*------------------------------------------------------------------------
	 * Xvid core initialization
	 *----------------------------------------------------------------------*/

	/* Set version -- version checking will done by xvidcore */
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init));
	xvid_gbl_init.version = XVID_VERSION;
	xvid_gbl_init.debug = ARG_DEBUG;

	/* Do we have to enable ASM optimizations ? */
	if (use_assembler)
	{

#ifdef ARCH_IS_IA64
		xvid_gbl_init.cpu_flags = XVID_CPU_FORCE | XVID_CPU_ASM;
#else
		xvid_gbl_init.cpu_flags = 0;
#endif
	}
	else
	{
		xvid_gbl_init.cpu_flags = XVID_CPU_FORCE;
	}

	/* Initialize Xvid core -- Should be done once per __process__ */
	xvid_global(NULL, XVID_GBL_INIT, &xvid_gbl_init, NULL);
	ARG_CPU_FLAGS = xvid_gbl_init.cpu_flags;
}

/* Initialize encoder for first use, pass all needed parameters to the codec */
static int
enc_init(void **enc_handle, int width, int height)
{
	int xerr;
	// xvid_plugin_cbr_t cbr;
	xvid_plugin_single_t single;
	xvid_plugin_2pass1_t rc2pass1;
	xvid_plugin_2pass2_t rc2pass2;
	xvid_plugin_ssim_t ssim;
	xvid_plugin_lumimasking_t masking;
	// xvid_plugin_fixed_t rcfixed;
	xvid_enc_plugin_t plugins[8];
	xvid_enc_create_t xvid_enc_create;
	int i;

	/*------------------------------------------------------------------------
	 * Xvid encoder initialization
	 *----------------------------------------------------------------------*/

	/* Version again */
	memset(&xvid_enc_create, 0, sizeof(xvid_enc_create));
	xvid_enc_create.version = XVID_VERSION;

	/* Width and Height of input frames */
	xvid_enc_create.width = width;
	xvid_enc_create.height = height;
	xvid_enc_create.profile = 0xf5; /* Unrestricted */

	/* init plugins  */

	xvid_enc_create.plugins = plugins;
	xvid_enc_create.num_plugins = 0;

	if (ARG_SINGLE)
	{
		memset(&single, 0, sizeof(xvid_plugin_single_t));
		single.version = XVID_VERSION;
		single.bitrate = ARG_BITRATE;
		single.reaction_delay_factor = ARG_REACTION;
		single.averaging_period = ARG_AVERAGING;
		single.buffer = ARG_SMOOTHER;

		plugins[xvid_enc_create.num_plugins].func = xvid_plugin_single;
		plugins[xvid_enc_create.num_plugins].param = &single;
		xvid_enc_create.num_plugins++;
		if (!ARG_BITRATE)
			prepare_cquant_zones();
	}

	if (ARG_PASS2)
	{
		memset(&rc2pass2, 0, sizeof(xvid_plugin_2pass2_t));
		rc2pass2.version = XVID_VERSION;
		rc2pass2.filename = ARG_PASS2;
		rc2pass2.bitrate = ARG_BITRATE;

		rc2pass2.keyframe_boost = ARG_KBOOST;
		rc2pass2.curve_compression_high = ARG_CHIGH;
		rc2pass2.curve_compression_low = ARG_CLOW;
		rc2pass2.overflow_control_strength = ARG_OVERSTRENGTH;
		rc2pass2.max_overflow_improvement = ARG_OVERIMPROVE;
		rc2pass2.max_overflow_degradation = ARG_OVERDEGRADE;
		rc2pass2.kfreduction = ARG_KREDUCTION;
		rc2pass2.kfthreshold = ARG_KTHRESH;
		rc2pass2.container_frame_overhead = ARG_OVERHEAD;

		//		An example of activating VBV could look like this
		rc2pass2.vbv_size = ARG_VBVSIZE;
		rc2pass2.vbv_initial = (ARG_VBVSIZE * 3) / 4;
		rc2pass2.vbv_maxrate = ARG_VBVMAXRATE;
		rc2pass2.vbv_peakrate = ARG_VBVPEAKRATE;

		plugins[xvid_enc_create.num_plugins].func = xvid_plugin_2pass2;
		plugins[xvid_enc_create.num_plugins].param = &rc2pass2;
		xvid_enc_create.num_plugins++;
	}

	/* Zones stuff */
	xvid_enc_create.zones = (xvid_enc_zone_t *)malloc(sizeof(xvid_enc_zone_t) * NUM_ZONES);
	xvid_enc_create.num_zones = NUM_ZONES;
	for (i = 0; i < xvid_enc_create.num_zones; i++)
	{
		xvid_enc_create.zones[i].frame = ZONES[i].frame;
		xvid_enc_create.zones[i].base = 100;
		xvid_enc_create.zones[i].mode = ZONES[i].mode;
		xvid_enc_create.zones[i].increment = ZONES[i].modifier;
	}

	xvid_enc_create.num_threads = ARG_THREADS;
	xvid_enc_create.num_slices = ARG_SLICES;

	/* Frame rate  */
	xvid_enc_create.fincr = ARG_DWSCALE;
	xvid_enc_create.fbase = ARG_DWRATE;

	/* Maximum key frame interval */
	if (ARG_MAXKEYINTERVAL > 0)
	{
		xvid_enc_create.max_key_interval = ARG_MAXKEYINTERVAL;
	}
	else
	{
		xvid_enc_create.max_key_interval = (int)ARG_FRAMERATE * 10;
	}

	xvid_enc_create.min_quant[0] = ARG_QUANTS[0];
	xvid_enc_create.min_quant[1] = ARG_QUANTS[2];
	xvid_enc_create.min_quant[2] = ARG_QUANTS[4];
	xvid_enc_create.max_quant[0] = ARG_QUANTS[1];
	xvid_enc_create.max_quant[1] = ARG_QUANTS[3];
	xvid_enc_create.max_quant[2] = ARG_QUANTS[5];

	/* Bframes settings */
	xvid_enc_create.max_bframes = ARG_MAXBFRAMES;
	xvid_enc_create.bquant_ratio = ARG_BQRATIO;
	xvid_enc_create.bquant_offset = ARG_BQOFFSET;

	/* Frame drop ratio */
	xvid_enc_create.frame_drop_ratio = ARG_FRAMEDROP;

	/* Start frame number */
	xvid_enc_create.start_frame_num = 0;

	/* Global encoder options */
	xvid_enc_create.global = 0;

	if (ARG_PACKED)
		xvid_enc_create.global |= XVID_GLOBAL_PACKED;

	if (ARG_CLOSED_GOP)
		xvid_enc_create.global |= XVID_GLOBAL_CLOSED_GOP;

	if (ARG_STATS)
		xvid_enc_create.global |= XVID_GLOBAL_EXTRASTATS_ENABLE;

	/* I use a small value here, since will not encode whole movies, but short clips */
	xerr = xvid_encore(NULL, XVID_ENC_CREATE, &xvid_enc_create, NULL);

	/* Retrieve the encoder instance from the structure */
	*enc_handle = xvid_enc_create.handle;

	free(xvid_enc_create.zones);

	return (xerr);
}

static int
enc_main(void *enc_handle,
		 unsigned char *image,
		 unsigned char *bitstream,int width)
{
	int ret;

	xvid_enc_frame_t xvid_enc_frame;
	xvid_enc_stats_t xvid_enc_stats;

	/* Version for the frame and the stats */
	memset(&xvid_enc_frame, 0, sizeof(xvid_enc_frame));
	xvid_enc_frame.version = XVID_VERSION;

	memset(&xvid_enc_stats, 0, sizeof(xvid_enc_stats));
	xvid_enc_stats.version = XVID_VERSION;

	/* Bind output buffer */
	xvid_enc_frame.bitstream = bitstream;
	xvid_enc_frame.length = -1;

	/* Initialize input image fields */
	if (image)
	{
		xvid_enc_frame.input.plane[0] = image;
		xvid_enc_frame.input.csp = ARG_COLORSPACE;
		xvid_enc_frame.input.stride[0] = width;
	}
	else
	{
		xvid_enc_frame.input.csp = XVID_CSP_NULL;
	}

	/* Set up core's general features */
	xvid_enc_frame.vol_flags = 0;
	xvid_enc_frame.par = ARG_PAR;

	/* Set up core's general features */
	xvid_enc_frame.vop_flags = vop_presets[ARG_QUALITY];
	xvid_enc_frame.vop_flags |= XVID_VOP_HALFPEL;
	xvid_enc_frame.vop_flags |= XVID_VOP_HQACPRED;
	xvid_enc_frame.vop_flags |= XVID_VOP_TRELLISQUANT;

	/* Frame type -- taken from function call parameter */
	/* Sometimes we might want to force the last frame to be a P Frame */
	xvid_enc_frame.type = XVID_TYPE_AUTO;

	/* Force the right quantizer -- It is internally managed by RC plugins */
	xvid_enc_frame.quant = 0;
	xvid_enc_frame.motion |= XVID_ME_CHROMA_PVOP + XVID_ME_CHROMA_BVOP;

	/* Set up motion estimation flags */
	xvid_enc_frame.motion |= motion_presets[ARG_QUALITY];

	xvid_enc_frame.vop_flags |= XVID_VOP_MODEDECISION_RD;
	/* Not sure what this does */

	/* frame-based stuff */
	//	apply_zone_modifiers(&xvid_enc_frame, 0);

	/* Encode the frame */
	ret = xvid_encore(enc_handle, XVID_ENC_ENCODE, &xvid_enc_frame,
					  &xvid_enc_stats);

	//	*stats_type = xvid_enc_stats.type;
	//	*stats_quant = xvid_enc_stats.quant;
	//	*stats_length = xvid_enc_stats.length;

	return (ret);
}

static void apply_zone_modifiers(xvid_enc_frame_t *frame, int framenum)
{
	int i;

	for (i = 0; i < NUM_ZONES && ZONES[i].frame <= framenum; i++)
		;

	if (--i < 0)
		return; /* there are no zones, or we're before the first zone */

	if (framenum == ZONES[i].frame)
		frame->type = ZONES[i].type;

	if (ZONES[i].greyscale)
	{
		frame->vop_flags |= XVID_VOP_GREYSCALE;
	}

	if (ZONES[i].chroma_opt)
	{
		frame->vop_flags |= XVID_VOP_CHROMAOPT;
	}

	if (ZONES[i].cartoon_mode)
	{
		frame->vop_flags |= XVID_VOP_CARTOON;
		frame->motion |= XVID_ME_DETECT_STATIC_MOTION;
	}

	if (ARG_MAXBFRAMES)
	{
		frame->bframe_threshold = ZONES[i].bvop_threshold;
	}
}
