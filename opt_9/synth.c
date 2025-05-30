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
    int cw = size, ch = size;
    int cw_pad = size + 4; // +4 for padding
    memcpy(pyr[0], image, sizeof(int)*cw_pad*cw_pad*CHANNELS);
    // Build subsequent levels by blur→downsample
    int *current = pyr[0];

    // actual computation
    for (int L = 1; L < levels; L++) {
        // 1) Blur with scalar replacement across channels
        int offset = cw_pad * cw_pad; // size of 1 channel in current level
        int offset2 = offset * 2; // size of 2 channels in current level
        for (int i = 0; i < ch; i++) {
            for (int j = 0; j < cw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                double sum0 = 0.0, sum1 = 0.0, sum2 = 0.0;
                // 5×5 convolution
                for (int ki = 0; ki < 5; ki++) {
                    for (int kj = 0; kj < 5; kj++) {
                        int ii = (i + ki - 2 + ch) % ch;
                        int jj = (j + kj - 2 + cw) % cw;
                        int base = PIXEL_TO_IDX(ii+2, jj+2, cw_pad);
                        double kval = kernel[ki][kj];
                        double p0 = current[base];
                        double p1 = current[offset + base];
                        double p2 = current[offset2 + base];
                        sum0 += kval * p0;
                        sum1 += kval * p1;
                        sum2 += kval * p2;
                    }
                }
                int out_base = PIXEL_TO_IDX(i+2, j+2, cw_pad);
                blur[out_base] = sum0;
                blur[offset + out_base] = sum1;
                blur[offset2 + out_base] = sum2;
            }
        }

        // 2) Downsample with scalar replacement
        int nw = cw / 2, nh = ch / 2;
        int nw_pad = nw + 4;
        widths[L] = nw;
        heights[L] = nh;
        int *down = pyr[L];
        int offset_dst = nw_pad * nw_pad;
        int offset_dst2 = offset_dst * 2;
        for (int i = 0; i < nh; i++) {
            for (int j = 0; j < nw; j++) {
                // unroll by CHANNELS then do scalar replacement:
                int src_base = PIXEL_TO_IDX(2*i+2, 2*j+2, cw_pad);
                double b0 = blur[src_base];
                double b1 = blur[offset + src_base];
                double b2 = blur[offset2 + src_base];
                int dst_base = PIXEL_TO_IDX(i+2, j+2, nw_pad);
                down[dst_base] = (int)b0;
                down[offset_dst + dst_base] = (int)b1;
                down[offset_dst2 + dst_base] = (int)b2;
            }
        }

        //move to next level
        current = down;
        cw = nw; ch = nh;
        cw_pad = nw_pad;
    }
}

// Build the neighborhood vector around pixel (x,y) at level L from pyramid G.
// `widths`/`heights` give each level's dims. Puts result into pixels[], returns count.
static int build_neighborhood(
    int **G, int *widths, int *heights, int levels, int L, int x, int y, int *pixels) {
    const int neigh_n = 12;

    // int x_pad = x + 2;
    // int y_pad = y + 2;
    int x_half = x / 2;
    int y_half = y / 2;
    int h = heights[L], w = widths[L];

    int w_pad = widths[L] + 4;
    int offset = w_pad * w_pad;
    int offset2 = offset * 2;
    int count = 0;
    // lower level neighbors
    for (int k = 0; k < neigh_n; k++) {
        // unroll by CHANNELS then do scalar replacement:
        int xi = (x + neigh[k][0] + h) % h;
        int yj = (y + neigh[k][1] + w) % w;
        int base = PIXEL_TO_IDX(xi+2, yj+2, w_pad);
        pixels[count] = G[L][base];
        pixels[21 + count] = G[L][offset + base];
        pixels[42 + count] = G[L][offset2 + base];
        
        count++;
    }
    // upper level neighbors
    if (L < levels-1) {
        int h2 = heights[L+1], w2 = widths[L+1];
        int w_up_pad = widths[L+1] + 4;
        int offset_up = w_up_pad * w_up_pad;
        int offset_up2 = offset_up * 2;
        for (int k = 0; k < up_n; k++) {
            // unroll by CHANNELS then do scalar replacement:
            int xi = (x_half + up_neigh[k][0] + h2) % h2;
            int yj = (y_half + up_neigh[k][1] + w2) % w2;
            int base = PIXEL_TO_IDX(xi + 2, yj + 2, w_up_pad);
            pixels[count] = G[L+1][base];
            pixels[21 + count] = G[L+1][offset_up + base];
            pixels[42 + count] = G[L+1][offset_up2 + base];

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
        int size_a = (size >> i) + 4; // +4 for padding
        Ga[i] = alloc_int_buf(size_a, size_a, CHANNELS);
        int size_s = (outputSize >> i) + 4; // +4 for padding
        Gs[i] = alloc_int_buf(size_s, size_s, CHANNELS);
    }
    int size_pad = size + 4;
    int *Ia_reorder = alloc_int_buf(size_pad, size_pad, CHANNELS);
    int offset = size_pad * size_pad; // size of 1 channel in Ia_reorder
    int offset2 = offset * 2;
    for (int i = 0; i < size; i++) {
        for (int j = 0; j < size; j++) {
            int idx = PIXEL_TO_IDX(i+2, j+2, size_pad);
            int idx_ori = PIXEL_TO_IDX_ORI(i, j, size, 0);
            Ia_reorder[idx] = Ia[idx_ori];
            Ia_reorder[offset + idx] = Ia[idx_ori + 1];
            Ia_reorder[offset2 + idx] = Ia[idx_ori + 2];
        }
    }

    // // Write Ia_reorder to a file for debugging
    // char *path = "outputs/Ia_reorder.jpg";
    // unsigned char *out8 = malloc(size_pad * size_pad * CHANNELS);
    // for (int i = 0; i < size;i ++) {
    //     for (int j = 0; j < size; j++) {
    //         int idx = PIXEL_TO_IDX(i+2, j+2, size_pad);
    //         int idx_ori = PIXEL_TO_IDX_ORI(i, j, size, 0);
    //         out8[idx_ori] = (unsigned char) Ia_reorder[idx];
    //         out8[idx_ori + 1] = (unsigned char) Ia_reorder[idx + offset];
    //         out8[idx_ori + 2] = (unsigned char) Ia_reorder[idx + offset2];
    //     }
    // }
    // stbi_write_jpg(path, size, size, CHANNELS, out8, 100);

    // // Write Ia to a file for debugging
    // char *path_ori = "outputs/Ia.jpg";
    // for (int i = 0; i < size; i++) {
    //     for (int j = 0; j < size; j++) {
    //         int idx_ori = PIXEL_TO_IDX_ORI(i, j, size, 0);
    //         out8[idx_ori] = (unsigned char) Ia[idx_ori];
    //         out8[idx_ori + 1] = (unsigned char) Ia[idx_ori + 1];
    //         out8[idx_ori + 2] = (unsigned char) Ia[idx_ori + 2];
    //     }
    // }
    // stbi_write_jpg(path_ori, size, size, CHANNELS, Ia, 100);

    // precompute offsets for upper neighborhood
    precompute_offsets();
    
    // 1) init white noise of size outputSize
    int outputSize_pad = outputSize + 4;
    int *Is = alloc_int_buf(outputSize_pad, outputSize_pad, CHANNELS);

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
        offset = outputSize_pad * outputSize_pad; // size of 1 channel in Is
        offset2 = offset * 2;
        for (int i = 0; i < outputSize; i++) {
            for (int j = 0; j < outputSize; j++) {
                int idx = PIXEL_TO_IDX(i+2, j+2, outputSize_pad);
                int idx_ori = PIXEL_TO_IDX_ORI(i, j, outputSize, 0);
                Is[idx] = noise[idx_ori];
                Is[offset + idx] = noise[idx_ori + 1];
                Is[offset2 + idx] = noise[idx_ori + 2];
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
    double *blur = malloc(sizeof(double) * outputSize_pad * outputSize_pad * CHANNELS);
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

        int ws_pad = ws[L] + 4;
        int wa_pad = wa[L] + 4;
        int offset_s = ws_pad * ws_pad;
        int offset_s2 = offset_s * 2;
        int offset_a = wa_pad * wa_pad;
        int offset_a2 = offset_a * 2;
        for (int x = 0; x < hs[L]; x++) {
            for (int y = 0; y < ws[L]; y++) {
                int bx, by;
                find_best_match(Na, wa, ha, Gs, ws, hs, levels, L, x, y, &bx, &by);
                
                // Unroll by CHANNELS then do scalar replacement:
                int base_s = PIXEL_TO_IDX(x+2, y+2, ws_pad);
                int base_a = PIXEL_TO_IDX(bx+2, by+2, wa_pad);
                int r0 = Ga[L][base_a];
                int r1 = Ga[L][offset_a + base_a];
                int r2 = Ga[L][offset_a2 + base_a];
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
    offset = outputSize_pad * outputSize_pad;
    offset2 = offset * 2;
    for (int i = 0; i < outputSize; i++) {
        for (int j = 0; j < outputSize; j++) {
            int idx_out = PIXEL_TO_IDX_ORI(i, j, outputSize, 0);
            int idx_in = PIXEL_TO_IDX(i+2, j+2, outputSize_pad);
            out[idx_out] = Gs[0][idx_in];
            out[idx_out + 1] = Gs[0][offset + idx_in];
            out[idx_out + 2] = Gs[0][offset2 + idx_in];
        }
    }

    // // Write the pyramid levels of Gs to files for testing
    // for (int i = 1; i < levels; i++) {
    //     int size_test = ws[i] + 4;
    //     int offset_test = size_test * size_test;
    //     int offset_test2 = offset_test * 2;
    //     for (int x = 0; x < hs[i]; x++) {
    //         for (int y = 0; y < ws[i]; y++) {
    //             int idx_out = PIXEL_TO_IDX_ORI(x, y, ws[i], 0);
    //             int idx_in = PIXEL_TO_IDX(x+2, y+2, size_test);
    //             out8[idx_out] = (unsigned char) Gs[i][idx_in];
    //             out8[idx_out + 1] = (unsigned char) Gs[i][offset_test + idx_in];
    //             out8[idx_out + 2] = (unsigned char) Gs[i][offset_test2 + idx_in];
    //         }
    //     }
    //     char filename[64];
    //     snprintf(filename, sizeof(filename), "outputs/test_%d.jpg", i);
    //     stbi_write_jpg(filename, ws[i], hs[i], CHANNELS, out8, size_test);
    // }
    // // Write the pyramid levels of Ga to files for testing
    // for (int i = 0; i < levels; i++) {
    //     int size_test = ws[i] + 4;
    //     int offset_test = size_test * size_test;
    //     int offset_test2 = offset_test * 2;
    //     for (int x = 0; x < hs[i]; x++) {
    //         for (int y = 0; y < ws[i]; y++) {
    //             int idx_out = PIXEL_TO_IDX_ORI(x, y, ws[i], 0);
    //             int idx_in = PIXEL_TO_IDX(x+2, y+2, size_test);
    //             out8[idx_out] = (unsigned char) Ga[i][idx_in];
    //             out8[idx_out + 1] = (unsigned char) Ga[i][offset_test + idx_in];
    //             out8[idx_out + 2] = (unsigned char) Ga[i][offset_test2 + idx_in];
    //         }
    //     }
    //     // set filename for each level
    //     char filename[64];
    //     snprintf(filename, sizeof(filename), "outputs/test_a_%d.jpg", i);
    //     stbi_write_jpg(filename, ws[i], hs[i], CHANNELS, out8, size_test);
    // }

    // free other levels
    for (int i = 0; i < levels; i++) {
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
