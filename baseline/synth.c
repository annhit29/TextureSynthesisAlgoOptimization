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

// 5×5 Gaussian kernel normalized by 1/256
static const double kernel[5][5] = {
    { 1.0/256,  4.0/256,  6.0/256,  4.0/256, 1.0/256 },
    { 4.0/256, 16.0/256, 24.0/256, 16.0/256, 4.0/256 },
    { 6.0/256, 24.0/256, 36.0/256, 24.0/256, 6.0/256 },
    { 4.0/256, 16.0/256, 24.0/256, 16.0/256, 4.0/256 },
    { 1.0/256,  4.0/256,  6.0/256,  4.0/256, 1.0/256 }
};

// Allocate a new int buffer of size w*h
static int *alloc_int_buf(int w, int h) {
    int *buf = malloc(sizeof(int) * w * h);
    if (!buf) { perror("malloc"); exit(1); }
    return buf;
}

// helper to test file existence
static bool file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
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
    memcpy(pyr[0], image, sizeof(int)*size*size);

    // Build subsequent levels by blur→downsample
    int *current = pyr[0];
    int cw = size, ch = size;

    // actual computation
    for (int L = 1; L < levels; L++) {
        for (int i = 0; i < ch; i++) {
            for (int j = 0; j < cw; j++) {
                double sum = 0.0;
                // 5×5 convolution with wrap‐around
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        sum += kernel[ki][kj] * current[ii*cw + jj];
                    }
                }
                blur[i*cw + j] = sum;
            }
        }
        // 2) Downsample by 2 into pyr[L]
        int nw = cw/2, nh = ch/2;
        widths[L]  = nw;
        heights[L] = nh;
        int *down = pyr[L];
        // int *down = alloc_int_buf(nw, nh);
        for (int i = 0; i < nh; i++) {
            for (int j = 0; j < nw; j++) {
                down[i*nw + j] = (int)(blur[(2*i)*cw + (2*j)]);
            }
        }

        //move to next level
        current = down;
        cw = nw; ch = nh;
    }
    // free(blur);
}

// Build the neighborhood vector around pixel (x,y) at level L from pyramid G.
// `widths`/`heights` give each level's dims. Puts result into pixels[], returns count.
static int build_neighborhood(
    int **G, int *widths, int *heights,
    int levels, int L, int x, int y,
    int *pixels
) {
    // relative offsets for the 5×5 lower‐neighborhood (as in Python code)
    const int neigh[][2] = {
        {-2,-2},{-2,-1},{-2, 0},{-2, 1},{-2, 2},
        {-1,-2},{-1,-1},{-1, 0},{-1, 1},{-1, 2},
        { 0,-2},{ 0,-1}
    };
    const int neigh_w = 5;
    const int neigh_n = (2*neigh_w) + (neigh_w/2);

    // offsets for 3×3 upper‐neighborhood
    int up_n = 0;
    int up_neigh[9][2];
    if (L < levels-1) {
        for (int i = -1; i <= 1; i++) {
            for (int j = -1; j <= 1; j++) {
                up_neigh[up_n][0] = i;
                up_neigh[up_n][1] = j;
                up_n++;
            }
        }
    }

    int h = heights[L], w = widths[L];
    int count = 0;
    // lower level neighbors
    for (int k = 0; k < neigh_n; k++) {
        int xi = (x + neigh[k][0] + h) % h;
        int yj = (y + neigh[k][1] + w) % w;
        pixels[count++] = G[L][ xi*w + yj ];
    }
    // upper level neighbors
    if (L < levels-1) {
        int h2 = heights[L+1], w2 = widths[L+1];
        for (int k = 0; k < up_n; k++) {
            int xi = ((x/2) + up_neigh[k][0] + h2) % h2;
            int yj = ((y/2) + up_neigh[k][1] + w2) % w2;
            pixels[count++] = G[L+1][ xi*w2 + yj ];
        }
    }
    return count;
}

// Sum of squared differences between two neighborhoods Na, Ns of length n
static double match_neighborhood(const int *Na, const int *Ns, int n) {
    double C = 0.0;
    for (int i = 0; i < n; i++) {
        double d = Na[i] - Ns[i];
        C += d*d;
    }
    return C;
}

// Find the best‐matching pixel in Ga (original pyramid) for
// neighborhood at (xs,ys) in synthesized pyramid Gs at level L.
static void find_best_match(
    int **Ga, int *wa, int *ha,
    int **Gs, int *ws, int *hs,
    int levels, int L, int xs, int ys,
    int *out_x, int *out_y
) {
    // build target neighborhood Ns
    int Ns[21];
    int nNs = build_neighborhood(Gs, ws, hs, levels, L, xs, ys, Ns);

    double bestC = 1e300;
    int bx = 0, by = 0;
    int H = ha[L], W = wa[L];
    int Na[21];
    // actual computation
    for (int x = 0; x < H; x++) {
        for (int y = 0; y < W; y++) {
            int nNa = build_neighborhood(Ga, wa, ha, levels, L, x, y, Na);
            double C = match_neighborhood(Na, Ns, nNa);
            if (C < bestC) {
                bestC = C;
                bx = x; by = y;
            }
        }
    }
    *out_x = bx;
    *out_y = by;
}

// The main texture‐synthesis routine.
// Ia: input texture (size×size), levels; OUTPUT_SIZE is used for the white‐noise init.
static int *texture_synthesis(int *Ia, int size, int outputSize, int levels) {
//-----------dynamically allocate all pyramids and buffers-----------
    int *Ga[LEVELS];
    int *Gs[LEVELS];
    for (int i = 0; i < levels; i++) {
        Ga[i] = alloc_int_buf(i==0? size : size >> i, i==0? size : size >> i);
        Gs[i] = alloc_int_buf(outputSize >> i, outputSize >> i);
    }
    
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
        unsigned char *noise = stbi_load(noise_path, &w0, &h0, &c0, 1);
        if (!noise || w0<outputSize || h0<outputSize) {
            fprintf(stderr,
              "Error: %s must be %dx%d grayscale\n",
              noise_path, outputSize, outputSize);
            exit(1);
        }
        printf("Using %s as input noise\n", noise_path);
        Is = alloc_int_buf(outputSize, outputSize);
        for (int i = 0; i < outputSize*outputSize; i++)
            Is[i] = noise[i];
        stbi_image_free(noise);
    }
    else {
        // generate fresh random noise
        Is = alloc_int_buf(outputSize, outputSize);
        srand((unsigned)time(NULL));
        for (int i = 0; i < outputSize*outputSize; i++)
            Is[i] = rand() % 256;
    }

    double *blur = malloc(sizeof(double) * outputSize * outputSize); //since outputSize > size, allocate a larger buffer that is big enough for both pyramids.
    if (!blur) { perror("malloc"); exit(1); }

    // 2) make pyramids
    int wa[levels], ha[levels];
    int ws[levels], hs[levels];

//-----------actual computation starts-----------
    // int **Ga = 
    gaussian_pyramid(Ia, size, levels, Ga, wa, ha, blur); // pyramid for the input image
    // int **Gs = 
    gaussian_pyramid(Is, outputSize, levels, Gs, ws, hs, blur); // pyramid for the synthesized image
    
    free(Is);

    // 3) synthesize from top level down
    //actual computation
    for (int L = levels-1; L >= 0; L--) {
        printf("Level %d (%dx%d)…\n", L, ws[L], hs[L]);
        for (int x = 0; x < hs[L]; x++) {
            for (int y = 0; y < ws[L]; y++) {
                int bx, by;
                find_best_match(Ga, wa, ha, Gs, ws, hs, levels, L, x, y, &bx, &by);
                Gs[L][x*ws[L] + y] = Ga[L][bx*wa[L] + by];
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
    return out;
}

/*
int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s input.jpg output.jpg\n", argv[0]);
        return 1;
    }

    int w, h, channels;
    unsigned char *img = stbi_load(argv[1], &w, &h, &channels, 3);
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
    int *Ia = alloc_int_buf(INPUT_SIZE, INPUT_SIZE);
    for (int i = 0; i < INPUT_SIZE; i++) {
        for (int j = 0; j < INPUT_SIZE; j++) {
            int idx = (i*w + j)*3;
            int gray = (img[idx] + img[idx+1] + img[idx+2]) / 3;
            Ia[i*INPUT_SIZE + j] = gray;
        }
    }
    stbi_image_free(img);

    // Synthesize
    int *out = texture_synthesis(Ia, INPUT_SIZE, OUTPUT_SIZE, LEVELS);

    // Convert to unsigned char and write jpg
    unsigned char *out8 = malloc(OUTPUT_SIZE*OUTPUT_SIZE);
    for (int i = 0; i < OUTPUT_SIZE*OUTPUT_SIZE; i++)
        out8[i] = (unsigned char)out[i];

    if (!stbi_write_jpg(argv[2], OUTPUT_SIZE, OUTPUT_SIZE, 1, out8, OUTPUT_SIZE)) {
        fprintf(stderr, "Error writing %s\n", argv[2]);
        return 1;
    }
    printf("Wrote synthesized texture to %s\n", argv[2]);

    free(Ia);
    free(out8);
    return 0;
}

// use C99 version, the recommanded version.
// 
// ./synth input1.jpg output_c.jpg
// ./synth ../inputs/input_textures/input1.jpg outputs/output_c.jpg

// Wei-En:
// gcc -std=c99 -O0 -o synth baseline/synth.c -lm
// ./synth inputs/input_textures/input1.jpg baseline/outputs/output_alloc.jpg

//and then
// python3 testing/compare.py baseline/outputs/output_alloc.jpg baseline/outputs/output_no_alloc.jpg 
*/



// gcc -std=c99 -O0 -o timing ../timing/timing.c -lm
// ./timing ../inputs/input_textures/input1.jpg outputs/output.jpg
