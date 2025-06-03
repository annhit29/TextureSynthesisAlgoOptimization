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

#ifdef OPCOUNT
    unsigned long op_count; 
#endif

#define PIXEL_TO_IDX(x, y, size, c) ((x * size + y) * CHANNELS + c)

// 5×5 Gaussian kernel normalized by 1/256
//opt_8 change: use int instead of double for kernel
static const int kernel_int[5][5] = {
    { 1,  4,  6,  4, 1 },
    { 4, 16, 24, 16, 4 },
    { 6, 24, 36, 24, 6 },
    { 4, 16, 24, 16, 4 },
    { 1,  4,  6,  4, 1 }
};
//opt_8 change: single reciprocal, a constant for "1/256"
static const double inv256 = 1.0 / 256.0;

__m256i kernel_vec[10];
__m256d inv256_vec; 

void initialize_kernel_vec() {
    int kernel_ext[5][16]; 
    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < 5; j++) {
            kernel_ext[i][j*3]   = kernel_int[i][j]; 
            kernel_ext[i][j*3+1] = kernel_int[i][j]; 
            kernel_ext[i][j*3+2] = kernel_int[i][j]; 
        }
        kernel_ext[i][15] = 0; 
    }

    for (int i = 0; i < 5; i++) {
        kernel_vec[2*i]   = _mm256_set_epi32(kernel_ext[i][7], kernel_ext[i][6], kernel_ext[i][5], kernel_ext[i][4], kernel_ext[i][3], kernel_ext[i][2], kernel_ext[i][1], kernel_ext[i][0]);
        kernel_vec[2*i+1] = _mm256_set_epi32(kernel_ext[i][15], kernel_ext[i][14], kernel_ext[i][13], kernel_ext[i][12], kernel_ext[i][11], kernel_ext[i][10], kernel_ext[i][9], kernel_ext[i][8]);

        // kernel_vec[2*i] = _mm256_load_epi32(kernel_ptr + 16*i); 
        // kernel_vec[2*i+1] = _mm256_load_epi32(kernel_ptr + 16*i +8);
    }

    inv256_vec = _mm256_set1_pd(inv256); 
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
    return PIXEL_TO_IDX(x, y, size, c);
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
    
    // Build subsequent levels by blur→downsample
    int *current = pyr[0];
    int cw = size, ch = size;

    // actual computation
    for (int L = 1; L < levels; L++) {
        // 1) Blur with scalar replacement across channels

        int i = 0;
        for (; i < 2; i++) {
            // TOP 2 ROWS --> non-vectorized code
            for (int j = 0; j < cw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                //opt_8 change: use int instead of double for sum variables
                int sum0 = 0, sum1 = 0, sum2 = 0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw, 0);
                        //opt_8 change: use the precomputed kernel_int
                        int kval = kernel_int[ki][kj];
                        //opt_8: change from double to unsigned char (not even int). sizeof(unsigned char) = 1 byte, so it is ranged from 0 to 255.
                        //We use `unsigned char` because the input is in 0-255 range => avoid negative values && reduce memory usage (fewer bytes loaded)
                        unsigned char p0 = current[base];
                        unsigned char p1 = current[base + 1];
                        unsigned char p2 = current[base + 2];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                //opt_8 change: multiply by the value of "1/256" instead of dividing by "256"
                blur[out_base] = sum0 * inv256; //remove "+ 0"
                blur[out_base + 1] = sum1 * inv256;
                blur[out_base + 2] = sum2 * inv256;
                #ifdef OPCOUNT
                    op_count += 4 + 3; // 4 for PIXEL_TO_IDX
                #endif 
            }
        }
        for (; i < ch - 2; i++) {
            int j = 0;
            for (; j < 2; j++) {
                // unroll by CHANNELS then do scalar replacement:
                //opt_8 change: use int instead of double for sum variables
                int sum0 = 0, sum1 = 0, sum2 = 0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw, 0);
                        //opt_8 change: use the precomputed kernel_int
                        int kval = kernel_int[ki][kj];
                        //opt_8: change from double to unsigned char (not even int). sizeof(unsigned char) = 1 byte, so it is ranged from 0 to 255.
                        //We use `unsigned char` because the input is in 0-255 range => avoid negative values && reduce memory usage (fewer bytes loaded)
                        unsigned char p0 = current[base];
                        unsigned char p1 = current[base + 1];
                        unsigned char p2 = current[base + 2];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                //opt_8 change: multiply by the value of "1/256" instead of dividing by "256"
                blur[out_base] = sum0 * inv256; //remove "+ 0"
                blur[out_base + 1] = sum1 * inv256;
                blur[out_base + 2] = sum2 * inv256;
                #ifdef OPCOUNT
                    op_count += 4 + 3; // 4 for PIXEL_TO_IDX
                #endif 
            }
            // VECTORIZATION --------------------------------------------
            for (; j < cw - 2; j++) {
                // Middle --> vectorize
                // TODO

                // unroll by CHANNELS then do scalar replacement:
                //opt_8 change: use int instead of double for sum variables
                int sum0 = 0, sum1 = 0, sum2 = 0;
                __m256i sum0_vec = _mm256_setzero_si256();
                __m256i sum1_vec = _mm256_setzero_si256(); 
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    int ii = (i + ki - 2 + ch) % ch;

                    int jj_0 = (j - 2 + cw) % cw;
                    int jj_1 = (j - 1 + cw) % cw;
                    int jj_2 = (j + 0 + cw) % cw;
                    int jj_3 = (j + 1 + cw) % cw;
                    int jj_4 = (j + 2 + cw) % cw;

                    int base_0 = PIXEL_TO_IDX(ii, jj_0, cw, 0);
                    int base_1 = PIXEL_TO_IDX(ii, jj_1, cw, 0);
                    int base_2 = PIXEL_TO_IDX(ii, jj_2, cw, 0);
                    int base_3 = PIXEL_TO_IDX(ii, jj_3, cw, 0);
                    int base_4 = PIXEL_TO_IDX(ii, jj_4, cw, 0);

                    int kval_0 = kernel_int[ki][0];
                    int kval_1 = kernel_int[ki][1];
                    int kval_2 = kernel_int[ki][2];
                    int kval_3 = kernel_int[ki][3];
                    int kval_4 = kernel_int[ki][4];
                    __m256i kval_vec0 = kernel_vec[2*ki]; 
                    __m256i kval_vec1 = kernel_vec[2*ki+1]; 
                    
                    
                    // vec1
                    __m256i vec0 = _mm256_load_si256((__m256i*) &current[base_0]); 
                    unsigned char p0_0 = current[base_0];
                    unsigned char p1_0 = current[base_0 + 1];
                    unsigned char p2_0 = current[base_0 + 2];
                    unsigned char p0_1 = current[base_1];
                    unsigned char p1_1 = current[base_1 + 1];
                    unsigned char p2_1 = current[base_1 + 2];
                    unsigned char p0_2 = current[base_2];
                    unsigned char p1_2 = current[base_2 + 1];
                    // vec2
                    __m256i vec1 = _mm256_load_si256((__m256i*) &current[base_0 + 8]); 
                    unsigned char p2_2 = current[base_2 + 2];
                    unsigned char p0_3 = current[base_3];
                    unsigned char p1_3 = current[base_3 + 1];
                    unsigned char p2_3 = current[base_3 + 2];
                    unsigned char p0_4 = current[base_4];
                    unsigned char p1_4 = current[base_4 + 1];
                    unsigned char p2_4 = current[base_4 + 2];
                    // unused elem 

                    // vec1
                    sum0_vec = _mm256_add_epi32(_mm256_mul_epi32(vec0, kval_vec0), sum0_vec); 
                    sum0 += kval_0 * p0_0;
                    sum1 += kval_0 * p1_0;
                    sum2 += kval_0 * p2_0;
                    sum0 += kval_1 * p0_1;
                    sum1 += kval_1 * p1_1;
                    sum2 += kval_1 * p2_1;
                    sum0 += kval_2 * p0_2;
                    sum1 += kval_2 * p1_2;
                    // vec2
                    sum0_vec = _mm256_add_epi32(_mm256_mul_epi32(vec1, kval_vec1), sum1_vec); 
                    sum2 += kval_2 * p2_2;
                    sum0 += kval_3 * p0_3;
                    sum1 += kval_3 * p1_3;
                    sum2 += kval_3 * p2_3;
                    sum0 += kval_4 * p0_4;
                    sum1 += kval_4 * p1_4;
                    sum2 += kval_4 * p2_4;
                    // unused elem 

                    #ifdef OPCOUNT
                        op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                    #endif 

                    // for (int kj = 2; kj < 5; kj++) {
                    //     int ii = (i + ki - 2 + ch) % ch;
                    //     int jj = (j + kj - 2 + cw) % cw;
                    //     int base = PIXEL_TO_IDX(ii, jj, cw, 0);
                    //     //opt_8 change: use the precomputed kernel_int
                    //     int kval = kernel_int[ki][kj];
                    //     //opt_8: change from double to unsigned char (not even int). sizeof(unsigned char) = 1 byte, so it is ranged from 0 to 255.
                    //     //We use `unsigned char` because the input is in 0-255 range => avoid negative values && reduce memory usage (fewer bytes loaded)
                    //     unsigned char p0 = current[base];
                    //     unsigned char p1 = current[base + 1];
                    //     unsigned char p2 = current[base + 2];
                    //     sum0 += kval * p0;
                    //     sum1 += kval * p1;
                    //     sum2 += kval * p2;
                    //     #ifdef OPCOUNT
                    //         op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                    //     #endif 
                    // }
                }
                // int vector --> 8 elements, double vector --> 4 elements --> MISMATCH!!!
                __m256d sum0_inv = _mm256_mul_pd((sum0_vec), inv256_vec); 
                __m256d sum1_inv = _mm256_mul_pd((sum1_vec), inv256_vec); 
                int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                //opt_8 change: multiply by the value of "1/256" instead of dividing by "256"
                blur[out_base] = sum0 * inv256; //remove "+ 0"
                blur[out_base + 1] = sum1 * inv256;
                blur[out_base + 2] = sum2 * inv256;
                #ifdef OPCOUNT
                    op_count += 4 + 3; // 4 for PIXEL_TO_IDX
                #endif
            }
            // VECTORIZATION END ----------------------------------------
            for (; j < cw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                //opt_8 change: use int instead of double for sum variables
                int sum0 = 0, sum1 = 0, sum2 = 0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw, 0);
                        //opt_8 change: use the precomputed kernel_int
                        int kval = kernel_int[ki][kj];
                        //opt_8: change from double to unsigned char (not even int). sizeof(unsigned char) = 1 byte, so it is ranged from 0 to 255.
                        //We use `unsigned char` because the input is in 0-255 range => avoid negative values && reduce memory usage (fewer bytes loaded)
                        unsigned char p0 = current[base];
                        unsigned char p1 = current[base + 1];
                        unsigned char p2 = current[base + 2];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                //opt_8 change: multiply by the value of "1/256" instead of dividing by "256"
                blur[out_base] = sum0 * inv256; //remove "+ 0"
                blur[out_base + 1] = sum1 * inv256;
                blur[out_base + 2] = sum2 * inv256;
                #ifdef OPCOUNT
                    op_count += 4 + 3; // 4 for PIXEL_TO_IDX
                #endif 
            }
        }

        for (; i < ch; i++) {
                        for (int j = 0; j < cw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                //opt_8 change: use int instead of double for sum variables
                int sum0 = 0, sum1 = 0, sum2 = 0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw, 0);
                        //opt_8 change: use the precomputed kernel_int
                        int kval = kernel_int[ki][kj];
                        //opt_8: change from double to unsigned char (not even int). sizeof(unsigned char) = 1 byte, so it is ranged from 0 to 255.
                        //We use `unsigned char` because the input is in 0-255 range => avoid negative values && reduce memory usage (fewer bytes loaded)
                        unsigned char p0 = current[base];
                        unsigned char p1 = current[base + 1];
                        unsigned char p2 = current[base + 2];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                //opt_8 change: multiply by the value of "1/256" instead of dividing by "256"
                blur[out_base] = sum0 * inv256; //remove "+ 0"
                blur[out_base + 1] = sum1 * inv256;
                blur[out_base + 2] = sum2 * inv256;
                #ifdef OPCOUNT
                    op_count += 4 + 3; // 4 for PIXEL_TO_IDX
                #endif 
            }

        }



        // ---------------------------------------------------------------
        // 2) Downsample with scalar replacement
        int nw = cw >> 1, nh = ch >> 1;
        #ifdef OPCOUNT
            op_count += 2; 
        #endif 
        widths[L] = nw;
        heights[L] = nh;
        int *down = pyr[L];
        for (int i = 0; i < nh; i++) {
            for (int j = 0; j < nw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                int src_base = PIXEL_TO_IDX(2*i, 2*j, cw, 0);
                double b0 = blur[src_base];
                double b1 = blur[src_base + 1];
                double b2 = blur[src_base + 2];
                int dst_base = PIXEL_TO_IDX(i, j, nw, 0);
                down[dst_base] = (int)b0;
                down[dst_base + 1] = (int)b1;
                down[dst_base + 2] = (int)b2;
                #ifdef OPCOUNT
                    op_count += 2 * 4; // 4 for PIXEL_TO_IDX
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
    const int neigh_w = 5;
    const int neigh_n = (2*neigh_w) + (neigh_w/2); 

    int h = heights[L], w = widths[L];
    int count = 0;
    int triple_count=0;
    // lower level neighbors
    for (int k = 0; k < neigh_n; k++) { //future opt: replace `neigh_n` with `(2*neigh_w) + (neigh_w/2)` 
        // unroll by CHANNELS then do scalar replacement:
        int xi = (x + neigh[k][0] + h) % h;
        int yj = (y + neigh[k][1] + w) % w;
        int base = PIXEL_TO_IDX(xi, yj, w, 0);
        triple_count=count*3;
        pixels[triple_count] = G[L][base];
        pixels[triple_count+1] = G[L][base+1];
        pixels[triple_count+2] = G[L][base+2];
        #ifdef OPCOUNT
            op_count += (2*3) + (2*2) + 4; // 4 for PIXEL_TO_IDX 
        #endif
        
        count++;
    }
    // upper level neighbors
    if (L < levels-1) {
        int h2 = heights[L+1], w2 = widths[L+1];
        for (int k = 0; k < up_n; k++) {
            // unroll by CHANNELS then do scalar replacement:
            int xi = ((x/2) + up_neigh[k][0] + h2) % h2;
            int yj = ((y/2) + up_neigh[k][1] + w2) % w2;
            int base = PIXEL_TO_IDX(xi, yj, w2, 0);
            triple_count = count*3;
            pixels[triple_count] = G[L+1][base];
            pixels[triple_count+1] = G[L+1][base+1];
            pixels[triple_count+2] = G[L+1][base+2];
            #ifdef OPCOUNT
                op_count += (2*4) + (2*2) + 4; // 4 for PIXEL_TO_IDX 
            #endif

            count++;
        }
    }
    return count;
}

// The main texture‐synthesis routine.
// Ia: input texture (size×size), levels; OUTPUT_SIZE is used for the white‐noise init.
static int *texture_synthesis(int *Ia, int size, int outputSize, int levels) {
    //-----------dynamically allocate all pyramids and buffers-----------
    int *Ga[levels];
    int *Gs[levels];
    // Na buffers: reused for every level. Initialized as the biggest size (level 0).
    // Na[size >> levels][size >> levels][21][channels];
    /*future opt:
    int *Na = alloc_int_buf(size, size, 63);
    for (int i=0;i<levels;i++) {
        int ternary = (i==0? size: size>>i);
        Ga[i]=alloc_int_buf(ternary, ternary, 3);
        int shift = outputSize >> i;
        Gs[i]=alloc_int_buf(shift, shift,3);
    }*/
    int *Na = alloc_int_buf(size, size, 63);

    int isz = size; 
    int osz = outputSize; 
    for (int i = 0; i < levels; i++) {
        Ga[i] = alloc_int_buf(isz, isz, CHANNELS);
        Gs[i] = alloc_int_buf(osz, osz, CHANNELS);
        isz >>= 1; 
        osz >>= 1; 
        #ifdef OPCOUNT
            op_count += 2; 
        #endif
    }

    // precompute offsets for upper neighborhood
    precompute_offsets();
    initialize_kernel_vec(); 
    
    // 1) init white noise of size outputSize
    // int *Is = alloc_int_buf(outputSize, outputSize);
    // srand((unsigned)time(NULL));
    // for (int i = 0; i < outputSize*outputSize; i++)
    //     Is[i] = rand() % 256;
    int *Is = NULL;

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

        /*future opt: define Is immidiately here, without assigning to NULL first:
        int *Is = alloc_int_buf(outputSize, outputSize, 3);
        */
        Is = alloc_int_buf(outputSize, outputSize, CHANNELS);
        for (int i = 0; i < outputSize*outputSize*CHANNELS; i++)
            Is[i] = noise[i];
        stbi_image_free(noise);
    }
    else {
        // generate fresh random noise
        Is = alloc_int_buf(outputSize, outputSize, CHANNELS);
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
    // pyramid for the input image: Ga
    gaussian_pyramid(Ia, size, levels, Ga, wa, ha, blur);
    // pyramid for the synthesized image: Gs
    gaussian_pyramid(Is, outputSize, levels, Gs, ws, hs, blur);
    
    free(Is);

    // 3) synthesize from top level down
    //actual computation
    __m256d C_vec;
    __m256d RgbR_Na; __m256d RgbR_Ns; __m256d RgbR; 
    __m256d GbrG_Na; __m256d GbrG_Ns; __m256d GbrG; 
    __m256d BrgB_Na; __m256d BrgB_Ns; __m256d BrgB;
    __m256d hadd;
    __m128d low; __m128d high; __m128d sum_final;
    for (int L = levels-1; L >= 0; L--) {
        printf("Level %d (%dx%d)…\n", L, ws[L], hs[L]); //future opt: w/o printing will be faster
        
        // Inline precompute_Na_neighborhood() in texture_synthesis(), and replce `W` with `wa[L]` 
        //in opt2 or 3: def precompute_Na_neighborhood: also removed unnecessary parameters `xs` and `ys`, and removed assignment to `Na` of `build_neighborhood` return value
        int H = ha[L];
        int Wa=wa[L];
        for (int x = 0; x < H; x++) {
            for (int y = 0; y < Wa; y++) {
                #ifdef OPCOUNT
                    op_count += 4; 
                #endif
                build_neighborhood(Ga, wa, ha, levels, L, x, y, &Na[(x*H+y)*63]);
            }
        }

        for (int xs = 0; xs < hs[L]; xs++) {
            for (int ys = 0; ys < ws[L]; ys++) {
                // Inline find_best_match:
                /* Find the best‐matching pixel in Ga (original pyramid) for
                neighborhood at (xs,ys) in synthesized pyramid Gs at level L. */
                // build target neighborhood Ns
                int Ns[63]; //future opt: replace `21*3` with `63`
                int nNs = build_neighborhood(Gs, ws, hs, levels, L, xs, ys, Ns);
                
                double bestC=1e300; 
                int bx = 0, by = 0;
                int triple_i = 0;
                int RgbR_offs, GbrG_offs, BrgB_offs;
                // actual computation
                for (int x = 0; x < H; x++) {
                    for (int y = 0; y < Wa; y++) {
                        // double C = match_neighborhood(&Na[(x*H+y)*21*3], Ns, nNs);
                        
                        // Inline Sum of squared differences between two neighborhoods Na, Ns of length n
                        // Na and Ns are 2D arrays of size n*channels, where n is the number of neighbors.            
                        int *pNa = &Na[(x*H+y)*63];

                        double C = 0.0;
                        C_vec = _mm256_setzero_pd();

                        int i = 0; 
                        for (; i < nNs-3; i+=4) {
                            RgbR_offs = i*3; // idx of pixel 0
                            GbrG_offs = RgbR_offs + 4; // idx of pixel 1
                            BrgB_offs = RgbR_offs + 8; // idx of pixel 2

                            // LOAD ----
                            // RgbR
                            // if(y >= 3) {
                            //     RgbR_Na = _mm256_cvtepi32_pd(_mm_load_si128(
                            //         (__m128i*)&pNa[i*3]));

                            // }
                            //     printf("i = %d < %d\n", i, nNs-3); 
                            //     printf("Na: %p, Ns: %p\n", &pNa[i*3], &Ns[i * 3]);
                            //     printf("hello, (x,y) = (%d,%d) i*3 = %d\n", x, y, i*3);

                            RgbR_Na = _mm256_cvtepi32_pd(_mm_loadu_si128(
                                (__m128i*)&pNa[RgbR_offs]));
                            RgbR_Ns = _mm256_cvtepi32_pd(_mm_load_si128(
                                (__m128i*)( &Ns[RgbR_offs])));
                            // GbrG
                            GbrG_Na = _mm256_cvtepi32_pd(_mm_loadu_si128(
                                (__m128i*)(&pNa[GbrG_offs])));
                            GbrG_Ns = _mm256_cvtepi32_pd(_mm_load_si128(
                                (__m128i*)( &Ns[GbrG_offs])));
                            // BrgB
                            BrgB_Na = _mm256_cvtepi32_pd(_mm_loadu_si128(
                                (__m128i*)(&pNa[BrgB_offs])));
                            BrgB_Ns = _mm256_cvtepi32_pd(_mm_load_si128(
                                (__m128i*)( &Ns[BrgB_offs])));

                            // COMPUTE ----
                            // RgbR
                            RgbR = _mm256_sub_pd(RgbR_Na, RgbR_Ns); 
                            C_vec = _mm256_fmadd_pd(RgbR, RgbR, C_vec); 
                            // GbrG
                            GbrG = _mm256_sub_pd(GbrG_Na, GbrG_Ns); 
                            C_vec = _mm256_fmadd_pd(GbrG, GbrG, C_vec); 
                            // BrgB
                            BrgB = _mm256_sub_pd(BrgB_Na, BrgB_Ns); 
                            C_vec = _mm256_fmadd_pd(BrgB, BrgB, C_vec); 
                        }
                        hadd = _mm256_hadd_pd(C_vec, C_vec);
                        low = _mm256_castpd256_pd128(hadd);
                        high = _mm256_extractf128_pd(hadd, 1);
                        sum_final = _mm_add_pd(low, high);
                        C = _mm_cvtsd_f64(sum_final);
                        // C += C_0 + C_1 + C_2 + C_3;

                        for (; i < nNs; i++) {

                            triple_i = i*3;
                            // unroll by CHANNELS then do scalar replacement:
                            double d0 = pNa[triple_i] - Ns[triple_i];
                            double d1 = pNa[triple_i + 1] - Ns[triple_i+ 1];
                            double d2 = pNa[triple_i + 2] - Ns[triple_i + 2];
                            C += d0*d0 + d1*d1 + d2*d2;
                            #ifdef OPCOUNT
                                op_count += 3 + 6; // without index calc
                            #endif
                        }
                
                        #ifdef OPCOUNT
                            op_count += 1; // comparison
                        #endif
                        if (C < bestC) {
                            bestC = C;
                            bx = x; by = y;
                        }
                    }
                }

                
                // Unroll by CHANNELS then do scalar replacement:
                int dst_base = PIXEL_TO_IDX(xs, ys, ws[L], 0);
                int src_base = PIXEL_TO_IDX(bx, by, wa[L], 0);
                #ifdef OPCOUNT
                    op_count += 2*4; // 4 for PIXEL_TO_IDX
                #endif
                int r0 = Ga[L][src_base];
                int r1 = Ga[L][src_base + 1];
                int r2 = Ga[L][src_base + 2];
                Gs[L][dst_base] = r0;
                Gs[L][dst_base + 1] = r1;
                Gs[L][dst_base + 2] = r2;
            }
        }
    }
    free(blur);

    //-----------actual computation ends-----------

    // the final synthesized image is Gs[0]
    int *out = Gs[0];

    // free other levels
    for (int i = 1; i < levels; i++) {
        free(Ga[i]);
        free(Gs[i]);
    }
    /*future opt: 
    remove `int *out = Gs[0];`
    and return `Gs[0]` directly
    */
    return out;
}
