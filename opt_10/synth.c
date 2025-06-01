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
#define CHANNELS_3     3    // number of channels in the image
#define CHANNELS       4    // number of channels in the image (3 + dummy X channel)

#ifdef OPCOUNT
    unsigned long op_count; 
#endif

// Macro to compute the flat index of channel c (0 1 2 3) at pixel (x,y) in a size×size image:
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
        for (int i = 0; i < ch; i++) {
            for (int j = 0; j < cw; j++) {
                // Accumulate convolution result in a 256-bit register (two pixels, 8 lanes):
                __m256i acc = _mm256_setzero_si256();
                // unroll by CHANNELS then do scalar replacement:
                //opt_8 change: use int instead of double for sum variables
                // int sum0 = 0, sum1 = 0, sum2 = 0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw, 0);
                        
                        // Load one pixel = 4 × int32 → 128-bit:
                        __m128i pix128 = _mm_loadu_si128(
                            (const __m128i*)(current + base)
                        );
                        // Broadcast to both halves of a 256-bit register:
                        __m256i pix256 = _mm256_broadcastsi128_si256(pix128);

                        // Broadcast the scalar kernel weight to all 8 lanes:
                        __m256i kval256 = _mm256_set1_epi32(kernel_int[ki][kj]);

                        // Multiply and accumulate:
                        __m256i prod = _mm256_mullo_epi32(pix256, kval256);
                        acc = _mm256_add_epi32(acc, prod);

                        /*//opt_8 change: use the precomputed kernel_int
                        int kval = kernel_int[ki][kj];
                        //opt_8: change from double to unsigned char (not even int). sizeof(unsigned char) = 1 byte, so it is ranged from 0 to 255.
                        //We use `unsigned char` because the input is in 0-255 range => avoid negative values && reduce memory usage (fewer bytes loaded)
                        unsigned char p0 = current[base];
                        unsigned char p1 = current[base + 1];
                        unsigned char p2 = current[base + 2];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;*/
                        #ifdef OPCOUNT
                            op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                        #endif 
                    }
                }
                // Extract the low 128 bits of 'acc' (lanes 0..3) as int32 sums:
                __m128i acc_lo = _mm256_castsi256_si128(acc);
                double dr = ((double)_mm_extract_epi32(acc_lo, 0)) * inv256;
                double dg = ((double)_mm_extract_epi32(acc_lo, 1)) * inv256;
                double db = ((double)_mm_extract_epi32(acc_lo, 2)) * inv256;
                double dx = ((double)_mm_extract_epi32(acc_lo, 3)) * inv256;

                int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                blur[out_base] = dr;
                blur[out_base + 1] = dg;
                blur[out_base + 2] = db;
                blur[out_base + 3] = dx;
                
                /*int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                //opt_8 change: multiply by the value of "1/256" instead of dividing by "256"
                blur[out_base] = sum0 * inv256; //remove "+ 0"
                blur[out_base + 1] = sum1 * inv256;
                blur[out_base + 2] = sum2 * inv256;*/
                #ifdef OPCOUNT
                    op_count += 4 + 3; // 4 for PIXEL_TO_IDX
                #endif 
            }
        }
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
                double b3 = blur[src_base + 3]; // dummy X
                int dst_base = PIXEL_TO_IDX(i, j, nw, 0);
                down[dst_base] = (int)b0;
                down[dst_base + 1] = (int)b1;
                down[dst_base + 2] = (int)b2;
                down[dst_base + 3] = (int)b3; // dummy X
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
    int **G, int *widths, int *heights, int levels, int L, int x, int y, 
    int *pixels //space for 84 integers (21 neighbors * 4 channels = 84)
) {
    const int neigh_w = 5;
    const int neigh_n = (2*neigh_w) + (neigh_w/2); 

    int h = heights[L], w = widths[L];
    int count = 0;
    int quadruple_count = 0; // for 4 channels
    // (1) Lower‐level neighbors (5×5 window, excluding the center‐right half)
    for (int k = 0; k < neigh_n; k++) { 
        // unroll by CHANNELS then do scalar replacement:
        int xi = (x + neigh[k][0] + h) % h;
        int yj = (y + neigh[k][1] + w) % w;
        int base = PIXEL_TO_IDX(xi, yj, w, 0);
        quadruple_count=count*4;
        pixels[quadruple_count] = G[L][base];
        pixels[quadruple_count+1] = G[L][base+1];
        pixels[quadruple_count+2] = G[L][base+2]; 
        pixels[quadruple_count+3] = G[L][base+3]; // dummy X
        #ifdef OPCOUNT
            op_count += (2*3) + (2*2) + 4; // 4 for PIXEL_TO_IDX 
        #endif
        
        count++;
    }
    // (2) Upper‐level neighbors (3×3 around (x/2, y/2))
    if (L < levels-1) {
        int h2 = heights[L+1], w2 = widths[L+1];
        for (int k = 0; k < up_n; k++) {
            // unroll by CHANNELS then do scalar replacement:
            int xi = ((x/2) + up_neigh[k][0] + h2) % h2;
            int yj = ((y/2) + up_neigh[k][1] + w2) % w2;
            int base = PIXEL_TO_IDX(xi, yj, w2, 0);
            quadruple_count = count*4;
            pixels[quadruple_count] = G[L+1][base];
            pixels[quadruple_count+1] = G[L+1][base+1];
            pixels[quadruple_count+2] = G[L+1][base+2];
            pixels[quadruple_count+3] = G[L+1][base+3]; // dummy X
            #ifdef OPCOUNT
                op_count += (2*4) + (2*2) + 4; // 4 for PIXEL_TO_IDX 
            #endif

            count++;
        }
    }
    return count;
}

// The main texture‐synthesis routine.
/*

// Ia3: a 3-channel input texture (size×size), levels; OUTPUT_SIZE is used for the white‐noise init.
*/
static int *texture_synthesis(int *Ia3, int size, int outputSize, int levels) {
    // 1. Copy the 3‐channel input Ia3 into a new 4‐channel buffer Ia4:
    int *Ia4 = malloc(sizeof(int) * size * size * CHANNELS);
    if (!Ia4) { perror("malloc Ia4"); exit(1); }
    for (int i = 0; i < size; i++) {
        for (int j = 0; j < size; j++) {
            int in3_idx = (i * size + j) * 3;
            int out4_idx = PIXEL_TO_IDX(i, j, size, 0);
            Ia4[out4_idx] = Ia3[in3_idx]; // R
            Ia4[out4_idx + 1] = Ia3[in3_idx + 1]; // G
            Ia4[out4_idx + 2] = Ia3[in3_idx + 2]; // B
            Ia4[out4_idx + 3] = 0; // X (dummy channel)
        }
    }

    //-----------dynamically allocate all pyramids and buffers-----------
    // 2. Allocate Ga and Gs pyramids, each level storing 4 channels per pixel:
    int *Ga[levels];
    int *Gs[levels];
    // Na buffers: reused for every level. Initialized as the biggest size (level 0).
    int *Na = alloc_int_buf(size, size, 84); //21 neighbors * 4 channels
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
    
    // 1) init white noise of size outputSize
    // int *Is = alloc_int_buf(outputSize, outputSize);
    // srand((unsigned)time(NULL));
    // for (int i = 0; i < outputSize*outputSize; i++)
    //     Is[i] = rand() % 256;
    int *Is = NULL;

    char *noise_path = malloc(strlen("../inputs/initial_noise256.jpg")+1);
    strcpy(noise_path, "../inputs/initial_noise");
    sprintf(noise_path, "../inputs/initial_noise%d.jpg", outputSize);
    if (file_exists(noise_path)) {
        // load the fixed noise as a 3-channel buffer but not 4-channel
        int w0, h0, c0;
        unsigned char *noise = stbi_load(noise_path, &w0, &h0, &c0, CHANNELS_3);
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
        Is = alloc_int_buf(outputSize, outputSize, CHANNELS_3);
        for (int i = 0; i < outputSize*outputSize*CHANNELS_3; i++)
            Is[i] = noise[i];
        stbi_image_free(noise);
    }
    else {
        // generate fresh random noise
        Is = alloc_int_buf(outputSize, outputSize, CHANNELS_3);
        srand((unsigned)time(NULL));
        for (int i = 0; i < outputSize*outputSize*CHANNELS_3; i++)
            Is[i] = rand() % 256;
    }

    //3.
    //since outputSize > size, allocate a larger buffer  that is big enough for both pyramids.
    double *blur = malloc(sizeof(double) * outputSize * outputSize * CHANNELS);
    if (!blur) { perror("malloc"); exit(1); }

    // 2) make pyramids
    int wa[levels], ha[levels];
    int ws[levels], hs[levels];
    //-----------actual computation starts-----------
    // pyramid for the input image: Ga
    gaussian_pyramid(Ia4, size, levels, Ga, wa, ha, blur);

    // Pyramid for the synthesized white‐noise image:    
    // First, build a random (or fixed) noise buffer Is4 of size outputSize×outputSize×4:
    // Instead of always using brand‐new random noise, check if we loaded a 3-ch “Is” from file.
    // If so, we must copy that 3-ch data into a 4-ch buffer (R,G,B,0).
    int *Is4 = alloc_int_buf(outputSize, outputSize, 4);
    if (Is != NULL) {
        // We had loaded “Is” from stbi_load(noise_path).  Copy each 3-byte pixel → 4-int (R,G,B,0).
        for (int i = 0; i < outputSize * outputSize; i++) {
            Is4[i*4] = Is[i*3]; // R
            Is4[i*4 + 1] = Is[i*3 + 1]; // G
            Is4[i*4 + 2] = Is[i*3 + 2]; // B
            Is4[i*4 + 3] = 0; // dummy X
        }
    } else {
        // No file existed, so fall back to random noise as before:
        srand((unsigned)time(NULL));
        for (int i = 0; i < outputSize * outputSize; i++) {
            Is4[i*4] = rand() % 256;
            Is4[i*4 + 1] = rand() % 256;
            Is4[i*4 + 2] = rand() % 256;
            Is4[i*4 + 3] = 0;
        }
    }
    // Now build the pyramid on exactly Is4 (which either came from file or random, but matches baseline when file exists):
    gaussian_pyramid(Is4, outputSize, levels, Gs, ws, hs, blur);
    free(Is4);
    // We can now free the old Is (3-ch) if it was allocated:
    if (Is != NULL) free(Is);

    // // pyramid for the synthesized image: Gs
    // gaussian_pyramid(Is, outputSize, levels, Gs, ws, hs, blur);
    
    // free(Is);

    // 3) synthesize from top level down
    //actual computation
    for (int L = levels-1; L >= 0; L--) {
        printf("Level %d (%dx%d)…\n", L, ws[L], hs[L]);
        
        // Inline precompute_Na_neighborhood() in texture_synthesis(), and replce `W` with `wa[L]` 
        //in opt2 or 3: def precompute_Na_neighborhood: also removed unnecessary parameters `xs` and `ys`, and removed assignment to `Na` of `build_neighborhood` return value
        int H = ha[L];
        int Wa=wa[L];
        for (int x = 0; x < H; x++) {
            for (int y = 0; y < Wa; y++) {
                #ifdef OPCOUNT
                    op_count += 4; 
                #endif
                int nAbove = build_neighborhood(Ga, wa, ha, levels, L, x, y, &Na[(x*Wa+y)*84]);
                // ─── Zero‐fill any remaining slots in this 84‐int block ───
                for (int t = nAbove * 4; t < 84; t++) {
                    Na[(x*Wa+y)*84 + t] = 0;
                }
            }
        }

        for (int xs = 0; xs < hs[L]; xs++) {
            for (int ys = 0; ys < ws[L]; ys++) {
                // Inline find_best_match:
                /* Find the best‐matching pixel in Ga (original pyramid) for
                neighborhood at (xs,ys) in synthesized pyramid Gs at level L. */
                // build target neighborhood Ns
                int Ns[84];
                int nNs = build_neighborhood(Gs, ws, hs, levels, L, xs, ys, Ns);
                // ─── Zero‐fill any remaining slots in this Ns[] block ───
                for (int t = nNs * 4; t < 84; t++) {
                    Ns[t] = 0;
                }

                double bestC=1e300; 
                int bx = 0, by = 0;
                // int triple_i = 0;
                // actual computation
                for (int x = 0; x < H; x++) {
                    for (int y = 0; y < Wa; y++) {
                        // double C = match_neighborhood(&Na[(x*H+y)*21*3], Ns, nNs);
                        
                        // Inline Sum of squared differences between two neighborhoods Na, Ns of length n
                        // Na and Ns are 2D arrays of size n*channels, where n is the number of neighbors.            
                        int *pNa = &Na[(x*Wa+y)*84];
                        double C = 0.0;
                        
                        // We'll process nNs × 4 ints in chunks of 8 ints (two pixels) with AVX2:
                        int total_ints = nNs * 4;
                        int chunk_count = (total_ints + 7) / 8;  // ceil division

                        // Mask that zeros out lane 3 and lane 7 in each 8‐lane block:
                        const __m256i mask_rgbx = _mm256_set_epi32(
                             0, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF,
                             0, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF
                        );


                        for (int cc = 0; cc < chunk_count; cc++) {
                            int offset8 = cc * 8;
                            __m256i vNa = _mm256_loadu_si256(
                                (const __m256i*)(pNa + offset8)
                            );
                            __m256i vNs = _mm256_loadu_si256(
                                (const __m256i*)(Ns + offset8)
                            );
                            __m256i diff256 = _mm256_sub_epi32(vNa, vNs);
                            __m256i sq256   = _mm256_mullo_epi32(diff256, diff256);
                            __m256i sq_rgbx = _mm256_and_si256(sq256, mask_rgbx);

                            // Two horizontal adds to reduce 8 lanes → lanes [s0,s1,s2,s3,s0,s1,s2,s3]:
                            __m256i hadd1 = _mm256_hadd_epi32(sq_rgbx, sq_rgbx);
                            __m256i hadd2 = _mm256_hadd_epi32(hadd1, hadd1);
                            int s0 = _mm256_extract_epi32(hadd2, 0);
                            int s1 = _mm256_extract_epi32(hadd2, 4);
                            C += (double)s0 + (double)s1;
                            #ifdef OPCOUNT
                                op_count += 3 + 6; // without index calc
                            #endif
                        }

                        /*for (int i = 0; i < nNs; i++) {
                            triple_i = i*3;
                            // unroll by CHANNELS then do scalar replacement:
                            double d0 = pNa[triple_i] - Ns[triple_i];
                            double d1 = pNa[triple_i + 1] - Ns[triple_i+ 1];
                            double d2 = pNa[triple_i + 2] - Ns[triple_i + 2];
                            C += d0*d0 + d1*d1 + d2*d2;
                            #ifdef OPCOUNT
                                op_count += 3 + 6; // without index calc
                            #endif
                        }*/
                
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
                /*int r0 = Ga[L][src_base];
                int r1 = Ga[L][src_base + 1];
                int r2 = Ga[L][src_base + 2];
                Gs[L][dst_base] = r0;
                Gs[L][dst_base + 1] = r1;
                Gs[L][dst_base + 2] = r2;*/
                __m128i pickPix = _mm_loadu_si128(
                    (const __m128i*)(Ga[L] + src_base)
                );
                _mm_storeu_si128((__m128i*)(Gs[L] + dst_base), pickPix);
            }
        }
    }
    // free other levels
    for (int i = 1; i < levels; i++) {
        free(Ga[i]);
        free(Gs[i]);
    }
    free(blur);
    free(Na);

    //-----------actual computation ends-----------

    // the final synthesized image is Gs[0]
    // (8) Gs[0] is the final 4‐channel output (outputSize×outputSize×4).  Convert to 3‐channel:
    // int *out = Gs[0];
    int *out4 = Gs[0];
    int pixels_out = outputSize * outputSize;
    int *out3 = malloc(sizeof(int) * pixels_out * 3);
    if (!out3) { perror("malloc out3"); exit(1); }
    for (int i = 0; i < pixels_out; i++) {
        out3[i*3] = out4[i*4]; // R
        out3[i*3 + 1] = out4[i*4 + 1]; // G
        out3[i*3 + 2] = out4[i*4 + 2]; // B
    }
    free(out4);
    return out3;

    /*future opt: 
    remove `int *out = Gs[0];`
    and return `Gs[0]` directly
    */

    // return out;
}
