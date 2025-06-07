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

#define INPUT_SIZE    64    // cropping size of the source texture
#define OUTPUT_SIZE  128    // size of the synthesized output
#define LEVELS         5    // number of pyramid levels
#define CHANNELS_3     3    // number of channels in the image (RGB)
#define CHANNELS       4    // number of channels in the image (RGB + dummy X channel)

#ifdef OPCOUNT
    unsigned long op_count; 

    unsigned long iadd_count; // integer + and -
    unsigned long imul_count; 
    unsigned long idiv_count; 
    unsigned long imod_count; 
    unsigned long ishf_count; 

    unsigned long ffma_count;
    unsigned long fadd_count;
    unsigned long fmul_count;
    unsigned long fcmp_count; 
#endif

#define PIXEL_TO_IDX(x, y, size, c) ((x * size + y) * CHANNELS + c)

static void dump_int4buffer_as_jpg(const int *buf4, int w, int h, const char *name) {
    unsigned char *out8 = malloc(w * h * 4);
    if (!out8) {
        fprintf(stderr, "ERROR: out of memory in dump_int4buffer_as_jpg\n");
        return;
    }
    for (int i = 0; i < w*h*4; i++) {
        int v = buf4[i];
        if (v < 0)   v = 0;
        if (v > 255) v = 255;
        out8[i] = (unsigned char)v;
    }
    // Write to disk as JPG (4 channels: RGBX)
    if (!stbi_write_jpg(name, w, h, 4, out8, w*4)) {
        fprintf(stderr, "Failed to write %s\n", name);
    } else {
        printf("Wrote %s (size %dx%d)\n", name, w, h);
    }
    free(out8);
}

static void dump_int3buffer_as_jpg(const int *buf3, int w, int h, const char *name) {
    unsigned char *out8 = malloc(w * h * 3);
    if (!out8) {
        fprintf(stderr, "ERROR: out of memory in dump_int3buffer_as_jpg\n");
        return;
    }
    // Copy each int into an unsigned char (clamped).
    for (int i = 0; i < w*h*3; i++) {
        int v = buf3[i];
        if (v < 0)   v = 0;
        if (v > 255) v = 255;
        out8[i] = (unsigned char)v;
    }
    // Write RGB, 3 channels, each pixel = 3 bytes
    if (!stbi_write_jpg(name, w, h, 3, out8, w*3)) {
        fprintf(stderr, "Failed to write %s\n", name);
    } else {
        printf("Wrote %s (size %dx%d)\n", name, w, h);
    }
    free(out8);
}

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
                // unroll by CHANNELS then do scalar replacement:
                //opt_8 change: use int instead of double for sum variables
                int sumR = 0, sumG = 0, sumB = 0;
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
                        sumR += kval * p0;
                        sumG += kval * p1;
                        sumB += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                //opt_8 change: multiply by the value of "1/256" instead of dividing by "256"
                blur[out_base] = sumR * inv256; //remove "+ 0"
                blur[out_base + 1] = sumG * inv256;
                blur[out_base + 2] = sumB * inv256;
                blur[out_base + 3] = 0.0;  // keep X=0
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
                int dst_base = PIXEL_TO_IDX(i, j, nw, 0);
                down[dst_base] = (int)b0;
                down[dst_base + 1] = (int)b1;
                down[dst_base + 2] = (int)b2;
                down[dst_base + 3] = 0; // dummy X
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
    int quadruple_count=0;
    // lower level neighbors
    for (int k = 0; k < neigh_n; k++) { //future opt: replace `neigh_n` with `(2*neigh_w) + (neigh_w/2)` 
        // unroll by CHANNELS then do scalar replacement:
        int xi = (x + neigh[k][0] + h) % h;
        int yj = (y + neigh[k][1] + w) % w;
        int base = PIXEL_TO_IDX(xi, yj, w, 0);
        quadruple_count=count*4;
        pixels[quadruple_count] = G[L][base];
        pixels[quadruple_count+1] = G[L][base+1];
        pixels[quadruple_count+2] = G[L][base+2];
        pixels[quadruple_count+3] = 0; // dummy X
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
            quadruple_count = count*4;
            pixels[quadruple_count] = G[L+1][base];
            pixels[quadruple_count+1] = G[L+1][base+1];
            pixels[quadruple_count+2] = G[L+1][base+2];
            pixels[quadruple_count+3] = 0; // dummy X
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
    int *Na = alloc_int_buf(size, size, 84);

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
        // Copy pixel‐by‐pixel into 4-channel buffer
        for (int i = 0; i < outputSize; i++) {
            for (int j = 0; j < outputSize; j++) {
                int in3_idx = (i * outputSize + j) * CHANNELS_3;
                int out4_idx = PIXEL_TO_IDX(i, j, outputSize, 0);
                Is[out4_idx + 0] = noise[in3_idx + 0];  // R
                Is[out4_idx + 1] = noise[in3_idx + 1];  // G
                Is[out4_idx + 2] = noise[in3_idx + 2];  // B
                Is[out4_idx + 3] = 0;                   // X=0
            }
        }
        // for (int i = 0; i < outputSize*outputSize*CHANNELS; i++)
        //     Is[i] = noise[i];
        stbi_image_free(noise);

        dump_int4buffer_as_jpg(Is, outputSize, outputSize, "dump_Is.jpg");

    }
    else {
        // generate fresh random noise
        Is = alloc_int_buf(outputSize, outputSize, CHANNELS);
        srand((unsigned)time(NULL));
        for (int i = 0; i < outputSize; i++) {
            for (int j = 0; j < outputSize; j++) {
                int idx4 = PIXEL_TO_IDX(i, j, outputSize, 0);
                Is[idx4 + 0] = rand() % 256;
                Is[idx4 + 1] = rand() % 256;
                Is[idx4 + 2] = rand() % 256;
                Is[idx4 + 3] = 0;
            }
        }
        // for (int i = 0; i < outputSize*outputSize*CHANNELS; i++)
        //     Is[i] = rand() % 256;
    }

    //since outputSize > size, allocate a larger buffer  that is big enough for both pyramids.
    double *blur = malloc(sizeof(double) * outputSize * outputSize * CHANNELS);
    if (!blur) { perror("malloc"); exit(1); }

    // 2) make pyramids
    int wa[levels], ha[levels];
    int ws[levels], hs[levels];
    //-----------actual computation starts-----------
    // pyramid for the input image: Ga
    gaussian_pyramid(Ia4, size, levels, Ga, wa, ha, blur);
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
        int Wa=wa[L];
        for (int x = 0; x < H; x++) {
            for (int y = 0; y < Wa; y++) {
                #ifdef OPCOUNT
                    op_count += 4; 
                #endif
                build_neighborhood(Ga, wa, ha, levels, L, x, y, &Na[(x*H+y)*84]);
            }
        }

        for (int xs = 0; xs < hs[L]; xs++) {
            for (int ys = 0; ys < ws[L]; ys++) {
                // Inline find_best_match:
                /* Find the best‐matching pixel in Ga (original pyramid) for
                neighborhood at (xs,ys) in synthesized pyramid Gs at level L. */
                // build target neighborhood Ns
                int Ns[84]; //future opt: replace `21*3` with `63`
                int nNs = build_neighborhood(Gs, ws, hs, levels, L, xs, ys, Ns);
                
                double bestC=1e300; 
                int bx = 0, by = 0;
                int quadruple_i = 0;
                // actual computation
                for (int x = 0; x < H; x++) {
                    for (int y = 0; y < Wa; y++) {
                        // double C = match_neighborhood(&Na[(x*H+y)*21*3], Ns, nNs);
                        
                        // Inline Sum of squared differences between two neighborhoods Na, Ns of length n
                        // Na and Ns are 2D arrays of size n*channels, where n is the number of neighbors.            
                        int *pNa = &Na[(x*H+y)*84];
                        double C = 0.0;
                        for (int i = 0; i < nNs; i++) {
                            quadruple_i = i*4;
                            // unroll by CHANNELS then do scalar replacement:
                            double d0 = pNa[quadruple_i] - Ns[quadruple_i];
                            double d1 = pNa[quadruple_i + 1] - Ns[quadruple_i+ 1];
                            double d2 = pNa[quadruple_i + 2] - Ns[quadruple_i + 2];
                            double d3 = pNa[quadruple_i + 3] - Ns[quadruple_i + 3]; // X channel
                            C += d0*d0 + d1*d1 + d2*d2 + d3*d3;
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
                Gs[L][dst_base + 3] = 0; // set X channel to 0
            }
        }
    }
    free(blur);
    free(Ia4);
    // free other levels
    for (int i = 1; i < levels; i++) {
        free(Ga[i]);
        free(Gs[i]);
    }
    //-----------actual computation ends-----------

//     // the final synthesized image is Gs[0]
//     int *out = Gs[0];


//     /*future opt: 
//     remove `int *out = Gs[0];`
//     and return `Gs[0]` directly
//     */
//     return out;
    int *out4 = Gs[0];
    dump_int4buffer_as_jpg(out4, outputSize, outputSize, "out4.jpg");

    int pixels_out = outputSize * outputSize;
    int *out3 = malloc(sizeof(int) * pixels_out * 3);
    if (!out3) { perror("malloc out3"); exit(1); }
    for (int i = 0; i < pixels_out; i++) {
        out3[i*3] = out4[i*4]; // R
        out3[i*3 + 1] = out4[i*4 + 1]; // G
        out3[i*3 + 2] = out4[i*4 + 2]; // B
    }
    free(out4);
    //print out3:
    dump_int3buffer_as_jpg(out3, outputSize, outputSize, "out3.jpg");
    return out3;
}
