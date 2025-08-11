/*****************************************************************************
 *
 *  XVID MPEG-4 VIDEO CODEC
 *  - Console based decoding test application  -
 *
 *  Copyright(C) 2002-2003 Christoph Lampert
 *               2002-2003 Edouard Gomez <ed.gomez@free.fr>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307 USA
 *
 * $Id: xvid_decraw.c 1985 2011-05-18 09:02:35Z Isibaar $
 *
 ****************************************************************************/

/*****************************************************************************
 *		                    
 *  Application notes :
 *		                    
 *  An MPEG-4 bitstream is read from an input file (or stdin) and decoded,
 *  the speed for this is measured.
 *
 *  The program is plain C and needs no libraries except for libxvidcore, 
 *  and maths-lib.
 *		                   
 *  Use ./xvid_decraw -help for a list of options
 * 
 ****************************************************************************/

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
static int FORMAT = USE_PNM;
static int POSTPROC = 0;
static 	int ARG_THREADS = 0;

static char filepath[256] = "./";
static void *dec_handle = NULL;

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
static int dec_init(int use_assembler, int debug_level);
static int dec_main(unsigned char *istream,
					unsigned char *ostream,
					int istream_size,
					xvid_dec_stats_t *xvid_dec_stats);
static int dec_stop();
static void usage();
static int write_image(char *prefix, unsigned char *image, int filenr);
static int write_pnm(char *filename, unsigned char *image);
static int write_tga(char *filename, unsigned char *image);
static int write_yuv(char *filename, unsigned char *image);

//encoding functions

/* Zone Related Functions */
static void apply_zone_modifiers(xvid_enc_frame_t * frame, int framenum);
static void prepare_cquant_zones();
void sort_zones(zone_t * zones, int zone_num, int * sel);
static void enc_gbl(int use_assembler);
static int  enc_init(void **enc_handle,int width,int height);
static int enc_main(void *enc_handle, unsigned char *image, unsigned char *bitstream);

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

/*****************************************************************************
 *        Main program
 ****************************************************************************/
void what_the_problem();
int main(int argc, char *argv[])
{
	ARG_COLORSPACE = XVID_CSP_I420;
	ARG_FRAMERATE = 25.00f; /* default value */
	ARG_CQ = DEFAULT_QUANT;
	XDIM = 480;
	YDIM = 200;
	ARG_SAVEMPEGSTREAM = 1;

//	what_the_problem();
//	return 1;
	unsigned char *mp4_buffer = NULL;
	unsigned char *mp4_ptr    = NULL;
	unsigned char *out_buffer = NULL;
	unsigned char *es_buffer = NULL;
	int useful_bytes;
	int chunk;
	xvid_dec_stats_t xvid_dec_stats;
	
	double totaldectime;
  
	long totalsize;
	int status;
  
	int use_assembler = 1;
	int debug_level = 0;
  
	char filename[256];
  
	FILE *in_file;
	int filenr;
	int i;
	int encoded_frm_num = 0;

	printf("xvid_decraw - raw mpeg4 bitstream decoder ");
	printf("written by Christoph Lampert\n\n");

/*****************************************************************************
 * Command line parsing
 ****************************************************************************/

	for (i=1; i< argc; i++) {
 
		if (strcmp("-noasm", argv[i]) == 0 ) {
			use_assembler = 0;
		} else if (strcmp("-debug", argv[i]) == 0 && i < argc - 1 ) {
			i++;
			if (sscanf(argv[i], "0x%x", &debug_level) != 1) {
				debug_level = atoi(argv[i]);
			}
		} else if (strcmp("-d", argv[i]) == 0) {
			ARG_SAVEDECOUTPUT = 1;
		} else if (strcmp("-i", argv[i]) == 0 && i < argc - 1 ) {
			i++;
			ARG_INPUTFILE = argv[i];
		} else if (strcmp("-m", argv[i]) == 0) {
			ARG_SAVEMPEGSTREAM = 1;
		} else if (strcmp("-c", argv[i]) == 0  && i < argc - 1 ) {
			i++;
			if (strcmp(argv[i], "rgb16") == 0) {
				CSP = XVID_CSP_RGB555;
				BPP = 2;
			} else if (strcmp(argv[i], "rgb24") == 0) {
				CSP = XVID_CSP_BGR;
				BPP = 3;
			} else if (strcmp(argv[i], "rgb32") == 0) {
				CSP = XVID_CSP_BGRA;
				BPP = 4;
			} else if (strcmp(argv[i], "yv12") == 0) {
				CSP = XVID_CSP_YV12;
				BPP = 1;
			} else {
				CSP = XVID_CSP_I420;
				BPP = 1;
			}
		} else if (strcmp("-postproc", argv[i]) == 0 && i < argc - 1 ) {
			i++;
			POSTPROC = atoi(argv[i]);
			if (POSTPROC < 0) POSTPROC = 0;
			if (POSTPROC > 2) POSTPROC = 2;
		} else if (strcmp("-f", argv[i]) == 0 && i < argc -1) {
			i++;
			if (strcmp(argv[i], "tga") == 0) {
				FORMAT = USE_TGA;
			} else if (strcmp(argv[i], "yuv") == 0) {
				FORMAT = USE_YUV;
			} else {
				FORMAT = USE_PNM;
			}
		} else if (strcmp("-threads", argv[i]) == 0 && i < argc -1) {
			i++;
			ARG_THREADS = atoi(argv[i]);
		} else if (strcmp("-help", argv[i]) == 0) {
			usage();
			return(0);
		} else {
			usage();
			exit(-1);
		}
	}
  
#if defined(_MSC_VER)
	if (ARG_INPUTFILE==NULL) {
		fprintf(stderr, "Warning: MSVC build does not read EOF correctly from stdin. Use the -i switch.\n\n");
	}
#endif

/*****************************************************************************
 * Values checking
 ****************************************************************************/

	if ( ARG_INPUTFILE == NULL || strcmp(ARG_INPUTFILE, "stdin") == 0) {
		in_file = stdin;
	}
	else {

		in_file = fopen(ARG_INPUTFILE, "rb");
		if (in_file == NULL) {
			fprintf(stderr, "Error opening input file %s\n", ARG_INPUTFILE);
			return(-1);
		}
	}

	/* PNM/PGM format can't handle 16/32 bit data */
	if (BPP != 1 && BPP != 3 && FORMAT == USE_PNM) {
		FORMAT = USE_TGA;
	}
	if (BPP != 1 && FORMAT == USE_YUV) {
		FORMAT = USE_TGA;
	}


	FILE *enc_fp = fopen("encoded_stream.bin", "wb");
/*****************************************************************************
 *        Memory allocation
 ****************************************************************************/

	out_buffer = (unsigned char *) malloc(BUFFER_SIZE);
	/* Memory for encoded mp4 stream */
	mp4_buffer = (unsigned char *) malloc(BUFFER_SIZE);
	mp4_ptr = mp4_buffer;
	if (!mp4_buffer)
		goto free_all_memory;	

 	/* Memory for re encoded mp4 stream */
	es_buffer = (unsigned char *) malloc(BUFFER_SIZE);
	if (!es_buffer)
		goto free_all_memory;	
   
/*****************************************************************************
 *        Xvid PART  Start
 ****************************************************************************/

	status = dec_init(use_assembler, debug_level);
	if (status) {
		fprintf(stderr,
				"Decore INIT problem, return value %d\n", status);
		goto release_all;
	}


//编码器初始化

	unsigned char* buffer_4_enc = (unsigned char*)malloc(3 * XDIM*YDIM / 2);
	xvid_gbl_init_t xvid_gbl_init;
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init));
	xvid_gbl_init.version = XVID_VERSION;
	xvid_gbl_init.debug = 0;
	xvid_gbl_init.cpu_flags = 0;
	/* Initialize Xvid core -- Should be done once per __process__ */
	xvid_global(NULL, XVID_GBL_INIT, &xvid_gbl_init, NULL);


/*****************************************************************************
 *	                         Main loop
 ****************************************************************************/

	/* Fill the buffer */
	useful_bytes = (int) fread(mp4_buffer, 1, BUFFER_SIZE, in_file);

	totaldectime = 0;
	totalsize = 0;
	filenr = 0;
	mp4_ptr = mp4_buffer;
	chunk = 0;
	
	void *enc_handle = NULL;
	
	//int result = enc_init(&enc_handle,960,400);
	int result = enc_init(&enc_handle,480,200);
	if (result) {
		fprintf(stderr, "Encore INIT problem, return value %d\n", result);
		goto release_all;
	}

	do {
		int used_bytes = 0;
		double dectime;

		/*
		 * If the buffer is half empty or there are no more bytes in it
		 * then fill it.
		 */
		if (mp4_ptr > mp4_buffer + BUFFER_SIZE/2) {
			int already_in_buffer = (int)(mp4_buffer + BUFFER_SIZE - mp4_ptr);

			/* Move data if needed */
			if (already_in_buffer > 0)
				memcpy(mp4_buffer, mp4_ptr, already_in_buffer);

			/* Update mp4_ptr */
			mp4_ptr = mp4_buffer; 

			/* read new data */
            if(!feof(in_file)) {
				useful_bytes += (int) fread(mp4_buffer + already_in_buffer,
									        1, BUFFER_SIZE - already_in_buffer,
									        in_file);
			}
		}


		/* This loop is needed to handle VOL/NVOP reading */
		do {
			/* Decode frame */
			dectime = msecond();
			used_bytes = dec_main(mp4_ptr, out_buffer, useful_bytes, &xvid_dec_stats);
			dectime = msecond() - dectime;

			/* Resize image buffer if needed */
			if(xvid_dec_stats.type == XVID_TYPE_VOL) {

				/* Check if old buffer is smaller */
				if(XDIM*YDIM < xvid_dec_stats.data.vol.width*xvid_dec_stats.data.vol.height) {

					/* Copy new witdh and new height from the vol structure */
					XDIM = xvid_dec_stats.data.vol.width;
					YDIM = xvid_dec_stats.data.vol.height;

					/* Free old output buffer*/
					if(out_buffer) free(out_buffer);

					/* Allocate the new buffer */
					out_buffer = (unsigned char*)malloc(XDIM*YDIM*4);
					if(out_buffer == NULL)
						goto free_all_memory;

					fprintf(stderr, "Resized frame buffer to %dx%d\n", XDIM, YDIM);
				}

				/* Save individual mpeg4 stream if required */
				if(ARG_SAVEMPEGSTREAM) {
					FILE *filehandle = NULL;

					sprintf(filename, "%svolhdr.m4v", filepath);
					filehandle = fopen(filename, "wb");
					if(!filehandle) {
						fprintf(stderr,
								"Error writing vol header mpeg4 stream to file %s\n",
								filename);
					} else {
						fwrite(mp4_ptr, 1, used_bytes, filehandle);
						fclose(filehandle);
					}
				}
			}

			/* Update buffer pointers */
			if(used_bytes > 0) {
				mp4_ptr += used_bytes;
				useful_bytes -= used_bytes;

				/* Total size */
				totalsize += used_bytes;
			}

			if (display_buffer_bytes) {
				printf("Data chunk %d: %d bytes consumed, %d bytes in buffer\n", chunk++, used_bytes, useful_bytes);
			}
		} while (xvid_dec_stats.type <= 0 && useful_bytes > MIN_USEFUL_BYTES);

		/* Check if there is a negative number of useful bytes left in buffer
		 * This means we went too far */
        if(useful_bytes < 0)
            break;
		
    	/* Updated data - Count only usefull decode time */
		totaldectime += dectime;

			
		if (!display_buffer_bytes) {
			printf("Frame %5d: type = %s, dectime(ms) =%6.1f, length(bytes) =%7d\n",
					filenr, type2str(xvid_dec_stats.type), dectime, used_bytes);
		}

		/* Save individual mpeg4 stream if required */
		if(ARG_SAVEMPEGSTREAM) {
			FILE *filehandle = NULL;

			sprintf(filename, "%sframe%05d.m4v", filepath, filenr);
			filehandle = fopen(filename, "wb");
			if(!filehandle) {
				fprintf(stderr,
						"Error writing single mpeg4 stream to file %s\n",
						filename);
			}
			else {
				fwrite(mp4_ptr-used_bytes, 1, used_bytes, filehandle);
				fclose(filehandle);
			}
		}
				
		/* Save output frame if required */
		if (ARG_SAVEDECOUTPUT) {
			sprintf(filename, "%sdec", filepath);

			memcpy(buffer_4_enc, out_buffer, 3 * XDIM*YDIM / 2);
			int encoded_size = enc_main(enc_handle, buffer_4_enc, es_buffer);
			//FILE *enc_fp = fopen("encoded_stream.bin", "ab+");
			if (encoded_size > 0)
				fwrite(es_buffer, 1, encoded_size, enc_fp);

			if (write_image(filename, out_buffer, filenr)) {
				fprintf(stderr,
					"Error writing decoded frame %s\n",
					filename);
			}

			

			// 新增：YUV横向复制一份并编码输出
			if (FORMAT == USE_YUV && BPP == 1 && XDIM > 0 && YDIM > 0) {
				int new_xdim = XDIM * 2;
				int new_ydim = YDIM;
				int y_size = XDIM * YDIM;
				int uv_size = XDIM * YDIM / 4;
				int new_y_size = new_xdim * new_ydim;
				int new_uv_size = new_xdim * new_ydim / 4;
				unsigned char *new_image = (unsigned char*)malloc(new_y_size + 2 * new_uv_size);

				if (new_image) {
					// 横向复制Y分量
					for (int row = 0; row < YDIM; row++) {
						memcpy(new_image + row * new_xdim, out_buffer + row * XDIM, XDIM);
						memcpy(new_image + row * new_xdim + XDIM, out_buffer + row * XDIM, XDIM);
					}
					// 横向复制U分量
					for (int row = 0; row < YDIM / 2; row++) {
						memcpy(new_image + new_y_size + row * new_xdim / 2,
							out_buffer + y_size + row * XDIM / 2, XDIM / 2);
						memcpy(new_image + new_y_size + row * new_xdim / 2 + XDIM / 2,
							out_buffer + y_size + row * XDIM / 2, XDIM / 2);
					}
					// 横向复制V分量
					for (int row = 0; row < YDIM / 2; row++) {
						memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2,
							out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
						memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2 + XDIM / 2,
							out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
					}

					// 编码新图像并输出码流
					// 伪代码：你需要根据实际编码器接口补充
					// unsigned char *encoded_stream = NULL;
					// int encoded_size = enc_main(new_image, new_xdim, new_ydim, &encoded_stream);
					// FILE *enc_fp = fopen("encoded_stream.bin", "ab+");
					// if (enc_fp && encoded_stream && encoded_size > 0) {
					//     fwrite(encoded_stream, 1, encoded_size, enc_fp);
					//     fclose(enc_fp);
					// }
					// if (encoded_stream) free(encoded_stream);



										//fclose(enc_fp);
					encoded_frm_num++;
					free(new_image);
				}
			}
		}

		filenr++;

	} while (useful_bytes > MIN_USEFUL_BYTES || !feof(in_file));

	useful_bytes = 0; /* Empty buffer */

/*****************************************************************************
 *     Flush decoder buffers
 ****************************************************************************/

	do {

		/* Fake vars */
		int used_bytes;
		double dectime;

		do {
			dectime = msecond();
			used_bytes = dec_main(NULL, out_buffer, -1, &xvid_dec_stats);
			dectime = msecond() - dectime;
			if (display_buffer_bytes) {
				printf("Data chunk %d: %d bytes consumed, %d bytes in buffer\n", chunk++, used_bytes, useful_bytes);
			}
		} while (used_bytes >= 0 && xvid_dec_stats.type <= 0);

		if (used_bytes < 0) {   /* XVID_ERR_END */
			break;
		}

		/* Updated data - Count only usefull decode time */
		totaldectime += dectime;

		/* Prints some decoding stats */
		if (!display_buffer_bytes) {
			printf("Frame %5d: type = %s, dectime(ms) =%6.1f, length(bytes) =%7d\n",
				filenr, type2str(xvid_dec_stats.type), dectime, used_bytes);
		}

		/* Save output frame if required */
		if (ARG_SAVEDECOUTPUT) {
			sprintf(filename, "%sdec", filepath);

			memcpy(buffer_4_enc, out_buffer, 3 * XDIM*YDIM / 2);
			int encoded_size = enc_main(enc_handle, buffer_4_enc, es_buffer);
			//FILE *enc_fp = fopen("encoded_stream.bin", "ab+");
			if (encoded_size > 0)
				fwrite(es_buffer, 1, encoded_size, enc_fp);

			if (write_image(filename, out_buffer, filenr)) {
				fprintf(stderr,
					"Error writing decoded frame %s\n",
					filename);
			}

			// 新增：YUV横向复制一份并编码输出
			if (FORMAT == USE_YUV && BPP == 1 && XDIM > 0 && YDIM > 0) {
				int new_xdim = XDIM * 2;
				int new_ydim = YDIM;
				int y_size = XDIM * YDIM;
				int uv_size = XDIM * YDIM / 4;
				int new_y_size = new_xdim * new_ydim;
				int new_uv_size = new_xdim * new_ydim / 4;
				unsigned char *new_image = (unsigned char*)malloc(new_y_size + 2 * new_uv_size);

				if (new_image) {
					// 横向复制Y分量
					for (int row = 0; row < YDIM; row++) {
						memcpy(new_image + row * new_xdim, out_buffer + row * XDIM, XDIM);
						memcpy(new_image + row * new_xdim + XDIM, out_buffer + row * XDIM, XDIM);
					}
					// 横向复制U分量
					for (int row = 0; row < YDIM / 2; row++) {
						memcpy(new_image + new_y_size + row * new_xdim / 2,
							out_buffer + y_size + row * XDIM / 2, XDIM / 2);
						memcpy(new_image + new_y_size + row * new_xdim / 2 + XDIM / 2,
							out_buffer + y_size + row * XDIM / 2, XDIM / 2);
					}
					// 横向复制V分量
					for (int row = 0; row < YDIM / 2; row++) {
						memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2,
							out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
						memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2 + XDIM / 2,
							out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
					}

					// 编码新图像并输出码流
					// 伪代码：你需要根据实际编码器接口补充
					// unsigned char *encoded_stream = NULL;
					// int encoded_size = enc_main(new_image, new_xdim, new_ydim, &encoded_stream);
					// FILE *enc_fp = fopen("encoded_stream.bin", "ab+");
					// if (enc_fp && encoded_stream && encoded_size > 0) {
					//     fwrite(encoded_stream, 1, encoded_size, enc_fp);
					//     fclose(enc_fp);
					// }
					// if (encoded_stream) free(encoded_stream);
				//int encoded_size = enc_main(enc_handle, new_image, es_buffer, &key, &state_type,

					encoded_frm_num++;
					free(new_image);
				}
			}
		}

		filenr++;

	} while (1);

	/*****************************************************************************
	 *     Calculate totals and averages for output, print results
	 ****************************************************************************/

	if (filenr > 0) {
		totalsize /= filenr;
		totaldectime /= filenr;
		printf("Avg: dectime(ms) =%7.2f, fps =%7.2f, length(bytes) =%7d\n",
			totaldectime, 1000 / totaldectime, (int)totalsize);
	}
	else {
		printf("Nothing was decoded!\n");
	}

	/*****************************************************************************
	 *      Xvid PART  Stop
	 ****************************************************************************/

release_all:
	if (dec_handle) {
		status = dec_stop();
		if (status)
			fprintf(stderr, "decore RELEASE problem return value %d\n", status);
	}

free_all_memory:
	free(out_buffer);
	free(mp4_buffer);
	free(es_buffer);

	fclose(enc_fp);
	return(0);
}

void what_the_problem()
{
	xvid_gbl_init_t xvid_gbl_init;
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init));
	xvid_gbl_init.version = XVID_VERSION;
	xvid_gbl_init.debug = 0;
	xvid_gbl_init.cpu_flags = 0;
	/* Initialize Xvid core -- Should be done once per __process__ */
	xvid_global(NULL, XVID_GBL_INIT, &xvid_gbl_init, NULL);

	/* Internal structures (handles) for encoding */
	void *enc_handle = NULL;
	int width = 480; int height = 200;
	int result = enc_init(&enc_handle, width, height);
	if (result) {
		fprintf(stderr, "Encore INIT problem, return value %d\n", result);
		return;
	}

	char* infilename = "C:/opensource/ref/xvidcore/build/win32/dec.yuv";
	char* outfilename = "C:/opensource/ref/xvidcore/build/win32/enc.avi";

	int totalsize;

	unsigned char *mp4_buffer = NULL;
	unsigned char *in_buffer = NULL;

	int m4v_size;

	FILE *in_file = stdin;
	FILE *out_file = NULL;

	char filename[256];

	in_file = fopen(infilename, "rb");
	if (in_file == NULL) {
		fprintf(stderr, "Error opening input file %s\n", ARG_INPUTFILE);
		return;
	}
	fseek(in_file, 0 * IMAGE_SIZE(XDIM, YDIM), SEEK_SET);

	/* Jump to the starting frame */
	if (ARG_INPUTTYPE == 0) /* TODO: Other input formats ??? */

	/* now we know the sizes, so allocate memory */

		in_buffer = (unsigned char *)malloc(4 * XDIM*YDIM);

	/* this should really be enough memory ! */
	mp4_buffer = (unsigned char *)malloc(IMAGE_SIZE(XDIM, YDIM) * 2);
	if (!mp4_buffer)
		goto free_all_memory;

	/*****************************************************************************
	 *                            Main loop
	 ****************************************************************************/
	if (ARG_SAVEMPEGSTREAM) {

		if (outfilename) {
			if ((out_file = fopen(outfilename, "w+b")) == NULL) {
				fprintf(stderr, "Error opening output file %s\n", outfilename);
				goto release_all;
			}
		}
	}

	/*****************************************************************************
	 *                       Encoding loop
	 ****************************************************************************/
	totalsize = 0;
	int size_yuv_img = IMAGE_SIZE(width, height);

	do {
		int len_readed = fread(in_buffer, 1, size_yuv_img, in_file);
		if (len_readed != size_yuv_img)
			break;

		m4v_size = enc_main(enc_handle, in_buffer, mp4_buffer);

		if (m4v_size < 0)
			break;

		/* Update encoding time stats */
		totalsize += m4v_size;

		/*****************************************************************************
		 *                       Save stream to file
		 ****************************************************************************/
		if (m4v_size > 0 && ARG_SAVEMPEGSTREAM) {
			/* Save ES stream */
			fwrite(mp4_buffer, 1, m4v_size, out_file);
		}

	} while (1);


release_all:

	if (enc_handle) {
		int xerr = xvid_encore(enc_handle, XVID_ENC_DESTROY, NULL, NULL);
	}

	if (in_file)
		fclose(in_file);
	if (out_file)
		fclose(out_file);

free_all_memory:
	;
};


/*****************************************************************************
 *               Usage function
 ****************************************************************************/

static void usage()
{

	fprintf(stderr, "Usage : xvid_decraw [OPTIONS]\n");
	fprintf(stderr, "Options :\n");
	fprintf(stderr, " -noasm         : don't use assembly optimizations (default=enabled)\n");
	fprintf(stderr, " -debug         : debug level (debug=0)\n");
	fprintf(stderr, " -i string      : input filename (default=stdin)\n");
	fprintf(stderr, " -d             : save decoder output\n");
	fprintf(stderr, " -c csp         : choose colorspace output (rgb16, rgb24, rgb32, yv12, i420)\n");
	fprintf(stderr, " -f format      : choose output file format (tga, pnm, pgm, yuv)\n");
	fprintf(stderr, " -postproc      : postprocessing level (0=off, 1=deblock, 2=deblock+dering)\n");
	fprintf(stderr, " -threads int   : number of threads\n");
	fprintf(stderr, " -m             : save mpeg4 raw stream to individual files\n");
	fprintf(stderr, " -help          : This help message\n");
	fprintf(stderr, " (* means default)\n");

}

/*****************************************************************************
 *               "helper" functions
 ****************************************************************************/

 /* return the current time in milli seconds */
static double
msecond()
{
#ifndef WIN32
	struct timeval  tv;
	gettimeofday(&tv, 0);
	return((double)tv.tv_sec*1.0e3 + (double)tv.tv_usec*1.0e-3);
#else
	clock_t clk;
	clk = clock();
	return(clk * 1000.0 / CLOCKS_PER_SEC);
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

	if (FORMAT == USE_PNM && BPP == 1) {
		ext = "pgm";
	}
	else if (FORMAT == USE_PNM && BPP == 3) {
		ext = "pnm";
	}
	else if (FORMAT == USE_YUV) {
		ext = "yuv";
	}
	else if (FORMAT == USE_TGA) {
		ext = "tga";
	}
	else {
		fprintf(stderr, "Bug: should not reach this path code -- please report to xvid-devel@xvid.org with command line options used");
		exit(-1);
	}

	if (FORMAT == USE_YUV) {
		sprintf(filename, "%s.%s", prefix, ext);

		if (!filenr) {
			FILE *fp = fopen(filename, "wb");
			fclose(fp);
		}
	}
	else
		sprintf(filename, "%s%05d.%s", prefix, filenr, ext);

	if (FORMAT == USE_PNM) {
		ret = write_pnm(filename, image);
	}
	else if (FORMAT == USE_YUV) {
		ret = write_yuv(filename, image);
	}
	else {
		ret = write_tga(filename, image);
	}

	return(ret);
}

static int write_tga(char *filename, unsigned char *image)
{
	FILE * f;
	char hdr[18];

	f = fopen(filename, "wb");
	if (f == NULL) {
		return -1;
	}

	hdr[0] = 0; /* ID length */
	hdr[1] = 0; /* Color map type */
	hdr[2] = (BPP > 1) ? 2 : 3; /* Uncompressed true color (2) or greymap (3) */
	hdr[3] = 0; /* Color map specification (not used) */
	hdr[4] = 0; /* Color map specification (not used) */
	hdr[5] = 0; /* Color map specification (not used) */
	hdr[6] = 0; /* Color map specification (not used) */
	hdr[7] = 0; /* Color map specification (not used) */
	hdr[8] = 0; /* LSB X origin */
	hdr[9] = 0; /* MSB X origin */
	hdr[10] = 0; /* LSB Y origin */
	hdr[11] = 0; /* MSB Y origin */
	hdr[12] = (XDIM >> 0) & 0xff; /* LSB Width */
	hdr[13] = (XDIM >> 8) & 0xff; /* MSB Width */
	if (BPP > 1) {
		hdr[14] = (YDIM >> 0) & 0xff; /* LSB Height */
		hdr[15] = (YDIM >> 8) & 0xff; /* MSB Height */
	}
	else {
		hdr[14] = ((YDIM * 3) >> 1) & 0xff; /* LSB Height */
		hdr[15] = ((YDIM * 3) >> 9) & 0xff; /* MSB Height */
	}
	hdr[16] = BPP * 8;
	hdr[17] = 0x00 | (1 << 5) /* Up to down */ | (0 << 4); /* Image descriptor */

	/* Write header */
	fwrite(hdr, 1, sizeof(hdr), f);

#ifdef ARCH_IS_LITTLE_ENDIAN
	/* write first plane */
	fwrite(image, 1, XDIM*YDIM*BPP, f);
#else
	{
		int i;
		for (i = 0; i < XDIM*YDIM*BPP; i += BPP) {
			if (BPP == 1) {
				fputc(*(image + i), f);
			}
			else if (BPP == 2) {
				fputc(*(image + i + 1), f);
				fputc(*(image + i + 0), f);
			}
			else if (BPP == 3) {
				fputc(*(image + i + 2), f);
				fputc(*(image + i + 1), f);
				fputc(*(image + i + 0), f);
			}
			else if (BPP == 4) {
				fputc(*(image + i + 3), f);
				fputc(*(image + i + 2), f);
				fputc(*(image + i + 1), f);
				fputc(*(image + i + 0), f);
			}
		}
	}
#endif

	/* Write Y and V planes for YUV formats */
	if (BPP == 1) {
		int i;

		/* Write the two chrominance planes */
		for (i = 0; i < YDIM / 2; i++) {
			fwrite(image + XDIM * YDIM + i * XDIM / 2, 1, XDIM / 2, f);
			fwrite(image + 5 * XDIM*YDIM / 4 + i * XDIM / 2, 1, XDIM / 2, f);
		}
		}


	/* Close the file */
	fclose(f);

	return(0);
	}

static int write_pnm(char *filename, unsigned char *image)
{
	FILE * f;

	f = fopen(filename, "wb");
	if (f == NULL) {
		return -1;
	}

	if (BPP == 1) {
		int i;
		fprintf(f, "P5\n%i %i\n255\n", XDIM, YDIM * 3 / 2);

		fwrite(image, 1, XDIM*YDIM, f);

		for (i = 0; i < YDIM / 2; i++) {
			fwrite(image + XDIM * YDIM + i * XDIM / 2, 1, XDIM / 2, f);
			fwrite(image + 5 * XDIM*YDIM / 4 + i * XDIM / 2, 1, XDIM / 2, f);
		}
	}
	else if (BPP == 3) {
		int i;
		fprintf(f, "P6\n#xvid\n%i %i\n255\n", XDIM, YDIM);
		for (i = 0; i < XDIM*YDIM * 3; i += 3) {
#ifdef ARCH_IS_LITTLE_ENDIAN
			fputc(image[i + 2], f);
			fputc(image[i + 1], f);
			fputc(image[i + 0], f);
#else
			fputc(image[i + 0], f);
			fputc(image[i + 1], f);
			fputc(image[i + 2], f);
#endif
		}
	}

	fclose(f);

	return 0;
		}

static int write_yuv(char *filename, unsigned char *image)
{
	FILE * f;

	f = fopen(filename, "ab+");
	if (f == NULL) {
		return -1;
	}

	fwrite(image, 1, 3 * XDIM*YDIM / 2, f);

	fclose(f);

	return 0;
}

/*****************************************************************************
 * Routines for decoding: init decoder, use, and stop decoder
 ****************************************************************************/

 /* init decoder before first run */
static int
dec_init(int use_assembler, int debug_level)
{
	int ret;

	xvid_gbl_init_t   xvid_gbl_init;
	xvid_dec_create_t xvid_dec_create;
	xvid_gbl_info_t   xvid_gbl_info;

	/* Reset the structure with zeros */
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init_t));
	memset(&xvid_dec_create, 0, sizeof(xvid_dec_create_t));
	memset(&xvid_gbl_info, 0, sizeof(xvid_gbl_info));

	/*------------------------------------------------------------------------
	 * Xvid core initialization
	 *----------------------------------------------------------------------*/

	xvid_gbl_info.version = XVID_VERSION;
	xvid_global(NULL, XVID_GBL_INFO, &xvid_gbl_info, NULL);

	if (xvid_gbl_info.build != NULL) {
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
	if (!ARG_THREADS) ARG_THREADS = xvid_gbl_info.num_threads;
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
	xvid_dec_create.version = XVID_VERSION;

	/*
	 * Image dimensions -- set to 0, xvidcore will resize when ever it is
	 * needed
	 */
	xvid_dec_create.width = 0;
	xvid_dec_create.height = 0;

	xvid_dec_create.num_threads = ARG_THREADS;

	ret = xvid_decore(NULL, XVID_DEC_CREATE, &xvid_dec_create, NULL);

	dec_handle = xvid_dec_create.handle;

	return(ret);
}

/* decode one frame  */
static int
dec_main(unsigned char *istream,
	unsigned char *ostream,
	int istream_size,
	xvid_dec_stats_t *xvid_dec_stats)
{

	int ret;

	xvid_dec_frame_t xvid_dec_frame;

	/* Reset all structures */
	memset(&xvid_dec_frame, 0, sizeof(xvid_dec_frame_t));
	memset(xvid_dec_stats, 0, sizeof(xvid_dec_stats_t));

	/* Set version */
	xvid_dec_frame.version = XVID_VERSION;
	xvid_dec_stats->version = XVID_VERSION;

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

	ret = xvid_decore(dec_handle, XVID_DEC_DECODE, &xvid_dec_frame, xvid_dec_stats);

	return(ret);
}

/* close decoder to release resources */
static int
dec_stop()
{
	int ret;

	ret = xvid_decore(dec_handle, XVID_DEC_DESTROY, NULL, NULL);

	return(ret);
}


void
sort_zones(zone_t * zones, int zone_num, int * sel)
{
	int i, j;
	zone_t tmp;
	for (i = 0; i < zone_num; i++) {
		int cur = i;
		int min_f = zones[i].frame;
		for (j = i + 1; j < zone_num; j++) {
			if (zones[j].frame < min_f) {
				min_f = zones[j].frame;
				cur = j;
			}
		}
		if (cur != i) {
			tmp = zones[i];
			zones[i] = zones[cur];
			zones[cur] = tmp;
			if (i == *sel) *sel = cur;
			else if (cur == *sel) *sel = i;
		}
	}
}

/* constant-quant zones for fixed quant encoding */
static void
prepare_cquant_zones() {

	int i = 0;
	if (NUM_ZONES == 0 || ZONES[0].frame != 0) {
		/* first zone does not start at frame 0 or doesn't exist */

		if (NUM_ZONES >= MAX_ZONES) NUM_ZONES--; /* we sacrifice last zone */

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
		if (ZONES[i].mode == XVID_ZONE_WEIGHT) {
			ZONES[i].mode = XVID_ZONE_QUANT;
			ZONES[i].modifier = (int)((100 * ARG_CQ) / ZONES[i].modifier);
		}
}


#define FRAMERATE_INCR 1001

/* Gobal encoder init, once per process */
void
enc_gbl(int use_assembler)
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
	if (use_assembler) {

#ifdef ARCH_IS_IA64
		xvid_gbl_init.cpu_flags = XVID_CPU_FORCE | XVID_CPU_ASM;
#else
		xvid_gbl_init.cpu_flags = 0;
#endif
	}
	else {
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
	//xvid_plugin_cbr_t cbr;
	xvid_plugin_single_t single;
	xvid_plugin_2pass1_t rc2pass1;
	xvid_plugin_2pass2_t rc2pass2;
	xvid_plugin_ssim_t ssim;
	xvid_plugin_lumimasking_t masking;
	//xvid_plugin_fixed_t rcfixed;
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

	if (ARG_SINGLE) {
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

	if (ARG_PASS2) {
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
	xvid_enc_create.zones = (xvid_enc_zone_t*)malloc(sizeof(xvid_enc_zone_t) * NUM_ZONES);
	xvid_enc_create.num_zones = NUM_ZONES;
	for (i = 0; i < xvid_enc_create.num_zones; i++) {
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
	if (ARG_MAXKEYINTERVAL > 0) {
		xvid_enc_create.max_key_interval = ARG_MAXKEYINTERVAL;
	}
	else {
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
	unsigned char *bitstream)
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
	if (image) {
		xvid_enc_frame.input.plane[0] = image;
		xvid_enc_frame.input.csp = ARG_COLORSPACE;
		xvid_enc_frame.input.stride[0] = XDIM;
	}
	else {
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



static void apply_zone_modifiers(xvid_enc_frame_t * frame, int framenum)
{
	int i;

	for (i = 0; i < NUM_ZONES && ZONES[i].frame <= framenum; i++);

	if (--i < 0) return; /* there are no zones, or we're before the first zone */

	if (framenum == ZONES[i].frame)
		frame->type = ZONES[i].type;

	if (ZONES[i].greyscale) {
		frame->vop_flags |= XVID_VOP_GREYSCALE;
	}

	if (ZONES[i].chroma_opt) {
		frame->vop_flags |= XVID_VOP_CHROMAOPT;
	}

	if (ZONES[i].cartoon_mode) {
		frame->vop_flags |= XVID_VOP_CARTOON;
		frame->motion |= XVID_ME_DETECT_STATIC_MOTION;
	}

	if (ARG_MAXBFRAMES) {
		frame->bframe_threshold = ZONES[i].bvop_threshold;
	}
}

