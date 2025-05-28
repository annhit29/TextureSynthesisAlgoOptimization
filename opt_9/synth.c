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

#define PIXEL_TO_IDX_ORI(x, y, size, c) ((x * size + y) * CHANNELS + c)
#define PIXEL_TO_IDX(x, y, size) (x * size + y)
// #define PIXEL_TO_IDX_R(x, y, size) (x * size + y)
// #define PIXEL_TO_IDX_G(x, y, size) (size * size + x * size + y)
// #define PIXEL_TO_IDX_B(x, y, size) (size * size * 2 + x * size + y)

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
    memcpy(pyr[0], image, sizeof(int)*(size+4)*(size+4)*CHANNELS);
    
    // Build subsequent levels by blur→downsample
    int *current = pyr[0];
    int cw = size, ch = size;
    int cw_real = cw + 4; // +4 for padding

    // actual computation
    for (int L = 1; L < levels; L++) {
        // 1) Blur with scalar replacement across channels
        int offset = cw_real * cw_real; // size of 1 channel in current level
        for (int i = 0; i < ch; i++) {
            for (int j = 0; j < cw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                double sum0 = 0.0, sum1 = 0.0, sum2 = 0.0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = i + ki;
                        int jj = j + kj;
                        int base = PIXEL_TO_IDX(ii, jj, cw_real);
                        double kval = kernel[ki][kj];
                        double p0 = current[base];
                        double p1 = current[offset + base];
                        double p2 = current[offset*2 + base];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                    }
                }
                int out_base = PIXEL_TO_IDX(i+2, j+2, cw_real);
                blur[out_base] = sum0;
                blur[offset + out_base] = sum1;
                blur[offset*2 + out_base] = sum2;
            }
        }

        // 2) Downsample with scalar replacement
        int nw = cw / 2, nh = ch / 2;
        int nw_real = nw + 4;
        widths[L] = nw;
        heights[L] = nh;
        int *down = pyr[L];
        int offset_dst = nw_real * nw_real;
        for (int i = 0; i < nh; i++) {
            for (int j = 0; j < nw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                int src_base = PIXEL_TO_IDX(2*i+2, 2*j+2, cw_real);
                double b0 = blur[src_base];
                double b1 = blur[offset + src_base];
                double b2 = blur[offset*2 + src_base];
                int dst_base = PIXEL_TO_IDX(i+2, j+2, nw_real);
                down[dst_base] = (int)b0;
                down[offset_dst + dst_base] = (int)b1;
                down[offset_dst*2 + dst_base] = (int)b2;
            }
        }

        // Copy the padding
        int dst_idx, src_idx;
        for (int i = 0; i < 2; i++) {
            for (int j = 2; j < nw+2; j++) {
                dst_idx = PIXEL_TO_IDX(i, j, nw_real);
                src_idx = PIXEL_TO_IDX(i+nh, j, nw_real);
                down[dst_idx] = down[src_idx];
                down[offset_dst + dst_idx] = down[offset_dst + src_idx];
                down[offset_dst*2 + dst_idx] = down[offset_dst*2 + src_idx];
            }
        }
        for (int i = 2; i < nh+2; i++) {
            for (int j = 0; j < 2; j++) {
                dst_idx = PIXEL_TO_IDX(i, j, nw_real);
                src_idx = PIXEL_TO_IDX(i, j+nw, nw_real);
                down[dst_idx] = down[src_idx];
                down[offset_dst + dst_idx] = down[offset_dst + src_idx];
                down[offset_dst*2 + dst_idx] = down[offset_dst*2 + src_idx];
            }
        }
        for (int i = nh+2;i < nh+4;i ++) {
            for (int j = 2; j < nw+2; j++) {
                dst_idx = PIXEL_TO_IDX(i, j, nw_real);
                src_idx = PIXEL_TO_IDX(i-nh, j, nw_real);
                down[dst_idx] = down[src_idx];
                down[offset_dst + dst_idx] = down[offset_dst + src_idx];
                down[offset_dst*2 + dst_idx] = down[offset_dst*2 + src_idx];
            }
        }
        for (int i = 2; i < nh+2; i++) {
            for (int j = nw+2; j < nw+4; j++) {
                dst_idx = PIXEL_TO_IDX(i, j, nw_real);
                src_idx = PIXEL_TO_IDX(i, j-nw, nw_real);
                down[dst_idx] = down[src_idx];
                down[offset_dst + dst_idx] = down[offset_dst + src_idx];
                down[offset_dst*2 + dst_idx] = down[offset_dst*2 + src_idx];
            }
        }

        // Copy the corners
        for (int i = 0; i < 2; i++) {
            for (int j = 0; j < 2; j++) {
                dst_idx = PIXEL_TO_IDX(i, j, nw_real);
                src_idx = PIXEL_TO_IDX(i+nh, j+nw, nw_real);
                down[dst_idx] = down[src_idx];
                down[offset_dst + dst_idx] = down[offset_dst + src_idx];
                down[offset_dst*2 + dst_idx] = down[offset_dst*2 + src_idx];
            }
        }
        for (int i = 0; i < 2; i++) {
            for (int j = nw+2; j < nw+4; j++) {
                dst_idx = PIXEL_TO_IDX(i, j, nw_real);
                src_idx = PIXEL_TO_IDX(i+nh, j-nw, nw_real);
                down[dst_idx] = down[src_idx];
                down[offset_dst + dst_idx] = down[offset_dst + src_idx];
                down[offset_dst*2 + dst_idx] = down[offset_dst*2 + src_idx];
            }
        }
        for (int i = nh+2; i < nh+4; i++) {
            for (int j = 0; j < 2; j++) {
                dst_idx = PIXEL_TO_IDX(i, j, nw_real);
                src_idx = PIXEL_TO_IDX(i-nh, j+nw, nw_real);
                down[dst_idx] = down[src_idx];
                down[offset_dst + dst_idx] = down[offset_dst + src_idx];
                down[offset_dst*2 + dst_idx] = down[offset_dst*2 + src_idx];
            }
        }
        for (int i = nh+2; i < nh+4; i++) {
            for (int j = nw+2; j < nw+4; j++) {
                dst_idx = PIXEL_TO_IDX(i, j, nw_real);
                src_idx = PIXEL_TO_IDX(i-nh, j-nw, nw_real);
                down[dst_idx] = down[src_idx];
                down[offset_dst + dst_idx] = down[offset_dst + src_idx];
                down[offset_dst*2 + dst_idx] = down[offset_dst*2 + src_idx];
            }
        }

        //move to next level
        current = down;
        cw = nw; ch = nh;
        cw_real = nw_real;
    }
}

// Build the neighborhood vector around pixel (x,y) at level L from pyramid G.
// `widths`/`heights` give each level's dims. Puts result into pixels[], returns count.
static int build_neighborhood(
    int **G, int *widths, int *heights, int levels, int L, int x, int y, int *pixels) {
    const int neigh_n = 12;

    int x_real = x + 2;
    int y_real = y + 2;

    int w = widths[L] + 4;
    int offset = w * w;
    int count = 0;
    // lower level neighbors
    for (int k = 0; k < neigh_n; k++) {
        // unroll by CHANNELS then do scalar replacement:
        int xi = x_real + neigh[k][0];
        int yj = y_real + neigh[k][1];
        int base = PIXEL_TO_IDX(xi, yj, w);
        pixels[count] = G[L][base];
        pixels[21 + count] = G[L][offset + base];
        pixels[42 + count] = G[L][offset*2 + base];
        
        count++;
    }
    // upper level neighbors
    int x_half_real = x / 2 + 2;
    int y_half_real = y / 2 + 2;
    if (L < levels-1) {
        int h2 = heights[L+1], w2 = widths[L+1];
        int w2_real = w2 + 4;
        int offset2 = w2_real * w2_real;
        for (int k = 0; k < up_n; k++) {
            // unroll by CHANNELS then do scalar replacement:
            int xi = x_half_real + up_neigh[k][0];
            int yj = y_half_real + up_neigh[k][1];
            int base = PIXEL_TO_IDX(xi, yj, w2_real);
            pixels[count] = G[L+1][base];
            pixels[21 + count] = G[L+1][offset2 + base];
            pixels[42 + count] = G[L+1][offset2*2 + base];

            count++;
        }
    }
    return count;
}

// Find the best‐matching pixel in Ga (original pyramid) for
// neighborhood at (xs,ys) in synthesized pyramid Gs at level L.
static void find_best_match(
    int *Na, int *wa, int *ha,
    int **Gs, int *ws, int *hs,
    int levels, int L, int xs, int ys,
    int *out_x, int *out_y
) {
    // build target neighborhood Ns
    int Ns[63]; //future opt: replace `21*3` with `63`
    int nNs = build_neighborhood(Gs, ws, hs, levels, L, xs, ys, Ns);

    double bestC = 1e300;
    int bx = 0, by = 0;
    int H = ha[L], W = wa[L];
    int triple_i=0;
    // actual computation
    for (int x = 0; x < H; x++) {
        for (int y = 0; y < W; y++) {
            // double C = match_neighborhood(&Na[(x*H+y)*21*3], Ns, nNs);
            
            // Inline Sum of squared differences between two neighborhoods Na, Ns of length n
            // Na and Ns are 2D arrays of size n*channels, where n is the number of neighbors.            
            int *pNa = &Na[(x*H+y)*63];
            double C = 0.0;
            for (int i = 0; i < nNs; i++) {
                // unroll by CHANNELS then do scalar replacement:
                double d0 = pNa[i] - Ns[i];
                double d1 = pNa[21 + i] - Ns[21 + i];
                double d2 = pNa[42 + i] - Ns[42 + i];
                C += d0*d0 + d1*d1 + d2*d2;
            }
            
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
    int *Ga[levels];
    int *Gs[levels];
    // Na buffers: reused for every level. Initialized as the biggest size (level 0).
    // Na[size >> levels][size >> levels][21][channels];
    int *Na = alloc_int_buf(size, size, 63);
    for (int i = 0; i < levels; i++) {
        int size_a = (size >> i) + 4;
        int size_s = (outputSize >> i) + 4;
        Ga[i] = alloc_int_buf(size_a, size_a, CHANNELS);
        Gs[i] = alloc_int_buf(size_s, size_s, CHANNELS);
    }
    int *Ia_reorder = alloc_int_buf(size+4, size+4, CHANNELS);
    int offset = (size+4) * (size+4); // size of 1 channel in Ia_reorder
    for (int i = 0; i < size+4; i++) {
        for (int j = 0; j < size+4; j++) {
            // int i_ori = i < 2 ? (size+i) : (i >= size+2 ? i-size : i-2);
            // int j_ori = j < 2 ? (size+j) : (j >= size+2 ? j-size : j-2);
            int i_ori = ((i-2) + size) % size;
            int j_ori = ((j-2) + size) % size;
            int idx = PIXEL_TO_IDX(i, j, size+4);
            int idx_ori = PIXEL_TO_IDX_ORI(i_ori, j_ori, size, 0);
            Ia_reorder[idx] = Ia[idx_ori];
            Ia_reorder[offset + idx] = Ia[idx_ori + 1];
            Ia_reorder[offset*2 + idx] = Ia[idx_ori + 2];
        }
    }

    // precompute offsets for upper neighborhood
    precompute_offsets();
    
    // 1) init white noise of size outputSize
    int *Is = alloc_int_buf(outputSize+4, outputSize+4, CHANNELS);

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
        offset = (outputSize+4) * (outputSize+4);
        for (int i = 0; i < outputSize+4; i++) {
            for (int j = 0; j < outputSize+4; j++) {
                // int i_ori = i < 2 ? (outputSize+i-2) : (i >= outputSize+2 ? i-outputSize : i-2);
                // int j_ori = j < 2 ? (outputSize+j-2) : (j >= outputSize+2 ? j-outputSize : j-2);
                int i_ori = ((i-2) + outputSize) % outputSize;
                int j_ori = ((j-2) + outputSize) % outputSize;
                int idx = PIXEL_TO_IDX(i, j, outputSize+4);
                int idx_ori = PIXEL_TO_IDX_ORI(i_ori, j_ori, outputSize, 0);
                Is[idx] = noise[idx_ori];
                Is[offset + idx] = noise[idx_ori + 1];
                Is[offset*2 + idx] = noise[idx_ori + 2];
            }
        }
        stbi_image_free(noise);
    }
    else {
        // generate fresh random noise
        srand((unsigned)time(NULL));
        for (int i = 0; i < (outputSize+4)*(outputSize+4)*CHANNELS; i++)
            Is[i] = rand() % 256;
    }

    //since outputSize > size, allocate a larger buffer  that is big enough for both pyramids.
    double *blur = malloc(sizeof(double) * (outputSize+4) * (outputSize+4) * CHANNELS);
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
        for (int x = 0; x < H; x++) {
            for (int y = 0; y < wa[L]; y++) {
                build_neighborhood(Ga, wa, ha, levels, L, x, y, &Na[(x*H+y)*63]);
            }
        }

        int ws_real = ws[L] + 4;
        int wa_real = wa[L] + 4;
        int offset_s = ws_real * ws_real;
        int offset_a = wa_real * wa_real;
        for (int x = 0; x < hs[L]; x++) {
            for (int y = 0; y < ws[L]; y++) {
                int bx, by;
                find_best_match(Na, wa, ha, Gs, ws, hs, levels, L, x, y, &bx, &by);
                
                // Unroll by CHANNELS then do scalar replacement:
                int base_s = PIXEL_TO_IDX(x, y, ws_real);
                int base_a = PIXEL_TO_IDX(bx, by, wa_real);
                int r0 = Ga[L][base_a];
                int r1 = Ga[L][offset_a + base_a];
                int r2 = Ga[L][offset_a*2 + base_a];
                Gs[L][base_s] = r0;
                Gs[L][offset_s + base_s] = r1;
                Gs[L][offset_s*2 + base_s] = r2;
            }
        }
    }
    free(blur);

    //-----------actual computation ends-----------

    // the final synthesized image is Gs[0]
    // int *out = Gs[0];
    int *out = alloc_int_buf(outputSize, outputSize, CHANNELS);
    int ws_real = ws[0] + 4;
    int offset0 = (ws_real * ws_real);
    for (int i = 0;i < outputSize; i++) {
        for (int j = 0; j < outputSize; j++) {
            int idx_out = PIXEL_TO_IDX_ORI(i, j, outputSize, 0);
            int idx_in = PIXEL_TO_IDX(i+2, j+2, ws_real);
            out[idx_out] = Gs[0][idx_in];
            out[idx_out + 1] = Gs[0][offset0 + idx_in];
            out[idx_out + 2] = Gs[0][offset0*2 + idx_in];
        }
    }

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

/*
int main(int argc, char **argv) {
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
                int idx = PIXEL_TO_IDX(i, j, INPUT_SIZE, c);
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
// */

// use C99 version, the recommanded version.
// gcc -std=c99 -O0 -o synth synth.c -lm
// ./synth input1.jpg output_c.jpg
// ./synth ../inputs/input_textures/input1.jpg outputs/output_c.jpg

// python3 testing/compare.py baseline/outputs/output_alloc.jpg baseline/outputs/output_no_alloc.jpg 

// gcc -std=c99 -O0 -o timing ../timing/timing.c -lm
// ./timing ../inputs/input_textures/input1.jpg outputs/output.jpg
