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
static int ARG_THREADS = 0;

static char filepath[256] = "./";
static void *dec_handle = NULL;

#define BUFFER_SIZE (2 * 1024 * 1024)

static const int display_buffer_bytes = 0;

#define MIN_USEFUL_BYTES 1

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

/* Encoder related functions */
static void enc_gbl(int use_assembler);
static int  enc_init(void **enc_handle, char *stats_pass1, int start_num);
static int  enc_info();
static int  enc_stop(void *enc_handle);
static int  enc_main(void *enc_handle,
					 unsigned char *image,
			 		 unsigned char *bitstream,
					 int *key,
					 int *stats_type,
					 int *stats_quant,
					 int *stats_length,
					 int stats[3],
					 int framenum);
static void encode_sequence(enc_sequence_data_t *h);



const char *type2str(int type)
{
	if (type == XVID_TYPE_IVOP)
		return "I";
	if (type == XVID_TYPE_PVOP)
		return "P";
	if (type == XVID_TYPE_BVOP)
		return "B";
	return "S";
}

/*****************************************************************************
 *        Main program
 ****************************************************************************/

int main(int argc, char *argv[])
{
	unsigned char *mp4_buffer = NULL;
	unsigned char *mp4_ptr = NULL;
	unsigned char *out_buffer = NULL;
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

	printf("xvid_decraw - raw mpeg4 bitstream decoder ");
	printf("written by Christoph Lampert\n\n");

	/*****************************************************************************
	 * Command line parsing
	 ****************************************************************************/

	for (i = 1; i < argc; i++)
	{

		if (strcmp("-noasm", argv[i]) == 0)
		{
			use_assembler = 0;
		}
		else if (strcmp("-debug", argv[i]) == 0 && i < argc - 1)
		{
			i++;
			if (sscanf(argv[i], "0x%x", &debug_level) != 1)
			{
				debug_level = atoi(argv[i]);
			}
		}
		else if (strcmp("-d", argv[i]) == 0)
		{
			ARG_SAVEDECOUTPUT = 1;
		}
		else if (strcmp("-i", argv[i]) == 0 && i < argc - 1)
		{
			i++;
			ARG_INPUTFILE = argv[i];
		}
		else if (strcmp("-m", argv[i]) == 0)
		{
			ARG_SAVEMPEGSTREAM = 1;
		}
		else if (strcmp("-c", argv[i]) == 0 && i < argc - 1)
		{
			i++;
			if (strcmp(argv[i], "rgb16") == 0)
			{
				CSP = XVID_CSP_RGB555;
				BPP = 2;
			}
			else if (strcmp(argv[i], "rgb24") == 0)
			{
				CSP = XVID_CSP_BGR;
				BPP = 3;
			}
			else if (strcmp(argv[i], "rgb32") == 0)
			{
				CSP = XVID_CSP_BGRA;
				BPP = 4;
			}
			else if (strcmp(argv[i], "yv12") == 0)
			{
				CSP = XVID_CSP_YV12;
				BPP = 1;
			}
			else
			{
				CSP = XVID_CSP_I420;
				BPP = 1;
			}
		}
		else if (strcmp("-postproc", argv[i]) == 0 && i < argc - 1)
		{
			i++;
			POSTPROC = atoi(argv[i]);
			if (POSTPROC < 0)
				POSTPROC = 0;
			if (POSTPROC > 2)
				POSTPROC = 2;
		}
		else if (strcmp("-f", argv[i]) == 0 && i < argc - 1)
		{
			i++;
			if (strcmp(argv[i], "tga") == 0)
			{
				FORMAT = USE_TGA;
			}
			else if (strcmp(argv[i], "yuv") == 0)
			{
				FORMAT = USE_YUV;
			}
			else
			{
				FORMAT = USE_PNM;
			}
		}
		else if (strcmp("-threads", argv[i]) == 0 && i < argc - 1)
		{
			i++;
			ARG_THREADS = atoi(argv[i]);
		}
		else if (strcmp("-help", argv[i]) == 0)
		{
			usage();
			return (0);
		}
		else
		{
			usage();
			exit(-1);
		}
	}

#if defined(_MSC_VER)
	if (ARG_INPUTFILE == NULL)
	{
		fprintf(stderr, "Warning: MSVC build does not read EOF correctly from stdin. Use the -i switch.\n\n");
	}
#endif

	/*****************************************************************************
	 * Values checking
	 ****************************************************************************/

	if (ARG_INPUTFILE == NULL || strcmp(ARG_INPUTFILE, "stdin") == 0)
	{
		in_file = stdin;
	}
	else
	{

		in_file = fopen(ARG_INPUTFILE, "rb");
		if (in_file == NULL)
		{
			fprintf(stderr, "Error opening input file %s\n", ARG_INPUTFILE);
			return (-1);
		}
	}

	/* PNM/PGM format can't handle 16/32 bit data */
	if (BPP != 1 && BPP != 3 && FORMAT == USE_PNM)
	{
		FORMAT = USE_TGA;
	}
	if (BPP != 1 && FORMAT == USE_YUV)
	{
		FORMAT = USE_TGA;
	}

	/*****************************************************************************
	 *        Memory allocation
	 ****************************************************************************/

	/* Memory for encoded mp4 stream */
	mp4_buffer = (unsigned char *)malloc(BUFFER_SIZE);
	mp4_ptr = mp4_buffer;

	/*****************************************************************************
	 *        Xvid PART  Start
	 ****************************************************************************/

	status = dec_init(use_assembler, debug_level);
	if (status)
	{
		fprintf(stderr, "Decore INIT problem, return value %d\n", status);
	}

    enc_gbl(use_assembler);
	/*****************************************************************************
	 *	                         Main loop
	 ****************************************************************************/

	/* Fill the buffer */
	useful_bytes = (int)fread(mp4_buffer, 1, BUFFER_SIZE, in_file);

	totaldectime = 0;
	totalsize = 0;
	filenr = 0;
	mp4_ptr = mp4_buffer;
	chunk = 0;

	do
	{
		int used_bytes = 0;
		double dectime;

		/*
		 * If the buffer is half empty or there are no more bytes in it
		 * then fill it.
		 */
		if (mp4_ptr > mp4_buffer + BUFFER_SIZE / 2)
		{
			int already_in_buffer = (int)(mp4_buffer + BUFFER_SIZE - mp4_ptr);

			/* Move data if needed */
			if (already_in_buffer > 0)
				memcpy(mp4_buffer, mp4_ptr, already_in_buffer);

			/* Update mp4_ptr */
			mp4_ptr = mp4_buffer;

			/* read new data */
			if (!feof(in_file))
			{
				useful_bytes += (int)fread(mp4_buffer + already_in_buffer,
										   1, BUFFER_SIZE - already_in_buffer,
										   in_file);
			}
		}

		/* This loop is needed to handle VOL/NVOP reading */
		do
		{

			/* Decode frame */
			dectime = msecond();
			used_bytes = dec_main(mp4_ptr, out_buffer, useful_bytes, &xvid_dec_stats);
			dectime = msecond() - dectime;

			/* Resize image buffer if needed */
			if (xvid_dec_stats.type == XVID_TYPE_VOL)
			{

				/* Check if old buffer is smaller */
				if (XDIM * YDIM < xvid_dec_stats.data.vol.width * xvid_dec_stats.data.vol.height)
				{

					/* Copy new witdh and new height from the vol structure */
					XDIM = xvid_dec_stats.data.vol.width;
					YDIM = xvid_dec_stats.data.vol.height;

					/* Free old output buffer*/
					if (out_buffer)
						free(out_buffer);

					/* Allocate the new buffer */
					out_buffer = (unsigned char *)malloc(XDIM * YDIM * 4);

					fprintf(stderr, "Resized frame buffer to %dx%d\n", XDIM, YDIM);
				}

				/* Save individual mpeg4 stream if required */
				if (ARG_SAVEMPEGSTREAM)
				{
					FILE *filehandle = NULL;

					sprintf(filename, "%svolhdr.m4v", filepath);
					filehandle = fopen(filename, "wb");
					if (!filehandle)
					{
						fprintf(stderr,
								"Error writing vol header mpeg4 stream to file %s\n",
								filename);
					}
					else
					{
						fwrite(mp4_ptr, 1, used_bytes, filehandle);
						fclose(filehandle);
					}
				}
			}

			/* Update buffer pointers */
			if (used_bytes > 0)
			{
				mp4_ptr += used_bytes;
				useful_bytes -= used_bytes;

				/* Total size */
				totalsize += used_bytes;
			}

			if (display_buffer_bytes)
			{
				printf("Data chunk %d: %d bytes consumed, %d bytes in buffer\n", chunk++, used_bytes, useful_bytes);
			}
		} while (xvid_dec_stats.type <= 0 && useful_bytes > MIN_USEFUL_BYTES);

		/* Check if there is a negative number of useful bytes left in buffer
		 * This means we went too far */
		if (useful_bytes < 0)
			break;

		/* Updated data - Count only usefull decode time */
		totaldectime += dectime;

		if (!display_buffer_bytes)
		{
			printf("Frame %5d: type = %s, dectime(ms) =%6.1f, length(bytes) =%7d\n",
				   filenr, type2str(xvid_dec_stats.type), dectime, used_bytes);
		}

		/* Save individual mpeg4 stream if required */
		if (ARG_SAVEMPEGSTREAM)
		{
			FILE *filehandle = NULL;

			sprintf(filename, "%sframe%05d.m4v", filepath, filenr);
			filehandle = fopen(filename, "wb");
			if (!filehandle)
			{
				fprintf(stderr,
						"Error writing single mpeg4 stream to file %s\n",
						filename);
			}
			else
			{
				fwrite(mp4_ptr - used_bytes, 1, used_bytes, filehandle);
				fclose(filehandle);
			}
		}

		/* Save output frame if required */
		if (ARG_SAVEDECOUTPUT)
		{
			sprintf(filename, "%sdec", filepath);

			if (write_image(filename, out_buffer, filenr))
			{
				fprintf(stderr,
						"Error writing decoded frame %s\n",
						filename);
			}

			// 新增：YUV横向复制一份并编码输出
			if (FORMAT == USE_YUV && BPP == 1 && XDIM > 0 && YDIM > 0)
			{
				int new_xdim = XDIM * 2;
				int new_ydim = YDIM;
				int y_size = XDIM * YDIM;
				int uv_size = XDIM * YDIM / 4;
				int new_y_size = new_xdim * new_ydim;
				int new_uv_size = new_xdim * new_ydim / 4;
				unsigned char *new_image = (unsigned char *)malloc(new_y_size + 2 * new_uv_size);

				if (new_image)
				{
					// 横向复制Y分量
					for (int row = 0; row < YDIM; row++)
					{
						memcpy(new_image + row * new_xdim, out_buffer + row * XDIM, XDIM);
						memcpy(new_image + row * new_xdim + XDIM, out_buffer + row * XDIM, XDIM);
					}
					// 横向复制U分量
					for (int row = 0; row < YDIM / 2; row++)
					{
						memcpy(new_image + new_y_size + row * new_xdim / 2,
							   out_buffer + y_size + row * XDIM / 2, XDIM / 2);
						memcpy(new_image + new_y_size + row * new_xdim / 2 + XDIM / 2,
							   out_buffer + y_size + row * XDIM / 2, XDIM / 2);
					}
					// 横向复制V分量
					for (int row = 0; row < YDIM / 2; row++)
					{
						memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2,
							   out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
						memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2 + XDIM / 2,
							   out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
					}

					// 编码新图像并输出码流，参考xvid_encraw.c
					void *enc_handle = NULL;
					xvid_enc_create_t enc_create;
					xvid_enc_frame_t enc_frame;
					xvid_enc_stats_t enc_stats;
					unsigned char *encoded_stream = NULL;
					int encoded_size = 0;

					memset(&enc_create, 0, sizeof(enc_create));
					enc_create.version = XVID_VERSION;
					enc_create.width = new_xdim;
					enc_create.height = new_ydim;
					enc_create.profile = 0xf5; // Unrestricted
					enc_create.plugins = NULL;
					enc_create.num_plugins = 0;
					enc_create.num_threads = 1;
					enc_create.num_slices = 1;
					enc_create.fincr = 1;
					enc_create.fbase = 25;
					enc_create.max_key_interval = 250;
					enc_create.min_quant[0] = 2;
					enc_create.max_quant[0] = 31;
					enc_create.min_quant[1] = 2;
					enc_create.max_quant[1] = 31;
					enc_create.min_quant[2] = 2;
					enc_create.max_quant[2] = 31;
					enc_create.global = 0;

					if (xvid_encore(NULL, XVID_ENC_CREATE, &enc_create, NULL) == 0)
					{
						enc_handle = enc_create.handle;

						memset(&enc_frame, 0, sizeof(enc_frame));
						enc_frame.version = XVID_VERSION;
						enc_frame.input.plane[0] = new_image;
						enc_frame.input.plane[1] = new_image + new_y_size;
						enc_frame.input.plane[2] = new_image + new_y_size + new_uv_size;
						enc_frame.input.stride[0] = new_xdim;
						int new_xdim = XDIM * 2;
						int new_ydim = YDIM;
						int y_size = XDIM * YDIM;
						int uv_size = XDIM * YDIM / 4;
						int new_y_size = new_xdim * new_ydim;
						int new_uv_size = new_xdim * new_ydim / 4;
						unsigned char *new_image = (unsigned char *)malloc(new_y_size + 2 * new_uv_size);

						if (new_image)
						{
							// 横向复制Y分量
							for (int row = 0; row < YDIM; row++)
							{
								memcpy(new_image + row * new_xdim, out_buffer + row * XDIM, XDIM);
								memcpy(new_image + row * new_xdim + XDIM, out_buffer + row * XDIM, XDIM);
							}
							// 横向复制U分量
							for (int row = 0; row < YDIM / 2; row++)
							{
								memcpy(new_image + new_y_size + row * new_xdim / 2,
									   out_buffer + y_size + row * XDIM / 2, XDIM / 2);
								memcpy(new_image + new_y_size + row * new_xdim / 2 + XDIM / 2,
									   out_buffer + y_size + row * XDIM / 2, XDIM / 2);
							}
							// 横向复制V分量
							for (int row = 0; row < YDIM / 2; row++)
							{
								memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2,
									   out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
								memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2 + XDIM / 2,
									   out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
							}

							// 编码新图像并输出码流，参考主循环重构
							void *enc_handle = NULL;
							xvid_enc_create_t enc_create;
							xvid_enc_frame_t enc_frame;
							xvid_enc_stats_t enc_stats;
							unsigned char *encoded_stream = NULL;
							int encoded_size = 0;

							memset(&enc_create, 0, sizeof(enc_create));
							enc_create.version = XVID_VERSION;
							enc_create.width = new_xdim;
							enc_create.height = new_ydim;
							enc_create.profile = 0xf5; // Unrestricted
							enc_create.plugins = NULL;
							enc_create.num_plugins = 0;
							enc_create.num_threads = 1;
							enc_create.num_slices = 1;
							enc_create.fincr = 1;
							enc_create.fbase = 25;
							enc_create.max_key_interval = 250;
							enc_create.min_quant[0] = 2;
							enc_create.max_quant[0] = 31;
							enc_create.min_quant[1] = 2;
							enc_create.max_quant[1] = 31;
							enc_create.min_quant[2] = 2;
							enc_create.max_quant[2] = 31;
							enc_create.global = 0;

							// 全局编码器句柄和分辨率
							static void *global_enc_handle = NULL;
							static int global_enc_xdim = 0;
							static int global_enc_ydim = 0;

							// 全局编码器初始化函数
							static void global_encoder_init(int xdim, int ydim)
							{
								if (global_enc_handle == NULL || global_enc_xdim != xdim || global_enc_ydim != ydim)
								{
									xvid_enc_create_t enc_create;
									if (global_enc_handle)
									{
										xvid_encore(global_enc_handle, XVID_ENC_DESTROY, NULL, NULL);
										global_enc_handle = NULL;
									}
									memset(&enc_create, 0, sizeof(enc_create));
									enc_create.version = XVID_VERSION;
									enc_create.width = xdim;
									enc_create.height = ydim;
									enc_create.profile = 0xf5; // Unrestricted
									enc_create.plugins = NULL;
									enc_create.num_plugins = 0;
									enc_create.num_threads = 1;
									enc_create.num_slices = 1;
									enc_create.fincr = 1;
									enc_create.fbase = 25;
									enc_create.max_key_interval = 250;
									enc_create.min_quant[0] = 2;
									enc_create.max_quant[0] = 31;
									enc_create.min_quant[1] = 2;
									enc_create.max_quant[1] = 31;
									enc_create.min_quant[2] = 2;
									enc_create.max_quant[2] = 31;
									enc_create.global = 0;

									if (xvid_encore(NULL, XVID_ENC_CREATE, &enc_create, NULL) == 0)
									{
										global_enc_handle = enc_create.handle;
										global_enc_xdim = xdim;
										global_enc_ydim = ydim;
									}
								}
							}
							enc_handle = enc_create.handle;

							memset(&enc_frame, 0, sizeof(enc_frame));
							enc_frame.version = XVID_VERSION;
							enc_frame.input.plane[0] = new_image;
							enc_frame.input.plane[1] = new_image + new_y_size;
							enc_frame.input.plane[2] = new_image + new_y_size + new_uv_size;
							enc_frame.input.stride[0] = new_xdim;
							enc_frame.input.stride[1] = new_xdim / 2;
							enc_frame.input.stride[2] = new_xdim / 2;
							enc_frame.input.csp = XVID_CSP_I420;
							enc_frame.type = XVID_TYPE_AUTO;
							enc_frame.quant = 0;
							enc_frame.bitstream = NULL;
							enc_frame.length = -1;

							encoded_stream = (unsigned char *)malloc(new_xdim * new_ydim * 2);
							if (encoded_stream)
							{
								enc_frame.bitstream = encoded_stream;
								enc_frame.length = new_xdim * new_ydim * 2;
								memset(&enc_stats, 0, sizeof(enc_stats));
								enc_stats.version = XVID_VERSION;
								encoded_size = xvid_encore(enc_handle, XVID_ENC_ENCODE, &enc_frame, &enc_stats);

								FILE *enc_fp = fopen("encoded_stream.bin", "ab+");
								if (enc_fp && encoded_size > 0)
								{
									fwrite(encoded_stream, 1, encoded_size, enc_fp);
									fclose(enc_fp);
								}
								free(encoded_stream);
							}
							xvid_encore(enc_handle, XVID_ENC_DESTROY, NULL, NULL);
						}

						free(new_image);
					}
					memcpy(new_image + row * new_xdim + XDIM, out_buffer + row * XDIM, XDIM);
				}
				// 横向复制U分量
				for (int row = 0; row < YDIM / 2; row++)
				{
					memcpy(new_image + new_y_size + row * new_xdim / 2,
						   out_buffer + y_size + row * XDIM / 2, XDIM / 2);
					memcpy(new_image + new_y_size + row * new_xdim / 2 + XDIM / 2,
						   out_buffer + y_size + row * XDIM / 2, XDIM / 2);
				}
				// 横向复制V分量
				for (int row = 0; row < YDIM / 2; row++)
				{
					memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2,
						   out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
					memcpy(new_image + new_y_size + new_uv_size + row * new_xdim / 2 + XDIM / 2,
						   out_buffer + y_size + uv_size + row * XDIM / 2, XDIM / 2);
				}

				// 编码新图像并输出码流
				xvid_enc_create_t enc_create;
				xvid_enc_frame_t enc_frame;
				xvid_enc_stats_t enc_stats;
				void *enc_handle = NULL;
				unsigned char *encoded_stream = NULL;
				int encoded_size = 0;

				memset(&enc_create, 0, sizeof(enc_create));
				enc_create.width = new_xdim;
				enc_create.height = new_ydim;
				enc_create.profile = XVID_PROFILE_AS_L4;
				enc_create.zones = NULL;
				enc_create.num_zones = 0;
				enc_create.fbase = 25;
				enc_create.fincr = 1;
				enc_create.max_key_interval = 250;
				//	enc_create.bitrate = 1000000;
				enc_create.min_quant[0] = 2;
				enc_create.max_quant[0] = 31;
				enc_create.min_quant[1] = 2;
				enc_create.max_quant[1] = 31;
				enc_create.min_quant[2] = 2;
				enc_create.max_quant[2] = 31;
				enc_create.global = 0;
				enc_create.plugins = NULL;
				enc_create.num_plugins = 0;
				enc_create.handle = NULL;
				//	enc_create.csp = XVID_CSP_I420;

				if (xvid_encore(NULL, XVID_ENC_CREATE, &enc_create, NULL) == 0)
				{
					enc_handle = enc_create.handle;

					memset(&enc_frame, 0, sizeof(enc_frame));
					enc_frame.input.plane[0] = new_image;
					enc_frame.input.plane[1] = new_image + new_y_size;
					enc_frame.input.plane[2] = new_image + new_y_size + new_uv_size;
					enc_frame.input.stride[0] = new_xdim;
					enc_frame.input.stride[1] = new_xdim / 2;
					enc_frame.input.stride[2] = new_xdim / 2;
					enc_frame.input.csp = XVID_CSP_I420;
					enc_frame.type = XVID_TYPE_AUTO;
					enc_frame.quant = 0;
					enc_frame.motion = NULL;
					//	enc_frame.general = 0;

					encoded_stream = (unsigned char *)malloc(new_xdim * new_ydim * 2);
					if (encoded_stream)
					{
						enc_frame.bitstream = encoded_stream;
						enc_frame.length = new_xdim * new_ydim * 2;
						encoded_size = xvid_encore(enc_handle, XVID_ENC_ENCODE, &enc_frame, &enc_stats);

						FILE *enc_fp = fopen("encoded_stream.bin", "ab+");
						if (enc_fp && encoded_size > 0)
						{
							fwrite(encoded_stream, 1, encoded_size, enc_fp);
							fclose(enc_fp);
						}
						free(encoded_stream);
					}
					xvid_encore(enc_handle, XVID_ENC_DESTROY, NULL, NULL);
				}

				free(new_image);
			}
		}
	}

	filenr++;
}
while (1)
	;

/*****************************************************************************
 *     Calculate totals and averages for output, print results
 ****************************************************************************/

if (filenr > 0)
{
	totalsize /= filenr;
	totaldectime /= filenr;
	printf("Avg: dectime(ms) =%7.2f, fps =%7.2f, length(bytes) =%7d\n",
		   totaldectime, 1000 / totaldectime, (int)totalsize);
}
else
{
	printf("Nothing was decoded!\n");
}

/*****************************************************************************
 *      Xvid PART  Stop
 ****************************************************************************/

release_all : if (dec_handle)
{
	status = dec_stop();
	if (status)
		fprintf(stderr, "decore RELEASE problem return value %d\n", status);
}

free_all_memory : free(out_buffer);
free(mp4_buffer);

return (0);
}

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

static int write_tga(char *filename, unsigned char *image)
{
	FILE *f;
	char hdr[18];

	f = fopen(filename, "wb");
	if (f == NULL)
	{
		return -1;
	}

	hdr[0] = 0;					  /* ID length */
	hdr[1] = 0;					  /* Color map type */
	hdr[2] = (BPP > 1) ? 2 : 3;	  /* Uncompressed true color (2) or greymap (3) */
	hdr[3] = 0;					  /* Color map specification (not used) */
	hdr[4] = 0;					  /* Color map specification (not used) */
	hdr[5] = 0;					  /* Color map specification (not used) */
	hdr[6] = 0;					  /* Color map specification (not used) */
	hdr[7] = 0;					  /* Color map specification (not used) */
	hdr[8] = 0;					  /* LSB X origin */
	hdr[9] = 0;					  /* MSB X origin */
	hdr[10] = 0;				  /* LSB Y origin */
	hdr[11] = 0;				  /* MSB Y origin */
	hdr[12] = (XDIM >> 0) & 0xff; /* LSB Width */
	hdr[13] = (XDIM >> 8) & 0xff; /* MSB Width */
	if (BPP > 1)
	{
		hdr[14] = (YDIM >> 0) & 0xff; /* LSB Height */
		hdr[15] = (YDIM >> 8) & 0xff; /* MSB Height */
	}
	else
	{
		hdr[14] = ((YDIM * 3) >> 1) & 0xff; /* LSB Height */
		hdr[15] = ((YDIM * 3) >> 9) & 0xff; /* MSB Height */
	}
	hdr[16] = BPP * 8;
	hdr[17] = 0x00 | (1 << 5) /* Up to down */ | (0 << 4); /* Image descriptor */

	/* Write header */
	fwrite(hdr, 1, sizeof(hdr), f);

#ifdef ARCH_IS_LITTLE_ENDIAN
	/* write first plane */
	fwrite(image, 1, XDIM * YDIM * BPP, f);
#else
	{
		int i;
		for (i = 0; i < XDIM * YDIM * BPP; i += BPP)
		{
			if (BPP == 1)
			{
				fputc(*(image + i), f);
			}
			else if (BPP == 2)
			{
				fputc(*(image + i + 1), f);
				fputc(*(image + i + 0), f);
			}
			else if (BPP == 3)
			{
				fputc(*(image + i + 2), f);
				fputc(*(image + i + 1), f);
				fputc(*(image + i + 0), f);
			}
			else if (BPP == 4)
			{
				fputc(*(image + i + 3), f);
				fputc(*(image + i + 2), f);
				fputc(*(image + i + 1), f);
				fputc(*(image + i + 0), f);
			}
		}
	}
#endif

	/* Write Y and V planes for YUV formats */
	if (BPP == 1)
	{
		int i;

		/* Write the two chrominance planes */
		for (i = 0; i < YDIM / 2; i++)
		{
			fwrite(image + XDIM * YDIM + i * XDIM / 2, 1, XDIM / 2, f);
			fwrite(image + 5 * XDIM * YDIM / 4 + i * XDIM / 2, 1, XDIM / 2, f);
		}
	}

	/* Close the file */
	fclose(f);

	return (0);
}

static int write_pnm(char *filename, unsigned char *image)
{
	FILE *f;

	f = fopen(filename, "wb");
	if (f == NULL)
	{
		return -1;
	}

	if (BPP == 1)
	{
		int i;
		fprintf(f, "P5\n%i %i\n255\n", XDIM, YDIM * 3 / 2);

		fwrite(image, 1, XDIM * YDIM, f);

		for (i = 0; i < YDIM / 2; i++)
		{
			fwrite(image + XDIM * YDIM + i * XDIM / 2, 1, XDIM / 2, f);
			fwrite(image + 5 * XDIM * YDIM / 4 + i * XDIM / 2, 1, XDIM / 2, f);
		}
	}
	else if (BPP == 3)
	{
		int i;
		fprintf(f, "P6\n#xvid\n%i %i\n255\n", XDIM, YDIM);
		for (i = 0; i < XDIM * YDIM * 3; i += 3)
		{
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
	FILE *f;

	f = fopen(filename, "ab+");
	if (f == NULL)
	{
		return -1;
	}

	fwrite(image, 1, 3 * XDIM * YDIM / 2, f);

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

	xvid_gbl_init_t xvid_gbl_init;
	xvid_dec_create_t xvid_dec_create;
	xvid_gbl_info_t xvid_gbl_info;

	/* Reset the structure with zeros */
	memset(&xvid_gbl_init, 0, sizeof(xvid_gbl_init_t));
	memset(&xvid_dec_create, 0, sizeof(xvid_dec_create_t));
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

	return (ret);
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

	return (ret);
}

/* close decoder to release resources */
static int
dec_stop()
{
	int ret;

	ret = xvid_decore(dec_handle, XVID_DEC_DESTROY, NULL, NULL);

	return (ret);
}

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
	} else {
		xvid_gbl_init.cpu_flags = XVID_CPU_FORCE;
	}

	/* Initialize Xvid core -- Should be done once per __process__ */
	xvid_global(NULL, XVID_GBL_INIT, &xvid_gbl_init, NULL);
    ARG_CPU_FLAGS = xvid_gbl_init.cpu_flags;
	enc_info();
}

/* Initialize encoder for first use, pass all needed parameters to the codec */
static int
enc_init(void **enc_handle, char *stats_pass1, int start_num)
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
	xvid_enc_create.width = XDIM;
	xvid_enc_create.height = YDIM;
	xvid_enc_create.profile = 0xf5; /* Unrestricted */

	/* init plugins  */
//    xvid_enc_create.zones = ZONES;
//    xvid_enc_create.num_zones = NUM_ZONES;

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
		rc2pass2.vbv_size     =  ARG_VBVSIZE;
		rc2pass2.vbv_initial  =  (ARG_VBVSIZE*3)/4;
		rc2pass2.vbv_maxrate  =  ARG_VBVMAXRATE;
		rc2pass2.vbv_peakrate =  ARG_VBVPEAKRATE;


		plugins[xvid_enc_create.num_plugins].func = xvid_plugin_2pass2;
		plugins[xvid_enc_create.num_plugins].param = &rc2pass2;
		xvid_enc_create.num_plugins++;
	}

	if (stats_pass1) {
		memset(&rc2pass1, 0, sizeof(xvid_plugin_2pass1_t));
		rc2pass1.version = XVID_VERSION;
		rc2pass1.filename = stats_pass1;
		if (ARG_FULL1PASS)
			prepare_full1pass_zones();
		plugins[xvid_enc_create.num_plugins].func = xvid_plugin_2pass1;
		plugins[xvid_enc_create.num_plugins].param = &rc2pass1;
		xvid_enc_create.num_plugins++;
	}

	/* Zones stuff */
	xvid_enc_create.zones = (xvid_enc_zone_t*)malloc(sizeof(xvid_enc_zone_t) * NUM_ZONES);
	xvid_enc_create.num_zones = NUM_ZONES;
	for (i=0; i < xvid_enc_create.num_zones; i++) {
		xvid_enc_create.zones[i].frame = ZONES[i].frame;
		xvid_enc_create.zones[i].base = 100;
		xvid_enc_create.zones[i].mode = ZONES[i].mode;
		xvid_enc_create.zones[i].increment = ZONES[i].modifier;
	}


	if (ARG_LUMIMASKING) {
		memset(&masking, 0, sizeof(xvid_plugin_lumimasking_t));
		masking.method = (ARG_LUMIMASKING==2);
		plugins[xvid_enc_create.num_plugins].func = xvid_plugin_lumimasking;
		plugins[xvid_enc_create.num_plugins].param = &masking;
		xvid_enc_create.num_plugins++;
	}

	if (ARG_DUMP) {
		plugins[xvid_enc_create.num_plugins].func = xvid_plugin_dump;
		plugins[xvid_enc_create.num_plugins].param = NULL;
		xvid_enc_create.num_plugins++;
	}

	if (ARG_SSIM>=0 || ARG_SSIM_PATH != NULL) {
        memset(&ssim, 0, sizeof(xvid_plugin_ssim_t));

        plugins[xvid_enc_create.num_plugins].func = xvid_plugin_ssim;

		if( ARG_SSIM >=0){
			ssim.b_printstat = 1;
			ssim.acc = ARG_SSIM;
		} else {
			ssim.b_printstat = 0;
			ssim.acc = 2;
		}

		if(ARG_SSIM_PATH != NULL){		
			ssim.stat_path = ARG_SSIM_PATH;
		}

        ssim.cpu_flags = ARG_CPU_FLAGS;
		ssim.b_visualize = 0;
		plugins[xvid_enc_create.num_plugins].param = &ssim;
		xvid_enc_create.num_plugins++;
	}

	if (ARG_PSNRHVSM>0) {
        plugins[xvid_enc_create.num_plugins].func = xvid_plugin_psnrhvsm;
		plugins[xvid_enc_create.num_plugins].param = NULL;
		xvid_enc_create.num_plugins++;
	}

#if 0
	if (ARG_DEBUG) {
		plugins[xvid_enc_create.num_plugins].func = rawenc_debug;
		plugins[xvid_enc_create.num_plugins].param = NULL;
		xvid_enc_create.num_plugins++;
	}
#endif

	xvid_enc_create.num_threads = ARG_THREADS;
	xvid_enc_create.num_slices  = ARG_SLICES;

	/* Frame rate  */
	xvid_enc_create.fincr = ARG_DWSCALE;
	xvid_enc_create.fbase = ARG_DWRATE;

	/* Maximum key frame interval */
    if (ARG_MAXKEYINTERVAL > 0) {
        xvid_enc_create.max_key_interval = ARG_MAXKEYINTERVAL;
    }else {
	    xvid_enc_create.max_key_interval = (int) ARG_FRAMERATE *10;
    }

	xvid_enc_create.min_quant[0]=ARG_QUANTS[0];
	xvid_enc_create.min_quant[1]=ARG_QUANTS[2];
	xvid_enc_create.min_quant[2]=ARG_QUANTS[4];
	xvid_enc_create.max_quant[0]=ARG_QUANTS[1];
	xvid_enc_create.max_quant[1]=ARG_QUANTS[3];
	xvid_enc_create.max_quant[2]=ARG_QUANTS[5];

	/* Bframes settings */
	xvid_enc_create.max_bframes = ARG_MAXBFRAMES;
	xvid_enc_create.bquant_ratio = ARG_BQRATIO;
	xvid_enc_create.bquant_offset = ARG_BQOFFSET;

	/* Frame drop ratio */
	xvid_enc_create.frame_drop_ratio = ARG_FRAMEDROP;

	/* Start frame number */
	xvid_enc_create.start_frame_num = start_num;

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
enc_info()
{
	xvid_gbl_info_t xvid_gbl_info;
	int ret;

	memset(&xvid_gbl_info, 0, sizeof(xvid_gbl_info));
	xvid_gbl_info.version = XVID_VERSION;
	ret = xvid_global(NULL, XVID_GBL_INFO, &xvid_gbl_info, NULL);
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
	ARG_NUM_APP_THREADS = xvid_gbl_info.num_threads;
	fprintf(stderr, " using %d threads.\n", (!ARG_THREADS) ? ARG_NUM_APP_THREADS : ARG_THREADS);
	return ret;
}

static int
enc_stop(void *enc_handle)
{
	int xerr;

	/* Destroy the encoder instance */
	xerr = xvid_encore(enc_handle, XVID_ENC_DESTROY, NULL, NULL);

	return (xerr);
}

static int
enc_main(void *enc_handle,
		 unsigned char *image,
		 unsigned char *bitstream,
		 int *key,
		 int *stats_type,
		 int *stats_quant,
		 int *stats_length,
		 int sse[3],
		 int framenum)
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
#ifndef READ_PNM
		xvid_enc_frame.input.csp = ARG_COLORSPACE;
		xvid_enc_frame.input.stride[0] = XDIM;
#else
		xvid_enc_frame.input.csp = XVID_CSP_BGR;
		xvid_enc_frame.input.stride[0] = XDIM*3;
#endif
	} else {
		xvid_enc_frame.input.csp = XVID_CSP_NULL;
	}

	/* Set up core's general features */
	xvid_enc_frame.vol_flags = 0;
	if (ARG_STATS)
		xvid_enc_frame.vol_flags |= XVID_VOL_EXTRASTATS;
	if (ARG_QTYPE) {
		xvid_enc_frame.vol_flags |= XVID_VOL_MPEGQUANT;
		if (ARG_QMATRIX) {
			xvid_enc_frame.quant_intra_matrix = qmatrix_intra;
			xvid_enc_frame.quant_inter_matrix = qmatrix_inter;
		}
		else {
			/* We don't use special matrices */
			xvid_enc_frame.quant_intra_matrix = NULL;
			xvid_enc_frame.quant_inter_matrix = NULL;
		}
	}

	if (ARG_PAR)
		xvid_enc_frame.par = ARG_PAR;
	else {
		xvid_enc_frame.par = XVID_PAR_EXT;
		xvid_enc_frame.par_width = ARG_PARWIDTH;
		xvid_enc_frame.par_height = ARG_PARHEIGHT;
	}


	if (ARG_QPEL) {
		xvid_enc_frame.vol_flags |= XVID_VOL_QUARTERPEL;
		xvid_enc_frame.motion |= XVID_ME_QUARTERPELREFINE16 | XVID_ME_QUARTERPELREFINE8;
	}
	if (ARG_GMC) {
		xvid_enc_frame.vol_flags |= XVID_VOL_GMC;
		xvid_enc_frame.motion |= XVID_ME_GME_REFINE;
	}

	/* Set up core's general features */
	xvid_enc_frame.vop_flags = vop_presets[ARG_QUALITY];

	if (ARG_INTERLACING) {
		xvid_enc_frame.vol_flags |= XVID_VOL_INTERLACING;
		if (ARG_INTERLACING == 2)
			xvid_enc_frame.vop_flags |= XVID_VOP_TOPFIELDFIRST;
	}

	xvid_enc_frame.vop_flags |= XVID_VOP_HALFPEL;
	xvid_enc_frame.vop_flags |= XVID_VOP_HQACPRED;

    if (ARG_VOPDEBUG) {
        xvid_enc_frame.vop_flags |= XVID_VOP_DEBUG;
    }

    if (ARG_TRELLIS) {
        xvid_enc_frame.vop_flags |= XVID_VOP_TRELLISQUANT;
    }

	/* Frame type -- taken from function call parameter */
	/* Sometimes we might want to force the last frame to be a P Frame */
	xvid_enc_frame.type = *stats_type;

	/* Force the right quantizer -- It is internally managed by RC plugins */
	xvid_enc_frame.quant = 0;

	if (ARG_CHROMAME)
		xvid_enc_frame.motion |= XVID_ME_CHROMA_PVOP + XVID_ME_CHROMA_BVOP;

	/* Set up motion estimation flags */
	xvid_enc_frame.motion |= motion_presets[ARG_QUALITY];

	if (ARG_TURBO)
		xvid_enc_frame.motion |= XVID_ME_FASTREFINE16 | XVID_ME_FASTREFINE8 | 
								 XVID_ME_SKIP_DELTASEARCH | XVID_ME_FAST_MODEINTERPOLATE | 
								 XVID_ME_BFRAME_EARLYSTOP;

	if (ARG_BVHQ) 
		xvid_enc_frame.vop_flags |= XVID_VOP_RD_BVOP;

	if (ARG_QMETRIC == 1)
		xvid_enc_frame.vop_flags |= XVID_VOP_RD_PSNRHVSM;

	switch (ARG_VHQMODE) /* this is the same code as for vfw */
	{
	case 1: /* VHQ_MODE_DECISION */
		xvid_enc_frame.vop_flags |= XVID_VOP_MODEDECISION_RD;
		break;

	case 2: /* VHQ_LIMITED_SEARCH */
		xvid_enc_frame.vop_flags |= XVID_VOP_MODEDECISION_RD;
		xvid_enc_frame.motion |= XVID_ME_HALFPELREFINE16_RD;
		xvid_enc_frame.motion |= XVID_ME_QUARTERPELREFINE16_RD;
		break;

	case 3: /* VHQ_MEDIUM_SEARCH */
		xvid_enc_frame.vop_flags |= XVID_VOP_MODEDECISION_RD;
		xvid_enc_frame.motion |= XVID_ME_HALFPELREFINE16_RD;
		xvid_enc_frame.motion |= XVID_ME_HALFPELREFINE8_RD;
		xvid_enc_frame.motion |= XVID_ME_QUARTERPELREFINE16_RD;
		xvid_enc_frame.motion |= XVID_ME_QUARTERPELREFINE8_RD;
		xvid_enc_frame.motion |= XVID_ME_CHECKPREDICTION_RD;
		break;

	case 4: /* VHQ_WIDE_SEARCH */
		xvid_enc_frame.vop_flags |= XVID_VOP_MODEDECISION_RD;
		xvid_enc_frame.motion |= XVID_ME_HALFPELREFINE16_RD;
		xvid_enc_frame.motion |= XVID_ME_HALFPELREFINE8_RD;
		xvid_enc_frame.motion |= XVID_ME_QUARTERPELREFINE16_RD;
		xvid_enc_frame.motion |= XVID_ME_QUARTERPELREFINE8_RD;
		xvid_enc_frame.motion |= XVID_ME_CHECKPREDICTION_RD;
		xvid_enc_frame.motion |= XVID_ME_EXTSEARCH_RD;
		break;

	default :
		break;
	}

	/* Not sure what this does */
	// force keyframe spacing in 2-pass 1st pass
	if (ARG_QUALITY == 0)
		xvid_enc_frame.type = XVID_TYPE_IVOP;

	/* frame-based stuff */
	apply_zone_modifiers(&xvid_enc_frame, framenum);


	/* Encode the frame */
	ret = xvid_encore(enc_handle, XVID_ENC_ENCODE, &xvid_enc_frame,
					  &xvid_enc_stats);

	*key = (xvid_enc_frame.out_flags & XVID_KEYFRAME);
	*stats_type = xvid_enc_stats.type;
	*stats_quant = xvid_enc_stats.quant;
	*stats_length = xvid_enc_stats.length;
	sse[0] = xvid_enc_stats.sse_y;
	sse[1] = xvid_enc_stats.sse_u;
	sse[2] = xvid_enc_stats.sse_v;

	return (ret);
}


