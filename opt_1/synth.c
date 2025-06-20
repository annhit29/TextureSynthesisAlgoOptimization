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

int pixel_to_idx(int x, int y, int size, int c) {
    #ifdef OPCOUNT
        op_count += 4; 
        iadd_count += 2; 
        imul_count += 2; 
    #endif 
    return (x * size + y) * CHANNELS + c;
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
static void gaussian_pyramid(int *image, int size, int channels, int levels, int **pyr, int widths[], int heights[], double *blur) {
    // Level 0 = original
    widths[0] = heights[0] = size;
    memcpy(pyr[0], image, sizeof(int)*size*size*channels);
    #ifdef OPCOUNT
        read_count += sizeof(int)*size*size*channels;
    #endif

    // Build subsequent levels by blur→downsample
    int *current = pyr[0];
    #ifdef OPCOUNT
        read_count += sizeof(int*);
    #endif
    int cw = size, ch = size;

    // actual computation
    for (int L = 1; L < levels; L++) {
        for (int i = 0; i < ch; i++) {
            for (int j = 0; j < cw; j++) {
                for (int c = 0; c < channels; c++) {
                    double sum = 0.0;
                    // 5×5 convolution with wrap‐around
                    for (int ki = 0; ki < 5; ki++) {
                        for (int kj = 0; kj < 5; kj++) {
                            int ii = (i + ki - 2 + ch) % ch;
                            int jj = (j + kj - 2 + cw) % cw;
                            sum += kernel[ki][kj] * current[pixel_to_idx(ii, jj, cw, c)];
                            #ifdef OPCOUNT
                                op_count += 4 + 4 + 2; 
                                iadd_count += 6; // for ii and jj 
                                imod_count += 2; // for ii and jj
                                ffma_count += 1; // sum (x2 for fma)
                                read_count += sizeof(double) + sizeof(int);
                            #endif 
                        }
                    }
                    blur[pixel_to_idx(i, j, cw, c)] = sum;
                }
            }
        }
        // 2) Downsample by 2 into pyr[L]
        int nw = cw/2, nh = ch/2;
        #ifdef OPCOUNT
            op_count += 2; 
            idiv_count += 2; 
        #endif 
        widths[L]  = nw;
        heights[L] = nh;
        int *down = pyr[L];
        #ifdef OPCOUNT
            read_count += sizeof(int*);
        #endif
        for (int i = 0; i < nh; i++) {
            for (int j = 0; j < nw; j++) {
                for (int c = 0; c < channels; c++) {
                    down[pixel_to_idx(i, j, nw, c)] = (int)(blur[pixel_to_idx(2*i, 2*j, cw, c)]);
                    #ifdef OPCOUNT
                        read_count += sizeof(double);
                    #endif
                }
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
    int **G, int *widths, int *heights,
    int channels, int levels, int L, int x, int y,
    int *pixels
) {
    const int neigh_w = 5;
    const int neigh_n = (2*neigh_w) + (neigh_w/2);

    int h = heights[L], w = widths[L];
    #ifdef OPCOUNT
        read_count += 2*sizeof(int);
    #endif
    int count = 0;
    // lower level neighbors
    for (int k = 0; k < neigh_n; k++) {
        for (int c = 0; c < channels; c++) {
            int xi = (x + neigh[k][0] + h) % h;
            int yj = (y + neigh[k][1] + w) % w;
            pixels[count*channels+c] = G[L][pixel_to_idx(xi, yj, w, c)];
            #ifdef OPCOUNT
                op_count += 3 + 3 + 2; 
                iadd_count += 5; // 2 for xi,yj, 1 for pixels 
                imod_count += 2; // 1 for xi,yj
                imul_count += 1; // pixels
                read_count += 3*sizeof(int);
            #endif
        }
        count++;
    }
    // upper level neighbors
    if (L < levels-1) {
        int h2 = heights[L+1], w2 = widths[L+1];
        #ifdef OPCOUNT
            read_count += 2*sizeof(int);
        #endif
        for (int k = 0; k < up_n; k++) {
            for (int c = 0; c < channels; c++) {
                int xi = ((x/2) + up_neigh[k][0] + h2) % h2;
                int yj = ((y/2) + up_neigh[k][1] + w2) % w2;
                pixels[count*channels+c] = G[L+1][pixel_to_idx(xi, yj, w2, c)];
                #ifdef OPCOUNT
                    op_count += 4 + 4 + 2; 
                    idiv_count += 2; 
                    iadd_count += 4 + 1; 
                    imod_count += 2; 
                    imul_count += 1; 
                    read_count += 3*sizeof(int);
                #endif
            }
            count++;
        }
    }
    return count;
}

// Sum of squared differences between two neighborhoods Na, Ns of length n
// Na and Ns are 2D arrays of size n*channels, where n is the number of neighbors.
static int match_neighborhood(const int *Na, const int *Ns, int n, int channels) {
    int C = 0;
    for (int i = 0; i < n; i++) {
        for (int c = 0; c < channels; c++) {
            int d = Na[i*channels+c] - Ns[i*channels+c];

            C += d*d;
            #ifdef OPCOUNT
                op_count += 2 + 1 + 2; // without index calc
                iadd_count += 2; 
                imul_count += 2 + 1;
                read_count += 2*sizeof(int);
            #endif
        }
    }
    return C;
}

// Find the best‐matching pixel in Ga (original pyramid) for
// neighborhood at (xs,ys) in synthesized pyramid Gs at level L.
static void find_best_match(
    int *Na, int *wa, int *ha,
    int **Gs, int *ws, int *hs,
    int channels, int levels, int L, int xs, int ys,
    int *out_x, int *out_y
) {
    // build target neighborhood Ns
    int Ns[21][channels];
    int nNs = build_neighborhood(Gs, ws, hs, channels, levels, L, xs, ys, &Ns[0][0]);

    int bestC=INT_MAX; 
    int bx = 0, by = 0;
    int H = ha[L], W = wa[L];
    #ifdef OPCOUNT
        read_count += 2*sizeof(int);
    #endif 
    // actual computation
    for (int x = 0; x < H; x++) {
        for (int y = 0; y < W; y++) {
            // &Na[x][y][0][0]
            int C = match_neighborhood(&Na[(x*H+y)*21*channels], &Ns[0][0], nNs, channels);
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
    *out_x = bx;
    *out_y = by;
}

static void precompute_Na_neighborhood(
    int **Ga, int *Na, int *wa, int *ha,
    int channels, int levels, int L, int xs, int ys
) {
    int H = ha[L], W = wa[L];
    #ifdef OPCOUNT
        read_count = 2*sizeof(int);
    #endif
    for (int x = 0; x < H; x++) {
        for (int y = 0; y < W; y++) {
            #ifdef OPCOUNT
                op_count += 4; 
                iadd_count += 1; 
                imul_count += 3; 
            #endif
            int nNa = build_neighborhood(Ga, wa, ha, channels, levels, L, x, y, &Na[(x*H+y)*21*channels]);
        }
    }
}

// The main texture‐synthesis routine.
// Ia: input texture (size×size), levels; OUTPUT_SIZE is used for the white‐noise init.
static int *texture_synthesis(int *Ia, int size, int outputSize, int channels, int levels) {
    printf("Texture Synthesis Optimization 1\n");
    //-----------dynamically allocate all pyramids and buffers-----------
    int *Ga[levels];
    int *Gs[levels];
    // Na buffers: reused for every level. Initialized as the biggest size (level 0).
    // Na[size >> levels][size >> levels][21][channels];
    int *Na = alloc_int_buf(size, size, 21*channels);
    for (int i = 0; i < levels; i++) {
        #ifdef OPCOUNT
            op_count += 2+2; 
            ishf_count += 2 + 2; 
        #endif
        Ga[i] = alloc_int_buf(i==0? size : size >> i, i==0? size : size >> i, channels);
        Gs[i] = alloc_int_buf(outputSize >> i, outputSize >> i, channels);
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
        Is = alloc_int_buf(outputSize, outputSize, channels);
        for (int i = 0; i < outputSize*outputSize*channels; i++)
            Is[i] = noise[i];
            #ifdef OPCOUNT
                read_count += sizeof(unsigned char);
            #endif
        stbi_image_free(noise);
    }
    else {
        // generate fresh random noise
        Is = alloc_int_buf(outputSize, outputSize, channels);
        srand((unsigned)time(NULL));
        for (int i = 0; i < outputSize*outputSize*channels; i++)
            Is[i] = rand() % 256;
    }
    free(noise_path);

    //since outputSize > size, allocate a larger buffer  that is big enough for both pyramids.
    double *blur = malloc(sizeof(double) * outputSize * outputSize * channels);
    if (!blur) { perror("malloc"); exit(1); }

    // 2) make pyramids
    int wa[levels], ha[levels];
    int ws[levels], hs[levels];
    //-----------actual computation starts-----------
    // pyramid for the input image: Ga
    gaussian_pyramid(Ia, size, channels, levels, Ga, wa, ha, blur);
    // pyramid for the synthesized image: Gs
    gaussian_pyramid(Is, outputSize, channels, levels, Gs, ws, hs, blur);
    
    free(Is);

    // 3) synthesize from top level down
    //actual computation
    for (int L = levels-1; L >= 0; L--) {
        printf("Level %d (%dx%d)…\n", L, ws[L], hs[L]);
        #ifdef OPCOUNT
            read_count += 2*sizeof(int);
        #endif
        precompute_Na_neighborhood(Ga, Na, wa, ha, channels, levels, L, 0, 0);
        for (int x = 0; x < hs[L]; x++) {
            #ifdef OPCOUNT
                read_count += sizeof(int);
            #endif
            for (int y = 0; y < ws[L]; y++) {
                #ifdef OPCOUNT
                    read_count += sizeof(int);
                #endif
                int bx, by;
                find_best_match(Na, wa, ha, Gs, ws, hs, channels, levels, L, x, y, &bx, &by);
                for (int c = 0; c < channels; c++) {
                    Gs[L][pixel_to_idx(x, y, ws[L], c)] = Ga[L][pixel_to_idx(bx, by, wa[L], c)];
                    #ifdef OPCOUNT
                        read_count += 3*sizeof(int);
                    #endif

                }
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
    return out;
}

int main1(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s input.jpg output.jpg\n", argv[0]);
        return 1;
    }

    int w, h, channels;
    unsigned char *img = stbi_load(argv[1], &w, &h, &channels, 3);
    printf("Loaded %s (%dx%d, channels: %d)\n", argv[1], w, h, channels);
    if (!img) {
        fprintf(stderr, "Error loading %s\n", argv[1]);
        return 1;
    }
    if (w < INPUT_SIZE || h < INPUT_SIZE) {
        fprintf(stderr, "Input must be at least %dx%d\n", INPUT_SIZE, INPUT_SIZE);
        stbi_image_free(img);
        return 1;
    }

    // Crop to INPUT_SIZE×INPUT_SIZE and convert to grayscale ints
    int *Ia = alloc_int_buf(INPUT_SIZE, INPUT_SIZE, CHANNELS);
    for (int i = 0; i < INPUT_SIZE; i++) {
        for (int j = 0; j < INPUT_SIZE; j++) {
            for (int c = 0; c < channels; c++) {
                int idx = pixel_to_idx(i, j, INPUT_SIZE, c);
                Ia[idx] = img[idx];
            }
        }
    }
    stbi_image_free(img);

    // Synthesize
    int *out = texture_synthesis(Ia, INPUT_SIZE, OUTPUT_SIZE, CHANNELS, LEVELS);

    // Convert to unsigned char and write jpg
    unsigned char *out8 = malloc(OUTPUT_SIZE*OUTPUT_SIZE*CHANNELS);
    for (int i = 0; i < OUTPUT_SIZE*OUTPUT_SIZE*CHANNELS; i++)
        out8[i] = (unsigned char)out[i];

    if (!stbi_write_jpg(argv[2], OUTPUT_SIZE, OUTPUT_SIZE, CHANNELS, out8, OUTPUT_SIZE)) {
        fprintf(stderr, "Error writing %s\n", argv[2]);
        return 1;
    }
    printf("Wrote synthesized texture to %s\n", argv[2]);

    free(Ia);
    free(out8);
    return 0;
}

// use C99 version, the recommanded version.
// gcc -std=c99 -O0 -o synth synth.c -lm
// ./synth input1.jpg output_c.jpg
// ./synth ../inputs/input_textures/input1.jpg outputs/output_c.jpg

// python3 testing/compare.py baseline/outputs/output_alloc.jpg baseline/outputs/output_no_alloc.jpg 

// gcc -std=c99 -O0 -o timing ../timing/timing.c -lm
// ./timing ../inputs/input_textures/input1.jpg outputs/output.jpg
