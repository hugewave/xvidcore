#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xvid.h"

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
            yuv[1] = (unsigned char*)malloc((width/2) * (height/2));
            yuv[2] = (unsigned char*)malloc((width/2) * (height/2));
        }
        dec_frame.output.plane[0] = yuv[0];
        dec_frame.output.plane[1] = yuv[1];
        dec_frame.output.plane[2] = yuv[2];
        dec_frame.output.stride[0] = y_stride;
        dec_frame.output.stride[1] = uv_stride;
        dec_frame.output.stride[2] = uv_stride;
        xvid_decore(dec_handle, XVID_DEC_DECODE, &dec_frame, NULL);

        // Write YUV to file
        fwrite(yuv[0], 1, width*height, fyuv);
        fwrite(yuv[1], 1, (width/2)*(height/2), fyuv);
        fwrite(yuv[2], 1, (width/2)*(height/2), fyuv);

        // Expand horizontally
        int exp_width = width * 2;
        int exp_uv_width = exp_width / 2;
        unsigned char *exp_y = (unsigned char*)malloc(exp_width * height);
        unsigned char *exp_u = (unsigned char*)malloc(exp_uv_width * (height/2));
        unsigned char *exp_v = (unsigned char*)malloc(exp_uv_width * (height/2));
        expand_yuv_horizontal(yuv[0], yuv[1], yuv[2], exp_y, exp_u, exp_v, width, height);

        // Create encoder if not yet
        if (!enc_created) {
            xvid_enc_create_t enc_create;
            memset(&enc_create, 0, sizeof(enc_create));
            enc_create.version = XVID_VERSION;
            enc_create.width = exp_width;
            enc_create.height = height;
            enc_create.profile = XVID_PROFILE_AS_L4;
            xvid_encore(NULL, XVID_ENC_CREATE, &enc_create, &enc_handle);
            enc_created = 1;
        }

        // Encode expanded YUV
        xvid_enc_frame_t enc_frame;
        memset(&enc_frame, 0, sizeof(enc_frame));
        enc_frame.version = XVID_VERSION;
        enc_frame.input.csp = XVID_CSP_I420;
        enc_frame.input.plane[0] = exp_y;
        enc_frame.input.plane[1] = exp_u;
        enc_frame.input.plane[2] = exp_v;
        enc_frame.input.stride[0] = exp_width;
        enc_frame.input.stride[1] = exp_width / 2;
        enc_frame.input.stride[2] = exp_width / 2;
        unsigned char out_buf[1024*1024];
        enc_frame.bitstream = out_buf;
        enc_frame.length = sizeof(out_buf);
        int out_len = xvid_encore(enc_handle, XVID_ENC_ENCODE, &enc_frame, NULL);
        if (out_len > 0) {
            fwrite(out_buf, 1, out_len, fout);
        }

        free(frame_buf);
        free(exp_y); free(exp_u); free(exp_v);
        frame_num++;
    }

    // Cleanup
    if (enc_created) xvid_encore(enc_handle, XVID_ENC_DESTROY, NULL, NULL);
    xvid_decore(dec_handle, XVID_DEC_DESTROY, NULL, NULL);
    free(yuv[0]); free(yuv[1]); free(yuv[2]);
    fclose(fin); fclose(fyuv); fclose(fout);

    printf("Processed %d frames\n", frame_num);
    return 0;
};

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
