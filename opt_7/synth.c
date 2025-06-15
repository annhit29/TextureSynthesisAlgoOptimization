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
#define CHANNELS       3    // number of channels in the image

#ifdef OPCOUNT
    unsigned long op_count; 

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
    
    unsigned long read_count;
#endif

#define PIXEL_TO_IDX(x, y, size, c) ((x * size + y) * CHANNELS + c)

// 5×5 Gaussian kernel normalized by 1/256
static const double kernel[5][5] = {
    { 1.0/256,  4.0/256,  6.0/256,  4.0/256, 1.0/256 },
    { 4.0/256, 16.0/256, 24.0/256, 16.0/256, 4.0/256 },
    { 6.0/256, 24.0/256, 36.0/256, 24.0/256, 6.0/256 },
    { 4.0/256, 16.0/256, 24.0/256, 16.0/256, 4.0/256 },
    { 1.0/256,  4.0/256,  6.0/256,  4.0/256, 1.0/256 }
};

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
            #ifdef OPCOUNT
                op_count += 1; 
                iadd_count += 1; 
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
        for (int i = 0; i < ch; i++) {
            for (int j = 0; j < cw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                double sum0 = 0.0, sum1 = 0.0, sum2 = 0.0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii, jj, cw, 0);
                        double kval = kernel[ki][kj];
                        double p0 = current[base];
                        double p1 = current[base + 1];
                        double p2 = current[base + 2];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                        #ifdef OPCOUNT
                            op_count += (2*4) + 4 + (3 * 2); // 4 for PIXEL_TO_IDX
                            iadd_count += 3 + 3 + 2; // for ii and jj, 
                            imul_count += 2; // PIXEL_TO_IDX
                            imod_count += 2; // for ii and jj
                            ffma_count += 3; // sum (x2 for fma)
                            read_count += sizeof(double) + 3*sizeof(int);
                        #endif 
                    }
                }
                int out_base = PIXEL_TO_IDX(i, j, cw, 0);
                #ifdef OPCOUNT
                    op_count += 4; // 4 for PIXEL_TO_IDX
                    iadd_count += 2; 
                    imul_count += 2; 
                #endif 
                blur[out_base + 0] = sum0;
                blur[out_base + 1] = sum1;
                blur[out_base + 2] = sum2;
            }
        }
        // 2) Downsample with scalar replacement
        int nw = cw >> 1, nh = ch >> 1;
        #ifdef OPCOUNT
            op_count += 2; 
            ishf_count += 2; 
        #endif 
        widths[L] = nw;
        heights[L] = nh;
        int *down = pyr[L];
        #ifdef OPCOUNT
            read_count += sizeof(int*);
        #endif
        for (int i = 0; i < nh; i++) {
            for (int j = 0; j < nw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                int src_base = PIXEL_TO_IDX(2*i, 2*j, cw, 0);
                double b0 = blur[src_base ];
                double b1 = blur[src_base + 1];
                double b2 = blur[src_base + 2];
                int dst_base = PIXEL_TO_IDX(i, j, nw, 0);
                down[dst_base] = (int)b0;
                down[dst_base + 1] = (int)b1;
                down[dst_base + 2] = (int)b2;
                #ifdef OPCOUNT
                    op_count += 2 * 4; // 4 for PIXEL_TO_IDX
                    iadd_count += 2*2; 
                    imul_count += 2*2; 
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
    const int neigh_w = 5;
    const int neigh_n = (2*neigh_w) + (neigh_w/2); 

    int h = heights[L], w = widths[L];
    #ifdef OPCOUNT
        read_count += 2*sizeof(int);
    #endif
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
            op_count += 1 + (2*3) + (2*2) + 4; // 4 for PIXEL_TO_IDX 
            iadd_count += 2*2 + 2 + 2*2; 
            imod_count += 2; // 1 for xi,yj
            imul_count += 2 + 1; 
            read_count += 5*sizeof(int);
        #endif
        
        count++;
    }
    // upper level neighbors
    if (L < levels-1) {
        int h2 = heights[L+1], w2 = widths[L+1];
        #ifdef OPCOUNT
            read_count += 2*sizeof(int);
        #endif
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
                op_count += 1 + (2*4) + (1 + 2*3) + 4; // 4 for PIXEL_TO_IDX 
                idiv_count += 2; 
                iadd_count += 4 + 2 + (1 + 2*3); 
                imod_count += 2; 
                imul_count += 2 + 1; 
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
    printf("Texture Synthesis Optimization 7\n");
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
            ishf_count += 2; 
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
        for (int i = 0; i < outputSize*outputSize*CHANNELS; i++)
            Is[i] = noise[i];
            #ifdef OPCOUNT
                read_count += sizeof(unsigned char);
            #endif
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
    for (int L = levels-1; L >= 0; L--) {
        printf("Level %d (%dx%d)…\n", L, ws[L], hs[L]); //future opt: w/o printing will be faster
        
        // Inline precompute_Na_neighborhood() in texture_synthesis(), and replce `W` with `wa[L]` 
        //in opt2 or 3: def precompute_Na_neighborhood: also removed unnecessary parameters `xs` and `ys`, and removed assignment to `Na` of `build_neighborhood` return value
        int H = ha[L];
        int Wa=wa[L];
        #ifdef OPCOUNT
            read_count += 4*sizeof(int);
        #endif
        for (int x = 0; x < H; x++) {
            for (int y = 0; y < Wa; y++) {
                #ifdef OPCOUNT
                    op_count += 3; 
                    iadd_count += 1; 
                    imul_count += 2; 
                #endif
                build_neighborhood(Ga, wa, ha, levels, L, x, y, &Na[(x*H+y)*63]);
            }
        }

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
                int Ns[63]; //future opt: replace `21*3` with `63`
                int nNs = build_neighborhood(Gs, ws, hs, levels, L, xs, ys, Ns);
                
                int bestC=INT_MAX; 
                int bx = 0, by = 0;
                int triple_i = 0;
                // actual computation
                for (int x = 0; x < H; x++) {
                    for (int y = 0; y < Wa; y++) {
                        // double C = match_neighborhood(&Na[(x*H+y)*21*3], Ns, nNs);
                        
                        // Inline Sum of squared differences between two neighborhoods Na, Ns of length n
                        // Na and Ns are 2D arrays of size n*channels, where n is the number of neighbors.            
                        int *pNa = &Na[(x*H+y)*63];
                        int C = 0;
                        for (int i = 0; i < nNs; i++) {
                            triple_i = i*3;
                            // unroll by CHANNELS then do scalar replacement:
                            int d0 = pNa[triple_i] - Ns[triple_i];
                            int d1 = pNa[triple_i + 1] - Ns[triple_i+ 1];
                            int d2 = pNa[triple_i + 2] - Ns[triple_i + 2];
                            C += d0*d0 + d1*d1 + d2*d2;
                            #ifdef OPCOUNT
                                op_count += 1 + 3 + 6; // without index calc
                                iadd_count += 6; 
                                imul_count += 1 + 3;
                                
                                read_count += 6*sizeof(int);
                            #endif
                        }
                
                        #ifdef OPCOUNT
                            op_count += 1; // comparison
                            icmp_count += 1; 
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
                    iadd_count += 2*2; 
                    imul_count += 2*2; 
                    read_count += 5*sizeof(int);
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
    #ifdef OPCOUNT
        read_count += sizeof(int);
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
    return out;
}
