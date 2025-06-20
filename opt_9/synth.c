#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#define STB_IMAGE_IMPLEMENTATION
#include "../include/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../include/stb_image_write.h"
// third-party library https://github.com/nothings/stb
#include <stdbool.h>
#include <sys/stat.h>
#include <immintrin.h>

#define INPUT_SIZE    64    // cropping size of the source texture
#define OUTPUT_SIZE  128    // size of the synthesized output
#define LEVELS         5    // number of pyramid levels
#define CHANNELS       3    // number of channels in the image

// #define OPCOUNT
#ifdef OPCOUNT
    unsigned long op_count; 

    unsigned long prep; 
    unsigned long gaussian_op_count;
    unsigned long bnbh_op_count; 
    unsigned long text_synth_op_count; 

    unsigned long vect_op_count; 
    unsigned long scal_op_count; 

    unsigned long iadd_count; // integer + and -
    unsigned long imul_count; 
    unsigned long idiv_count; 
    unsigned long imod_count; 
    unsigned long ishf_count;
    unsigned long icmp_count;  
    unsigned long iother_vec_count; // for vectorized operations, e.g. _mm_load_si128()

    unsigned long ffma_count;
    unsigned long fadd_count;
    unsigned long fmul_count;
    unsigned long fother_vec_count; // for vectorized operations
                                    // e.g. _mm256_cvtepi32_pd(), _mm256_extractf128_pd()

    unsigned long vec_NA; 
    unsigned long vec_0_5; 
    unsigned long vec_1; 
    unsigned long vec_2; 
    unsigned long vec_3; 

    unsigned long scal_iadd; 
    unsigned long scal_imul; 
    
    unsigned long read_count;
#endif

#define PIXEL_TO_IDX_ORI(x, y, size, c) ((x * size + y) * CHANNELS + c)
#define PIXEL_TO_IDX(x, y, size) (x * size + y)

// 5×5 Gaussian kernel normalized by 1/256
__m256d kernel_vec[5];

static const double kernel[5][5] = {
    { 1.0/256,  4.0/256,  6.0/256,  4.0/256, 1.0/256 },
    { 4.0/256, 16.0/256, 24.0/256, 16.0/256, 4.0/256 },
    { 6.0/256, 24.0/256, 36.0/256, 24.0/256, 6.0/256 },
    { 4.0/256, 16.0/256, 24.0/256, 16.0/256, 4.0/256 },
    { 1.0/256,  4.0/256,  6.0/256,  4.0/256, 1.0/256 }
};

void initialize_kernel_vec() {
    for (int i = 0; i < 5; i++) {
        kernel_vec[i] = _mm256_set_pd(
            kernel[i][3], kernel[i][2],
            kernel[i][1], kernel[i][0]);
            #ifdef OPCOUNT
                // TODO: opcount += 4 & Instr Mix
                op_count += 4; 
                fother_vec_count += 4; 

                read_count += 4*sizeof(double);

                prep += 4; 
                vect_op_count += 4; 

                vec_NA += 1; 
            #endif
    }
}

// relative offsets for the 5×5 lower‐neighborhood (as in Python code)
const int neigh[][2] = {
    {-2,-2},{-2,-1},{-2, 0},{-2, 1},{-2, 2},
    {-1,-2},{-1,-1},{-1, 0},{-1, 1},{-1, 2},
    { 0,-2},{ 0,-1}
};

// offsets for 3×3 upper‐neighborhood
int up_neigh[9][2];
int up_n = 9;

// Need to leave this here because it is also used in the main function of timing.c !!!
int pixel_to_idx(int x, int y, int size, int c) {
    return PIXEL_TO_IDX_ORI(x, y, size, c);
}

// helper to test file existence
static bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

// Allocate a new int buffer of size w*h*c
static int *alloc_int_buf(int w, int h, int c) {
    int *buf = malloc(sizeof(int) * w * h * c);
    if (!buf) { perror("malloc"); exit(1); }
    return buf;
}

void precompute_offsets() {
    int up_n_cnt = 0;
    for (int i = -1; i <= 1; i++) {
        for (int j = -1; j <= 1; j++) {
            up_neigh[up_n_cnt][0] = i;
            up_neigh[up_n_cnt][1] = j;
            up_n_cnt++;
            #ifdef OPCOUNT
                op_count += 1; 
                iadd_count += 1; 

                prep += 1; 
                scal_op_count += 1; 

                scal_iadd += 1; 
            #endif 
        }
    }
}

/*
Build a Gaussian pyramid of `levels` levels from a square image of size `size`×`size`.
- Returns an array of pointers to each level; also fills widths[]/heights[].
- int **pyr: an array of pointers to level-buffers (a flat W×H image at level L)
            pyr[0] points at your original image buffer, pyr[1] points at your first downsampled level, and so on.
*/
static void gaussian_pyramid(int *image, int size, int levels, int **pyr, int widths[], int heights[], double *blur) {
    // Level 0 = original
    widths[0] = heights[0] = size;
    memcpy(pyr[0], image, sizeof(int)*size*size*CHANNELS);
    #ifdef OPCOUNT
        read_count += sizeof(int)*size*size*CHANNELS;
    #endif
    
    // Build subsequent levels by blur→downsample
    int *current = pyr[0];
    #ifdef OPCOUNT
        read_count += sizeof(int*);
    #endif
    int cw = size, ch = size;

    // actual computation
    for (int L = 1; L < levels; L++) {
        // 1) Blur with scalar replacement across channels
        int offset = cw * cw; // size of 1 channel in current level
        int offset2 = offset * 2; // size of 2 channels in current level
        #ifdef OPCOUNT
            op_count += 2;
            imul_count += 2;

            gaussian_op_count += 2; 
            scal_op_count += 2; 
            scal_imul += 2; 
        #endif

        // Upper and lower edges are handled separately
        for (int i = 0; i < ch; i++) {
            for (int j = 0; j < 2; j++) {
                // unroll by CHANNELS then do scalar replacement:
                double sum0 = 0.0, sum1 = 0.0, sum2 = 0.0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw);
                        double kval = kernel[ki][kj];
                        double p0 = current[base];
                        double p1 = current[offset + base];
                        double p2 = current[offset2 + base];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 2 + (3*2); // 2 for PIXEL_TO_IDX
                            iadd_count += 2*3 + 1; // 2*3 for ii and jj, 1 for PIXEL_TO_IDX
                            imod_count += 2; // for ii and jj
                            imul_count += 1; // 1 for PIXEL_TO_IDX
                            ffma_count += 3; // for sum
                            
                            gaussian_op_count += (2*4) + 2 + (3*2);
                            scal_op_count += (2*4) + 2 + (3*2);
                            scal_iadd += 2*3 + 1;
                            scal_imul += 1; 
                            
                            read_count += sizeof(double) + 3*sizeof(int);
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw);
                #ifdef OPCOUNT
                    op_count += 2;
                    iadd_count += 1;
                    imul_count += 1;

                    gaussian_op_count += 2;
                    scal_op_count += 2; 
                    scal_iadd += 1; 
                    scal_imul += 1; 
                #endif 
                blur[out_base] = sum0;
                blur[offset + out_base] = sum1;
                blur[offset2 + out_base] = sum2;
            }
            for (int j = cw - 2; j < cw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                double sum0 = 0.0, sum1 = 0.0, sum2 = 0.0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw);
                        double kval = kernel[ki][kj];
                        double p0 = current[base];
                        double p1 = current[offset + base];
                        double p2 = current[offset2 + base];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 2 + (3*2); // 2 for PIXEL_TO_IDX
                            iadd_count += 2*3 + 1; // 2*3 for ii and jj, 1 for PIXEL_TO_IDX
                            imod_count += 2; // for ii and jj
                            imul_count += 1; // 1 for PIXEL_TO_IDX
                            ffma_count += 3; // for sum

                            gaussian_op_count += (2*4) + 2 + (3*2);
                            scal_op_count += (2*4) + 2 + (3*2);
                            scal_iadd += 2*3 + 1;
                            scal_imul += 1; 
                            
                            read_count += sizeof(double) + 3*sizeof(int);
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw);
                #ifdef OPCOUNT
                    op_count += 2;
                    iadd_count += 1;
                    imul_count += 1;

                    gaussian_op_count += 2;
                    scal_op_count += 2; 
                    scal_iadd += 1; 
                    scal_imul += 1; 
                #endif 
                blur[out_base] = sum0;
                blur[offset + out_base] = sum1;
                blur[offset2 + out_base] = sum2;
            }
        }

        // Left and right edges are handled separately
        for (int j = 0; j < cw; j++) {
            for (int i = 0; i < 2; i++) {
                // unroll by CHANNELS then do scalar replacement:
                double sum0 = 0.0, sum1 = 0.0, sum2 = 0.0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw);
                        double kval = kernel[ki][kj];
                        double p0 = current[base];
                        double p1 = current[offset + base];
                        double p2 = current[offset2 + base];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 2 + (3*2); // 2 for PIXEL_TO_IDX
                            iadd_count += 2*3 + 1; // 2*3 for ii and jj, 1 for PIXEL_TO_IDX
                            imod_count += 2; // for ii and jj
                            imul_count += 1; // 1 for PIXEL_TO_IDX
                            ffma_count += 3; // for sum

                            gaussian_op_count += (2*4) + 2 + (3*2);
                            scal_op_count += (2*4) + 2 + (3*2);
                            scal_iadd += 2*3 + 1;
                            scal_imul += 1; 
                            
                            read_count += sizeof(double) + 3*sizeof(int);
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw);
                #ifdef OPCOUNT
                    op_count += 2;
                    iadd_count += 1;
                    imul_count += 1;

                    gaussian_op_count += 2; 
                    scal_op_count += 2; 
                    scal_iadd += 1; 
                    scal_imul += 1; 
                #endif 
                blur[out_base] = sum0;
                blur[offset + out_base] = sum1;
                blur[offset2 + out_base] = sum2;
            }
            for (int i = ch - 2; i < ch; i++) {
                // unroll by CHANNELS then do scalar replacement:
                double sum0 = 0.0, sum1 = 0.0, sum2 = 0.0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw);
                        double kval = kernel[ki][kj];
                        double p0 = current[base];
                        double p1 = current[offset + base];
                        double p2 = current[offset2 + base];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 2 + (3*2); // 2 for PIXEL_TO_IDX
                            iadd_count += 2*3 + 1; // 2*3 for ii and jj, 1 for PIXEL_TO_IDX
                            imod_count += 2; // for ii and jj
                            imul_count += 1; // 1 for PIXEL_TO_IDX
                            ffma_count += 3; // for sum

                            gaussian_op_count += (2*4) + 2 + (3*2);
                            scal_op_count += (2*4) + 2 + (3*2);
                            scal_iadd += 2*3 + 1;
                            scal_imul += 1; 
                            
                            read_count += sizeof(double) + 3*sizeof(int);
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw);
                #ifdef OPCOUNT
                    op_count += 2;
                    iadd_count += 1;
                    imul_count += 1;

                    gaussian_op_count += 2; 
                    scal_op_count += 2; 
                    scal_iadd += 1; 
                    scal_imul += 1; 
                #endif 
                blur[out_base] = sum0;
                blur[offset + out_base] = sum1;
                blur[offset2 + out_base] = sum2;
            }
        }

        // ---------------------------------------------------------------
        // Vectorized 5×5 convolution for the inner pixels
        for (int i = 2; i < ch-2; i++) {
            for (int j = 2; j < cw-2; j++) {
                __m256d sum0_vec = _mm256_setzero_pd();
                __m256d sum1_vec = _mm256_setzero_pd();
                __m256d sum2_vec = _mm256_setzero_pd();
                int ii = i - 2;
                int jj = j - 2;
                #ifdef OPCOUNT
                    op_count += 3 * 4 + 2; // ii, jj, _mm256_setzero_pd()
                    iadd_count += 2;
                    iother_vec_count += 3 * 4; 

                    gaussian_op_count += 2 + 3 * 4; 
                    scal_op_count += 2;
                    vect_op_count += 3 * 4; 

                    vec_3 += 3; 
                    scal_iadd += 2; 
                #endif
                for (int ki = 0; ki < 5; ki++) {
                    // I tried to put this outside the loop, but the result was somehow incorrect.
                    int base = PIXEL_TO_IDX(ii, jj, cw); 
                    __m256d p0_vec = _mm256_cvtepi32_pd(
                        _mm_load_si128((__m128i*)&current[base]));
                    __m256d p1_vec = _mm256_cvtepi32_pd(
                        _mm_load_si128((__m128i*)&current[offset + base]));
                    __m256d p2_vec = _mm256_cvtepi32_pd(
                        _mm_load_si128((__m128i*)&current[offset2 + base]));
                    sum0_vec = _mm256_fmadd_pd(kernel_vec[ki], p0_vec, sum0_vec);
                    sum1_vec = _mm256_fmadd_pd(kernel_vec[ki], p1_vec, sum1_vec);
                    sum2_vec = _mm256_fmadd_pd(kernel_vec[ki], p2_vec, sum2_vec);
                    ii ++; // move to next row (ki ++)
                    #ifdef OPCOUNT
                        // for PIXEL_TO_IDX
                        op_count += 2; 
                        iadd_count += 1;
                        imul_count += 1;
                        scal_iadd += 1; 
                        scal_imul += 1; 
                        // for _mm256_cvtepi32_pd()
                        op_count += 3 * 4;
                        fother_vec_count += 3 * 4;
                        vec_1 += 3; 
                        // for _mm_load_si128()
                        op_count += 3 * 4;
                        iother_vec_count += 3 * 4;
                        vec_3 += 3; 
                        // for _mm256_fmadd_pd()
                        op_count += 3 * 8;
                        ffma_count += 3 * 4;
                        vec_2 += 3 * 2; // fma: x2
                        // for ii++
                        op_count += 1;
                        iadd_count += 1;
                        scal_iadd += 1; 

                        gaussian_op_count += 2 + 3*4 + 3*4 + 3*8 + 1; 
                        scal_op_count += 2 + 1; 
                        vect_op_count += 3*4 + 3*4 + 3*8;

                        read_count += 3*(4*sizeof(int)) + 3*(4*sizeof(double));
                    #endif 
                }
                // Horizontal sum of the 4 elements in each vector
                __m256d hadd = _mm256_hadd_pd(sum0_vec, sum0_vec);
                __m128d low = _mm256_castpd256_pd128(hadd);
                __m128d high = _mm256_extractf128_pd(hadd, 1);
                __m128d sum_final = _mm_add_pd(low, high);
                double sum0 = _mm_cvtsd_f64(sum_final);
                hadd = _mm256_hadd_pd(sum1_vec, sum1_vec);
                low = _mm256_castpd256_pd128(hadd);
                high = _mm256_extractf128_pd(hadd, 1);
                sum_final = _mm_add_pd(low, high);
                double sum1 = _mm_cvtsd_f64(sum_final);
                hadd = _mm256_hadd_pd(sum2_vec, sum2_vec);
                low = _mm256_castpd256_pd128(hadd);
                high = _mm256_extractf128_pd(hadd, 1);
                sum_final = _mm_add_pd(low, high);
                double sum2 = _mm_cvtsd_f64(sum_final);
                #ifdef OPCOUNT
                    // for _mm256_hadd_pd()
                    op_count += 3 * 4; 
                    fadd_count += 3 * 4;
                    vec_0_5 += 3; 
                    // for  _mm256_extractf128_pd()
                    op_count += 3 * 2;
                    fother_vec_count += 3 * 2;
                    vec_1 += 3;
                    // for _mm_add_pd()
                    op_count += 3 * 2;
                    fadd_count += 3 * 2;
                    vec_2 += 3; 
                    // for _mm_cvtsd_f64()
                    op_count += 3 * 1; 
                    fother_vec_count += 3 * 1;
                    vec_2 += 3; 

                    gaussian_op_count += 3 * 4 + 3 * 2 + 3 * 2 + 3; 
                    vect_op_count += 3 * 4 + 3 * 2 + 3 * 2 + 3; 
                #endif 

                // Separately handle the last column of the convolution
                int kj = 4;
                ii = i - 2;
                jj = j + kj - 2;
                #ifdef OPCOUNT
                    op_count += 3; 
                    iadd_count += 3;
                    scal_iadd += 3; 

                    gaussian_op_count += 3;
                    scal_op_count += 3;  
                #endif 
                for (int ki = 0; ki < 5; ki++) {
                    int base = PIXEL_TO_IDX(ii, jj, cw);
                    double kval = kernel[ki][kj];
                    double p0 = current[base];
                    double p1 = current[offset + base];
                    double p2 = current[offset2 + base];
                    sum0 += kval * p0;
                    sum1 += kval * p1;
                    sum2 += kval * p2;
                    ii += 1;
                    #ifdef OPCOUNT
                        op_count += 2 + (3*2) + 1; // 2 for PIXEL_TO_IDX
                        iadd_count += 2; // 1 for PIXEL_TO_IDX, 1 for ii++
                        imul_count += 1; // 1 for PIXEL_TO_IDX
                        ffma_count += 3; // for sum

                        gaussian_op_count += 2 + (3*2) + 1;
                        scal_op_count += 2 + (3*2) + 1;
                        scal_iadd += 2; 
                        scal_imul += 1; 

                        read_count += sizeof(double) + 3*sizeof(int);
                    #endif 
                }

                int out_base = PIXEL_TO_IDX(i, j, cw);
                #ifdef OPCOUNT
                    op_count += 2; // 2 for PIXEL_TO_IDX
                    iadd_count += 1;
                    imul_count += 1;

                    gaussian_op_count += 2; 
                    scal_op_count += 2; 
                    scal_iadd += 1; 
                    scal_imul += 1; 
                #endif 
                blur[out_base] = sum0;
                blur[offset + out_base] = sum1;
                blur[offset2 + out_base] = sum2;
            }
        }
        // ---------------------------------------------------------------

        // 2) Downsample with scalar replacement
        int nw = cw >> 1, nh = ch >> 1;
        #ifdef OPCOUNT
            op_count += 2; 
            ishf_count += 2;

            gaussian_op_count += 2; 
            scal_op_count += 2; 
        #endif
        widths[L] = nw;
        heights[L] = nh;
        int *down = pyr[L];
        #ifdef OPCOUNT
            read_count += sizeof(int*);
        #endif
        int offset_dst = nw * nw;
        int offset_dst2 = offset_dst * 2;
        #ifdef OPCOUNT
            op_count += 2;
            imul_count += 2;

            gaussian_op_count += 2; 
            scal_op_count += 2; 
            scal_imul += 2; 
        #endif
        for (int i = 0; i < nh; i++) {
            for (int j = 0; j < nw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                int src_base = PIXEL_TO_IDX(2*i, 2*j, cw);
                double b0 = blur[src_base];
                double b1 = blur[offset + src_base];
                double b2 = blur[offset2 + src_base];
                int dst_base = PIXEL_TO_IDX(i, j, nw);
                down[dst_base] = (int)b0;
                down[offset_dst + dst_base] = (int)b1;
                down[offset_dst2 + dst_base] = (int)b2;
                #ifdef OPCOUNT
                    op_count += 2 * 2; // 2 for PIXEL_TO_IDX
                    iadd_count += 2;
                    imul_count += 2;

                    gaussian_op_count += 2 * 2; 
                    scal_op_count += 2 * 2; 
                    scal_iadd += 2;
                    scal_imul += 2; 

                    read_count += 3*sizeof(double);
                #endif 
            }
        }

        //move to next level
        current = down;
        cw = nw; ch = nh;
    }
}

// Build the neighborhood vector around pixel (x,y) at level L from pyramid G.
// `widths`/`heights` give each level's dims. Puts result into pixels[], returns count.
static int build_neighborhood(
    int **G, int *widths, int *heights, int levels, int L, int x, int y, int *pixels) {
    const int neigh_n = 12;

    int h = heights[L], w = widths[L];
    int offset = w * w;
    int offset2 = offset * 2;
    int count = 0;
    #ifdef OPCOUNT
        op_count += 2;
        imul_count += 2;

        bnbh_op_count += 2; 
        scal_op_count += 2; 
        scal_imul += 2; 

        read_count += 2*sizeof(int);
    #endif
    // lower level neighbors
    for (int k = 0; k < neigh_n; k++) {
        // unroll by CHANNELS then do scalar replacement:
        int xi = (x + neigh[k][0] + h) % h;
        int yj = (y + neigh[k][1] + w) % w;
        int base = PIXEL_TO_IDX(xi, yj, w);
        pixels[count] = G[L][base];
        pixels[21 + count] = G[L][offset + base];
        pixels[42 + count] = G[L][offset2 + base];
        #ifdef OPCOUNT
            op_count += (2*3) + 2 + (2*2); // 2 for PIXEL_TO_IDX 
            iadd_count += (2*2) + 1 + (2*2);
            imul_count += 1;
            imod_count += 2;

            bnbh_op_count += (2*3) + 2 + (2*2);
            scal_op_count += (2*3) + 2 + (2*2);
            scal_iadd += (2*2) + 1 + (2*2);
            scal_imul += 1; 

            read_count += 5*sizeof(int);
        #endif
        
        count++;
    }
    // upper level neighbors
    int x_half_real = x / 2;
    int y_half_real = y / 2;
    #ifdef OPCOUNT
        op_count += 2;
        idiv_count += 2; 
        
        bnbh_op_count += 2; 
        scal_op_count += 2; 
    #endif
    if (L < levels-1) {
        int h2 = heights[L+1], w2 = widths[L+1];
        int w_up_real = widths[L+1];
        int offset_up = w_up_real * w_up_real;
        int offset_up2 = offset_up * 2;
        #ifdef OPCOUNT
            op_count += 2;
            imul_count += 2;

            bnbh_op_count += 2; 
            scal_op_count += 2; 
            scal_imul += 2; 

            read_count += 3*sizeof(int);
        #endif
        for (int k = 0; k < up_n; k++) {
            // unroll by CHANNELS then do scalar replacement:
            int xi = (x_half_real + up_neigh[k][0] + h2) % h2;
            int yj = (y_half_real + up_neigh[k][1] + w2) % w2;
            int base = PIXEL_TO_IDX(xi, yj, w_up_real);
            pixels[count] = G[L+1][base];
            pixels[21 + count] = G[L+1][offset_up + base];
            pixels[42 + count] = G[L+1][offset_up2 + base];
            #ifdef OPCOUNT
                op_count += (2*3) + 2 + (1 + 2*3); // 2 for PIXEL_TO_IDX 
                iadd_count += (2*2) + 1 + (1 + 2*3);
                imul_count += 1;
                imod_count += 2;

                bnbh_op_count += (2*3) + 2 + (1 + 2*3);
                scal_op_count += (2*3) + 2 + (1 + 2*3);
                scal_iadd += (2*2) + 1 + (1 + 2*3);
                scal_imul += 1; 
                
                read_count += 5*sizeof(int);
            #endif

            count++;
        }
    }
    return count;
}

// The main texture‐synthesis routine.
// Ia: input texture (size×size), levels; OUTPUT_SIZE is used for the white‐noise init.
static int *texture_synthesis(int *Ia, int size, int outputSize, int levels) {
    printf("Texture Synthesis Optimization 9\n");
    #if defined(OPCOUNT)
    prep = 0; 
    gaussian_op_count = 0;
    bnbh_op_count = 0; 
    text_synth_op_count = 0; 

    vect_op_count = 0; 
    scal_op_count = 0; 

    vec_NA = 0; 
    vec_0_5 = 0; 
    vec_1 = 0; 
    vec_2 = 0; 
    vec_3 = 0; 
    scal_iadd = 0; 
    scal_imul = 0; 
    #endif

    //-----------dynamically allocate all pyramids and buffers-----------
    int *Ga[levels];
    int *Gs[levels];

    // Na buffers: reused for every level. Initialized as the biggest size (level 0).
    // Na[size >> levels][size >> levels][21][channels];
    int *Na = alloc_int_buf(size, size, 63);

    // Pyramids Ga and Gs buffers
    int isz = size; 
    int osz = outputSize; 
    for (int i = 0; i < levels; i++) {
        Ga[i] = alloc_int_buf(isz, isz, CHANNELS);
        Gs[i] = alloc_int_buf(osz, osz, CHANNELS);
        isz >>= 1; 
        osz >>= 1;
        #ifdef OPCOUNT
            op_count += 2; 
            ishf_count += 2;

            text_synth_op_count += 2; 
            scal_op_count += 2; 
        #endif
    }

    // Ia_reorder buffer: to reorder the input image channels
    int *Ia_reorder = alloc_int_buf(size, size, CHANNELS);
    int offset = size * size; // size of 1 channel in Ia_reorder
    int offset2 = offset * 2;
    #ifdef OPCOUNT
        op_count += 2;
        imul_count += 2;

        text_synth_op_count += 2; 
        scal_op_count += 2; 
        scal_imul += 2; 
    #endif
    for (int i = 0; i < size; i++) {
        for (int j = 0; j < size; j++) {
            int idx = PIXEL_TO_IDX(i, j, size);
            int idx_ori = PIXEL_TO_IDX_ORI(i, j, size, 0);
            Ia_reorder[idx] = Ia[idx_ori];
            Ia_reorder[offset + idx] = Ia[idx_ori + 1];
            Ia_reorder[offset2 + idx] = Ia[idx_ori + 2];

            #ifdef OPCOUNT
                op_count += 2 + 4; // 2 for PIXEL_TO_IDX, 4 for PIXEL_TO_IDX_ORI
                iadd_count += 1 + 2; // 2 for PIXEL_TO_IDX, 2 for PIXEL_TO_IDX_ORI
                imul_count += 1 + 2; // 1 for PIXEL_TO_IDX, 2 for PIXEL_TO_IDX_ORI
                
                text_synth_op_count += 2 + 4;
                scal_op_count += 2 + 4; 
                scal_iadd += 1 + 2; 
                scal_imul += 1 + 2; 

                read_count += 3*sizeof(int);
            #endif
        }
    }

    // precompute offsets for upper neighborhood
    precompute_offsets();
    initialize_kernel_vec();
    
    // 1) init white noise of size outputSize
    int *Is = alloc_int_buf(outputSize, outputSize, CHANNELS);

    char *noise_path = malloc(strlen("../inputs/initial_noise256.jpg")+1);
    strcpy(noise_path, "../inputs/initial_noise");
    sprintf(noise_path, "../inputs/initial_noise%d.jpg", outputSize);
    // const char *noise_path = "Wei-En_tests/initial_noise.jpg";
    if (file_exists(noise_path)) {
        // load the fixed noise
        int w0, h0, c0;
        unsigned char *noise = stbi_load(noise_path, &w0, &h0, &c0, 3);
        if (!noise || w0<outputSize || h0<outputSize) {
            fprintf(stderr,
              "Error: %s must be %dx%d grayscale\n",
              noise_path, outputSize, outputSize);
            exit(1);
        }
        printf("Using %s as input noise\n", noise_path);

        // for (int i = 0; i < outputSize*outputSize*CHANNELS; i++)
        //     Is[i] = noise[i];
        offset = outputSize * outputSize; // size of 1 channel in Is
        offset2 = offset * 2;
        #ifdef OPCOUNT
            op_count += 2;
            imul_count += 2;

            text_synth_op_count += 2; 
            scal_op_count += 2; 
            scal_imul += 2; 
        #endif
        for (int i = 0; i < outputSize; i++) {
            for (int j = 0; j < outputSize; j++) {
                int idx = PIXEL_TO_IDX(i, j, outputSize);
                int idx_ori = PIXEL_TO_IDX_ORI(i, j, outputSize, 0);
                Is[idx] = noise[idx_ori];
                Is[offset + idx] = noise[idx_ori + 1];
                Is[offset2 + idx] = noise[idx_ori + 2];
                #ifdef OPCOUNT
                    op_count += 2 * 2; // 2 for PIXEL_TO_IDX_ORI
                    iadd_count += 2;
                    imul_count += 2;

                    text_synth_op_count += 2 * 2; 
                    scal_op_count += 2 * 2; 
                    scal_iadd += 2; 
                    scal_imul += 2; 

                    read_count += 3*sizeof(unsigned char);
                #endif
            }
        }
        stbi_image_free(noise);
    }
    else {
        // generate fresh random noise
        srand((unsigned)time(NULL));
        for (int i = 0; i < outputSize*outputSize*CHANNELS; i++)
            Is[i] = rand() % 256;
    }

    //since outputSize > size, allocate a larger buffer  that is big enough for both pyramids.
    double *blur = malloc(sizeof(double) * outputSize * outputSize * CHANNELS);
    if (!blur) { perror("malloc"); exit(1); }

    // 2) make pyramids
    int wa[levels], ha[levels];
    int ws[levels], hs[levels];
    //-----------actual computation starts-----------
    printf("size = %d, outputSize = %d, levels = %d\n", size, outputSize, levels);
    // pyramid for the input image: Ga
    gaussian_pyramid(Ia_reorder, size, levels, Ga, wa, ha, blur);
    // pyramid for the synthesized image: Gs
    gaussian_pyramid(Is, outputSize, levels, Gs, ws, hs, blur);
    
    free(Is);

    // 3) synthesize from top level down
    //actual computation
    for (int L = levels-1; L >= 0; L--) {
        printf("Level %d (%dx%d)…\n", L, ws[L], hs[L]); //future opt: w/o printing will be faster
        
        // Inline precompute_Na_neighborhood() in texture_synthesis(), and replce `W` with `wa[L]` 
        //in opt2 or 3: def precompute_Na_neighborhood: also removed unnecessary parameters `xs` and `ys`, and removed assignment to `Na` of `build_neighborhood` return value
        int H = ha[L];
        int Wa = wa[L];
        #ifdef OPCOUNT
            read_count += 4*sizeof(int);
        #endif
        for (int x = 0; x < H; x++) {
            for (int y = 0; y < Wa; y++) {
                #ifdef OPCOUNT
                    op_count += 3; 
                    iadd_count += 1;
                    scal_iadd += 1; 
                    imul_count += 2;

                    text_synth_op_count += 3; 
                    scal_op_count += 3; 
                    scal_iadd += 1; 
                    scal_imul += 2; 
                #endif
                build_neighborhood(Ga, wa, ha, levels, L, x, y, &Na[(x*H+y)*63]);
            }
        }

        int ws_real = ws[L];
        int wa_real = wa[L];
        #ifdef OPCOUNT
            read_count += 2*sizeof(int);
        #endif
        int offset_s = ws_real * ws_real;
        int offset_s2 = offset_s * 2;
        int offset_a = wa_real * wa_real;
        int offset_a2 = offset_a * 2;
        #ifdef OPCOUNT
            op_count += 4;
            imul_count += 4;

            text_synth_op_count += 4; 
            scal_op_count += 4; 
            scal_imul += 4; 
        #endif
        for (int xs = 0; xs < hs[L]; xs++) {
            #ifdef OPCOUNT
                read_count += sizeof(int);
            #endif
            for (int ys = 0; ys < ws[L]; ys++) {
                #ifdef OPCOUNT
                    read_count += sizeof(int);
                #endif
                // Inline find_best_match:
                /* Find the best‐matching pixel in Ga (original pyramid) for
                neighborhood at (xs,ys) in synthesized pyramid Gs at level L. */
                // build target neighborhood Ns
                int Ns[63];
                int nNs = build_neighborhood(Gs, ws, hs, levels, L, xs, ys, Ns);
                
                int bestC=INT_MAX;  
                int bx = 0, by = 0;

                // actual computation
                for (int x = 0; x < H; x++) {
                    for (int y = 0; y < Wa; y++) {
                        // double C = match_neighborhood(&Na[(x*H+y)*21*3], Ns, nNs);
                        
                        // Inline Sum of squared differences between two neighborhoods Na, Ns of length n
                        // Na and Ns are 2D arrays of size n*channels, where n is the number of neighbors.            
                        int *pNa = &Na[(x*H+y)*63];

                        // -----------------------------------------------------
                        // Vectorized sum of squared differences
                        __m128i C_vec = _mm_setzero_si128();
                        #ifdef OPCOUNT
                            op_count += 4; // _mm256_setzero_pd() // TODO
                            iother_vec_count += 4; 

                            text_synth_op_count += 4; 
                            vect_op_count += 4; 

                            vec_3 += 1; 
                        #endif
                        int cnt = 0;
                        __m128i d0_vec;
                        __m128i d1_vec;
                        __m128i d2_vec;
                        // for (int i = 0; i < nNs / 4; i += 4) {
                        for (int i = 0; i < nNs - 3; i += 4) {
                            __m128i pNa_vec = _mm_loadu_si128((__m128i*)&pNa[i]);
                            __m128i Ns_vec = _mm_load_si128((__m128i*)&Ns[i]);
                            d0_vec = _mm_sub_epi32(pNa_vec, Ns_vec);
                            C_vec = _mm_add_epi32(C_vec, _mm_mullo_epi32(d0_vec,d0_vec));

                            pNa_vec = _mm_loadu_si128((__m128i*)&pNa[21 + i]);
                            Ns_vec = _mm_load_si128((__m128i*)&Ns[21 + i]);
                            d1_vec = _mm_sub_epi32(pNa_vec, Ns_vec);                         
                            C_vec = _mm_add_epi32(C_vec, _mm_mullo_epi32(d1_vec,d1_vec));

                            pNa_vec = _mm_loadu_si128((__m128i*)&pNa[42 + i]);
                            Ns_vec = _mm_load_si128((__m128i*)&Ns[42 + i]);
                            d2_vec = _mm_sub_epi32(pNa_vec, Ns_vec);
                            C_vec = _mm_add_epi32(C_vec, _mm_mullo_epi32(d2_vec,d2_vec));

                            cnt += 4;
                            #ifdef OPCOUNT
                                // for _mm_load[u]_si128()
                                op_count += 6 * 4;
                                iother_vec_count += 6 * 4;
                                vec_3 += 6; 
                                // for _mm_sub_epi32()
                                op_count += 3 * 4;
                                iadd_count += 3 * 4;
                                vec_3 += 3; 
                                // for _mm_mullo_epi32()
                                op_count += 3 * 4;
                                imul_count += 3 * 4;
                                vec_1 += 3; 
                                // for _mm_add_epi32()
                                op_count += 3 * 4;
                                iadd_count += 3 * 4;
                                vec_3 += 3; 
                                // for cnt += 4
                                op_count += 1;
                                iadd_count += 1;
                                scal_iadd += 1; 

                                text_synth_op_count += 6*4 + 3*(3*4) + 1;
                                vect_op_count += 6*4 + 3*(3*4);
                                scal_op_count += 1; 

                                read_count += 6*(4*sizeof(int));
                            #endif
                        }
                        // Horizontal add to get the final C value
                        int C = _mm_extract_epi32(C_vec,0); 
                        C += _mm_extract_epi32(C_vec,1); 
                        C += _mm_extract_epi32(C_vec,2); 
                        C += _mm_extract_epi32(C_vec,3); 
                        #ifdef OPCOUNT
                            op_count += 4 * 1; // for 4 * _mm_extract_epi32() -- extract 1 elem
                            iother_vec_count += 4 * 1;

                            text_synth_op_count += 4 * 1; 
                            vect_op_count += 4 * 1; 
                            vec_1 += 4; 
                        #endif
                        // -----------------------------------------------------

                        // Handle the remaining neighbors (if nNs is not a multiple of 4)
                        for (int i = cnt; i < nNs; i++) {
                            int d0 = pNa[i]      - Ns[i];
                            int d1 = pNa[21 + i] - Ns[21 + i];
                            int d2 = pNa[42 + i] - Ns[42 + i];
                            C += d0*d0 + d1*d1 + d2*d2;
                            #ifdef OPCOUNT
                                op_count += 3 + 6;  // without index calc
                                iadd_count += 3 + 3;
                                imul_count += 3;

                                text_synth_op_count += 3 + 6;
                                scal_op_count += 3 + 6; 
                                scal_iadd += 3 + 3; 
                                scal_imul += 3; 

                                read_count += 6*sizeof(int);
                            #endif
                        }
                
                        #ifdef OPCOUNT
                            op_count += 1; // comparison
                            icmp_count += 1;

                            text_synth_op_count += 1; 
                            scal_op_count += 1; 
                        #endif
                        if (C < bestC) {
                            bestC = C;
                            bx = x; by = y;
                        }
                    }
                }
                
                // Unroll by CHANNELS then do scalar replacement:
                int base_s = PIXEL_TO_IDX(xs, ys, ws_real);
                int base_a = PIXEL_TO_IDX(bx, by, wa_real);
                #ifdef OPCOUNT
                    op_count += 2*2; // 2 for PIXEL_TO_IDX
                    iadd_count += 2;
                    imul_count += 2;

                    text_synth_op_count += 2*2; 
                    scal_op_count += 2*2; 
                    scal_iadd += 2; 
                    scal_imul += 2; 
                #endif
                int r0 = Ga[L][base_a];
                int r1 = Ga[L][offset_a + base_a];
                int r2 = Ga[L][offset_a2 + base_a];
                #ifdef OPCOUNT
                    read_count += 3*sizeof(int);
                #endif
                Gs[L][base_s] = r0;
                Gs[L][offset_s + base_s] = r1;
                Gs[L][offset_s2 + base_s] = r2;
            }
        }
    }
    free(blur);

    //-----------actual computation ends-----------

    // the final synthesized image is Gs[0]
    // int *out = Gs[0];
    int *out = alloc_int_buf(outputSize, outputSize, CHANNELS);
    int ws_real = ws[0];
    int offset0 = ws_real * ws_real;
    int offset0_2 = offset0 * 2;
    #ifdef OPCOUNT
        op_count += 2;
        imul_count += 2;

        text_synth_op_count += 2; 
        scal_op_count += 2; 
        scal_imul += 2; 

        read_count += sizeof(int);
    #endif
    for (int i = 0;i < outputSize; i++) {
        for (int j = 0; j < outputSize; j++) {
            int idx_out = PIXEL_TO_IDX_ORI(i, j, outputSize, 0);
            int idx_in = PIXEL_TO_IDX(i, j, ws_real);
            out[idx_out] = Gs[0][idx_in];
            out[idx_out + 1] = Gs[0][offset0 + idx_in];
            out[idx_out + 2] = Gs[0][offset0_2 + idx_in];
            #ifdef OPCOUNT
                op_count += 2 * 2; // 2 for PIXEL_TO_IDX_ORI
                iadd_count += 2;
                imul_count += 2;

                text_synth_op_count += 2*2; 
                scal_op_count += 2*2; 
                scal_iadd += 2; 
                scal_imul += 2; 

                read_count += 3*sizeof(int);
            #endif
        }
    }


    #ifdef OPCOUNT
    printf("op_count: %lu\n", op_count);
    printf("prep: %lu\n", prep);
    printf("gaussian_op_count: %lu\n", gaussian_op_count);
    printf("bnbh_op_count: %lu\n", bnbh_op_count);
    printf("text_synth_op_count: %lu\n", text_synth_op_count);
    printf("---------------------------------------------\n");
    printf("CHECK: %lu\n", op_count - prep - gaussian_op_count - bnbh_op_count - text_synth_op_count);
    printf("---------------------------------------------\n");
    printf("vect_op_count: %lu\n", vect_op_count);
    printf("scal_op_count: %lu\n", scal_op_count);
    printf("---------------------------------------------\n");
    printf("CHECK: %lu\n", op_count - vect_op_count - scal_op_count);
    printf("---------------------------------------------\n");

    #endif


    // free other levels
    for (int i = 1; i < levels; i++) {
        free(Ga[i]);
        free(Gs[i]);
    }
    /*future opt: 
    remove `int *out = Gs[0];`
    and return `Gs[0]` directly
    */
    free(Na);
    free(Ia_reorder);
    free(noise_path);
    return out;
}

