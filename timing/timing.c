#include "tsc_x86.h"

// #include "../synth.c"

// #define TEXTURE_SYNTHESIS "../baseline/synth.c" 
// #include TEXTURE_SYNTHESIS

#ifdef OPT_ZERO
    #include "../opt_ZERO/synth.c"
#else
    #include "../baseline/synth.c" 
#endif

#define CYCLES_REQUIRED 1e8
#define REP 10

int INPUT_SIZE_CHOICES[] = {64}; // TODO: add more 
int OUTPUT_SIZE_CHOICES[] = {128,192,256};
int LEVEL_NUM_CHOICES[] = {3}; // TODO: add more

// int NBH_SIZE_CHOICES[] = {5}; // TODO: add more
// int UPPER_NBH_SIZE_CHOICES[] = {3}; // TODO: add more


typedef int *(*synth_func)(int *Ia, int size, int outputSize, int levels);


double perf_test(synth_func synth, int *Ia, int inputSize, int outputSize, int levels) {
    double cycles = 0.;
    long num_runs = 1; // 100
    double multiplier = 1;
    myInt64 start, end;

    // Warm-up phase: we determine a number of executions that allows
    // the code to be executed for at least CYCLES_REQUIRED cycles.
    // This helps excluding timing overhead when measuring small runtimes.
    do {
        printf("num_runs: %ld, multiplier: %lf, cycles so far: %lf\n", num_runs, multiplier, cycles);
        num_runs = num_runs * multiplier;
        start = start_tsc();
        for (size_t i = 0; i < num_runs; i++) {
            synth(Ia, inputSize, outputSize, levels);           
        }
        end = stop_tsc(start);

        cycles = (double)end;
        multiplier = (CYCLES_REQUIRED) / (cycles);

    } while (multiplier > 2);


    // Actual performance measurements repeated REP times.
    // We simply store all results and compute medians during post-processing.
    printf("Run %d x %ld times for measurements...\n", REP, num_runs);
    double total_cycles = 0;
    for (size_t j = 0; j < REP; j++) {

        start = start_tsc();
        for (size_t i = 0; i < num_runs; ++i) {
            synth(Ia, inputSize, outputSize, levels);           
        }
        end = stop_tsc(start);

        cycles = ((double)end) / num_runs;
        total_cycles += cycles;
    }
    total_cycles /= REP;

    cycles = total_cycles;
    return  cycles; 
}



void vary_output_size(int *Ia) {
    FILE *file; 
    char *filename = "perf_output_size.csv";
    file = fopen(filename, "w+");

    fprintf(file, "output size, cycles\n");

    size_t choices_len = sizeof(OUTPUT_SIZE_CHOICES) / sizeof(int);
    for(size_t o = 0; o < choices_len; o++) {
        int outputSize = OUTPUT_SIZE_CHOICES[o];

        double perf = perf_test(&texture_synthesis, Ia, INPUT_SIZE, outputSize, LEVELS);
        
        fprintf(file, "%d, %lf\n", outputSize, perf);
    }
    fclose(file);

}

void vary_parameters(int *Ia) {
    FILE *file; 
    char *filename = "measurements/perf_measurements.csv";
    file = fopen(filename, "w+");

    fprintf(file, "input size, output size, levels, cycles\n"); // nbh size, upper nbh size,


    size_t n_in = sizeof(INPUT_SIZE_CHOICES) / sizeof(int);
    size_t n_out = sizeof(OUTPUT_SIZE_CHOICES) / sizeof(int);
    size_t n_lev = sizeof(LEVEL_NUM_CHOICES) / sizeof(int);

    for(int in_idx = 0; in_idx < n_in; in_idx++){
        int inputSize = INPUT_SIZE_CHOICES[in_idx];
        for(int out_idx = 0; out_idx < n_out; out_idx++){
            int outputSize = OUTPUT_SIZE_CHOICES[out_idx];
            for(int lev_idx = 0; lev_idx < n_lev; lev_idx++) {
                int levels = LEVEL_NUM_CHOICES[lev_idx];

                printf("Measure performance for Input Size %d, Output Size %d, with %d Levels\n", inputSize, outputSize, levels); 
                double perf = perf_test(&texture_synthesis, Ia, inputSize, outputSize, levels);
                fprintf(file, "%d, %d, %d, %lf\n", inputSize, outputSize, levels, perf);
            }
        }
    }

    fclose(file);

}





int main(int argc, char **argv) {
    // Check arguments
    if (argc != 3) {
        fprintf(stderr, "Usage: %s input.jpg output.jpg\n", argv[0]);
        return 1;
    }

    // INPUT IMAGE --> Ia
    // open input & check minimum input size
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
    // printf("%lf cycles\n", perf);

    // Measure time
    // double perf = perf_test(&texture_synthesis, Ia, INPUT_SIZE, OUTPUT_SIZE, LEVELS);
    // vary_output_size(Ia);
    vary_parameters(Ia);


    free(Ia);
    free(out8);
    return 0;
}




