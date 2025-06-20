#include <string.h>

// #include "../synth.c"

// #define TEXTURE_SYNTHESIS "../baseline/synth.c" 
// #include TEXTURE_SYNTHESIS

// only enable perf if we’re on Linux && the user asked for it
#if defined(__linux__) && defined(USE_PERF) // use -DUSE_PERF to let HAVE_PERF be defined, so to enable perf_event_open
  #define HAVE_PERF
#endif

#if defined(OPT_5) || defined(OPT_6A) || defined(OPT_6B) || defined(OPT_7) || defined(OPT_8) || defined(OPT_9) || defined(OPT_10) || defined(OPT_11)
    #define OPT_5_PLUS
#endif

#ifdef OPT_5_PLUS
  // opt_5 version: texture_synthesis(int*Ia,int size,int outputSize,int levels)
  typedef int *(*synth_func)(int *Ia,
                            int  size,
                            int  outputSize,
                            int  levels);
  // helper macro: fills in only 4 args
  #define SYNTH_CALL(f, Ia, inSz, outSz, lvl)  f((Ia),(inSz),(outSz),(lvl))
#else
  // baseline + opt_0..opt_4: texture_synthesis(int*Ia,int size,int outputSize,int channels,int levels)
  typedef int *(*synth_func)(int *Ia,
                            int  size,
                            int  outputSize,
                            int  channels,
                            int  levels);
  // helper macro: inject CHANNELS
  #define SYNTH_CALL(f, Ia, inSz, outSz, lvl)  f((Ia),(inSz),(outSz),CHANNELS,(lvl))
#endif

#if !defined(OPT_9) || !defined(OPT_11)
    unsigned long vect_op_count = 0; 
    unsigned long scal_op_count = 0; 
    
    unsigned long vec_NA = 0; 
    unsigned long vec_0_5 = 0; 
    unsigned long vec_1 = 0; 
    unsigned long vec_2 = 0; 
    unsigned long vec_3 = 0; 
#endif
#ifndef OPT_9
    unsigned long scal_iadd = 0; 
    unsigned long scal_imul = 0; 
#endif

#ifdef OPT_0
    #include "../opt_0/synth.c"
    #define OPT_VER "opt_0"
#elif OPT_1
    #include "../opt_1/synth.c"
    #define OPT_VER "opt_1"  
#elif OPT_2
    #include "../opt_2/synth.c"
    #define OPT_VER "opt_2"
#elif OPT_3
    #include "../opt_3/synth.c"
    #define OPT_VER "opt_3"
#elif OPT_4
    #include "../opt_4/synth.c"
    #define OPT_VER "opt_4"
#elif OPT_5
    #include "../opt_5/synth.c"
    #define OPT_VER "opt_5"
#elif OPT_6A
    #include "../opt_6a/synth.c"
    #define OPT_VER "opt_6a"
#elif OPT_6B
    #include "../opt_6b/synth.c"
    #define OPT_VER "opt_6b"
#elif OPT_7
    #include "../opt_7/synth.c"
    #define OPT_VER "opt_7"
#elif OPT_8
    #include "../opt_8/synth.c"
    #define OPT_VER "opt_8"
#elif OPT_9
    #include "../opt_9/synth.c"
    #define OPT_VER "opt_9"
#elif OPT_10
    #include "../opt_10/synth.c"
    #define OPT_VER "opt_10"
#elif OPT_11
    #include "../opt_11/synth.c"
    #define OPT_VER "opt_11"
#else
    #include "../baseline/synth.c"
    #define OPT_VER "baseline"
#endif

// #define DEBUG
#ifdef DEBUG
    #define OUTPUT_SIZES 96
    // #define NUM_OUTPUT_SIZES 1
#else
    #define OUTPUT_SIZES 96, 128, 160, 192, 224, 256//, 288, 384
    // #define NUM_OUTPUT_SIZES 6
#endif

#ifdef __x86_64__
#include "tsc_x86.h"
#endif

#ifdef __aarch64__
#include "vct_arm.h"
#endif


int output_sizes[] = {OUTPUT_SIZES};


#define REP 4 // 10 // number of repetitions for measurements
#define MEASUREMENTS_DIR "measurements/"

// perf_event_open support
#ifdef HAVE_PERF
    // #define USE_PERF // <- just for testing whether perf_event_open works. Please use -DUSE_PERF to enable perf_event_open
    #define _GNU_SOURCE // used to enable access to GNU/Linux-specific extensions and traditional functions that were omitted from the POSIX standard when writing code.
    // https://stackoverflow.com/questions/5582211/what-does-define-gnu-source-imply 
    #include <sys/types.h> // for pid_t
    #include <unistd.h> // for syscall()
    #include <sys/ioctl.h> // for ioctl()
    #include <linux/perf_event.h> // for perf_event_attr, PERF_COUNT_HW_*
    #include <asm/unistd.h> // for __NR_perf_event_open
    #include <string.h> // for memset()
    #include <stdio.h> // for perror()
    static int perf_event_open(struct perf_event_attr *attr, pid_t pid, int cpu, int group_fd, unsigned long flags) {
        return syscall(__NR_perf_event_open, attr, pid, cpu, group_fd, flags);
    }
#endif

#ifdef __x86_64__
double perf_test_tsc(synth_func synth, int *Ia, int inputSize, int outputSize, int channels, int levels) {
    double cycles = 0.;
    myInt64 start, end;

    // Actual performance measurements repeated REP times.
    // We simply store all results and compute medians during post-processing.
    printf("Run %d times for measurements...\n", REP);
    double total_cycles = 0;
    for (size_t j = 0; j < REP; j++) {
        printf("Repetition %lu:\n", j); 

        start = start_tsc();
        SYNTH_CALL(synth, Ia, inputSize, outputSize, levels);           
        end = stop_tsc(start);
        cycles = ((double)end); 
        total_cycles += cycles;
    }
    total_cycles /= REP;

    cycles = total_cycles;
    return  cycles; 
}
#endif

#ifdef __x86_64__
#ifdef HAVE_PERF // only define perf_test_perf() when HAVE_PERF is set
// new: perf_event_open‐based tester
double perf_test_perf(synth_func synth,int *Ia, int inputSize, int outputSize, int channels, int levels){
  struct perf_event_attr attr;
  memset(&attr,0,sizeof(attr));
  attr.type = PERF_TYPE_HARDWARE;
  attr.size = sizeof(attr);
  attr.config = PERF_COUNT_HW_CPU_CYCLES;
  attr.disabled = 1;
  attr.exclude_kernel = 1;
  attr.exclude_hv = 1;

  int fd = perf_event_open(&attr, 0, -1, -1, 0);
  if (fd < 0) { perror("perf_event_open"); return -1; }

  double cycles = 0.;
  long num_runs = 1; // 100
  double multiplier = 1;
  uint64_t count; // total cycles for num_runs

  ssize_t ret; // for read() return value

  // warm-up loop (same logic as in tsc-based tester)
  do {
    printf("num_runs: %ld, multiplier: %lf, cycles so far: %lf\n", num_runs, multiplier, cycles);
    num_runs = num_runs * multiplier;
    ioctl(fd, PERF_EVENT_IOC_RESET, 0);
    ioctl(fd, PERF_EVENT_IOC_ENABLE, 0);
    for (size_t i = 0; i < num_runs; i++) {
      SYNTH_CALL(synth, Ia, inputSize, outputSize, levels);
    }
    ioctl(fd, PERF_EVENT_IOC_DISABLE, 0);

    ret = read(fd, &count, sizeof(count));
    if (ret < 0) {
        perror("read perf counter");
        close(fd);
        return -1;
    } else if (ret != sizeof(count)) {
        fprintf(stderr, "short read (got %zd bytes)\n", ret);
        close(fd);
        return -1;
    }

    cycles = (double)count;
    multiplier = (CYCLES_REQUIRED) / cycles;
  } while (multiplier > 2);

  // measured REP runs
  printf("Run %d x %ld times for measurements...\n", REP, num_runs);
  double total_cycles = 0.;

  for (size_t j=0; j<REP; j++) {
    ioctl(fd, PERF_EVENT_IOC_RESET,  0);
    ioctl(fd, PERF_EVENT_IOC_ENABLE, 0);
    for (long i=0; i<num_runs; i++) {
        SYNTH_CALL(synth, Ia, inputSize, outputSize, levels);
    }
    ioctl(fd, PERF_EVENT_IOC_DISABLE, 0);
    
    ret = read(fd, &count, sizeof(count));
    if (ret < 0) {
        perror("read perf counter");
        close(fd);
        return -1;
    } else if (ret != sizeof(count)) {
        fprintf(stderr, "short read (got %zd bytes)\n", ret);
        close(fd);
        return -1;
    }
    total_cycles += (double)count / num_runs;
  }
  close(fd);
  return total_cycles / REP;
}
#endif
#endif

#ifdef __aarch64__
double perf_test_vct(synth_func synth, int *Ia, int inputSize, int outputSize, int levels) {
    double cycles = 0.;
    TIMESTAMP start, end;

    // Actual performance measurements repeated REP times.
    // We simply store all results and compute medians during post-processing.
    printf("Run %d times for measurements...\n", REP);
    double total_cycles = 0;
    for (size_t j = 0; j < REP; j++) {
        printf("Repetition %lu: \n", j);
        start = start_vct();
        
        SYNTH_CALL(synth, Ia, inputSize, outputSize, levels);           
        end = stop_vct(start);
        cycles = ((double)end);
        total_cycles += cycles;
    }
    total_cycles /= REP;

    cycles = total_cycles;
    return  cycles; 
}
#endif

#ifdef __x86_64__
void measurements(int *Ia, FILE *file) {
//for Linux x86_64:
// #ifdef USE_PERF // use the flag -DUSE_PERF to switch between tsc and perf_event_open
#ifdef HAVE_PERF
    // fprintf(file, "perf_cycles");
    fprintf(file, OPT_VER);
    double (*tester)(synth_func,int*,int,int,int,int) = perf_test_perf;
#else // for non-Linux x86_64:
    // fprintf(file, "tsc_x86");
    fprintf(file, OPT_VER);
    double (*tester)(synth_func,int*,int,int,int,int) = perf_test_tsc;
#endif

    size_t output_sizes_len = sizeof(output_sizes) / sizeof(int);
    for (size_t o=0; o<output_sizes_len; o++) {
        int outputSize = output_sizes[o];
        double cycles = tester(&texture_synthesis, Ia, INPUT_SIZE, outputSize, CHANNELS, LEVELS);
        fprintf(file, ", %lf", cycles);
    }
    fprintf(file, "\n"); 
}
#endif

#ifdef __aarch64__
void measurements_vct(int *Ia, FILE *file){
    // fprintf(file, "vct_arm");
    fprintf(file, OPT_VER);
    size_t output_sizes_len = sizeof(output_sizes) / sizeof(int);
    for(size_t o = 0; o < output_sizes_len; o++){
        int outputSize = output_sizes[o];

        double cycles = perf_test_vct(&texture_synthesis, Ia, INPUT_SIZE, outputSize, LEVELS);

        printf("Cycles : %lf", cycles);
        fprintf(file, ", %lf", cycles);
    }
    fprintf(file,"\n");
}
#endif

void vary_output_size(int *Ia, char *file_name_measurements) {
    FILE *file; 
    char *filepath = malloc(strlen(file_name_measurements) + 5); 
    strcpy(filepath, file_name_measurements); 
    strcat(filepath, ".csv");
    file = fopen(filepath, "w+");
    free(filepath); 

    size_t output_sizes_len = sizeof(output_sizes) / sizeof(int);
    
    // print CSV header line
    fprintf(file, "Output Size");
    for (int i = 0; i < output_sizes_len; i++) {
        fprintf(file, ", %d", output_sizes[i]);
    }
    fprintf(file, "\n");
#ifdef __x86_64__
    measurements(Ia, file);
#endif
#ifdef __aarch64__
    measurements_vct(Ia, file);
#endif
    fclose(file);

}




// argv[1]: input.jpg
// argv[2]: output.jpg
// argv[3]: measurements_filename (without `.csv`-suffix)
int main(int argc, char **argv) {
    // Check arguments
    #ifdef OPCOUNT
    if (argc != 4) {
    #else
    if (argc != 3 && argc != 4) {
    #endif
        fprintf(stderr, "Usage: %s input.jpg output.jpg\n", argv[0]);
        return 1;
    }

    // INPUT IMAGE --> Ia
    // open input & check minimum input size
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

    size_t output_sizes_len = sizeof(output_sizes) / sizeof(int);

    #ifdef OPCOUNT
    // Prepare Op Count CSV file
    FILE *file_opcount; 
    char *filepath_opcount = malloc(strlen(argv[3]) + 13); 
    strcpy(filepath_opcount, argv[3]); 
    strcat(filepath_opcount, "_opCount.csv");
    file_opcount = fopen(filepath_opcount, "w+");
    printf("Print Op Counts to %s\n", filepath_opcount); 
    free(filepath_opcount); 

    FILE *file_instrmix; 
    char *filepath_instrmix = malloc(strlen(argv[3]) + 14); 
    strcpy(filepath_instrmix, argv[3]); 
    strcat(filepath_instrmix, "_instrMix.csv");
    file_instrmix = fopen(filepath_instrmix, "w+");
    printf("Print Instr Mix to %s\n", filepath_instrmix); 
    free(filepath_instrmix); 

    
    // print CSV header line
    fprintf(file_opcount, "Output Size");
    for (int i = 0; i < output_sizes_len; i++) {
        fprintf(file_opcount, ",%d", output_sizes[i]);
    }
    fprintf(file_opcount, "\n");
    // fprintf(file_opcount, "Op Count"); 
    fprintf(file_opcount, OPT_VER); 

    fprintf(file_instrmix, "Output Size,op_count,iop_count,flop_count,scal_op_count,vect_op_count,iadd_count,imul_count,idiv_count,imod_count,ishf_count,icmp_count,iother_vec_count,fadd_count,fmul_count,ffma_count,fother_vec_count,,%%iops,%%flops,%%scal_ops,%%vect_ops,,scal_iadd,scal_imul,vec_3, vec_2, vec_1, vec_0.5, vec_NA,,read_count\n");
    #endif
    

    // Output Synthesized Textures
    for(size_t o = 0; o < output_sizes_len; o++) {
        int output_size = output_sizes[o];

        #ifdef OPCOUNT
        // Reset op count
        printf("COUNT OPS FOR OUTPUT SIZE %d\n", output_size); 
        op_count = 0; 
        iadd_count = 0; imul_count = 0; idiv_count = 0; imod_count = 0; ishf_count = 0; icmp_count = 0; iother_vec_count = 0; 
        fadd_count = 0; fmul_count = 0; ffma_count = 0; fother_vec_count = 0; 
        read_count = 0; 
        #endif


        #ifdef OPT_5_PLUS
        int *out = texture_synthesis(Ia, INPUT_SIZE, output_size, LEVELS);
        #else
        int *out = texture_synthesis(Ia, INPUT_SIZE, output_size, CHANNELS, LEVELS);
        #endif

        // Convert to unsigned char and write jpg
        unsigned char *out8 = malloc(output_size*output_size*CHANNELS);
        for (int i = 0; i < output_size*output_size*CHANNELS; i++) 
            out8[i] = (unsigned char)out[i];

        char *outpath = malloc(strlen(argv[2]) + 8);  
        sprintf(outpath, "%s%d.jpg", argv[2],  output_size);
        
        if (!stbi_write_jpg(outpath, output_size, output_size, CHANNELS, out8, output_size)) {
            fprintf(stderr, "Error writing %s\n", outpath);
            return 1;
        }
        printf("Wrote synthesized texture to %s\n", outpath);

        #ifdef OPCOUNT
        // Write op count to opcount csv file
        fprintf(file_opcount, ",%lu", op_count);
        unsigned long iop_count = iadd_count + imul_count + idiv_count + imod_count + ishf_count + icmp_count + iother_vec_count;
        unsigned long flop_count = fadd_count + fmul_count + 2 * ffma_count + fother_vec_count; 
        double percent_iop = (double)iop_count / op_count * 100.0; 
        double percent_flop = (double)flop_count / op_count * 100.0; 
        double percent_scal = (double)scal_op_count / op_count * 100.0; 
        double percent_vect = (double)vect_op_count / op_count * 100.0; 
        fprintf(file_instrmix, "%d,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,,%lf,%lf,%lf,%lf,,%lu,%lu,%lu,%lu,%lu,%lu,%lu,,%lu\n", output_size, op_count, iop_count, flop_count, scal_op_count, vect_op_count, iadd_count, imul_count, idiv_count, imod_count, ishf_count, icmp_count, iother_vec_count, fadd_count, fmul_count, ffma_count, fother_vec_count, percent_iop, percent_flop, percent_scal, percent_vect, scal_iadd, scal_imul, vec_3, vec_2, vec_1, vec_0_5, vec_NA, read_count);
        #endif


        free(outpath);
        free(out); 
        free(out8);

    }

    #ifndef OPCOUNT
    // Measure time
    if (argv[3]) {
        vary_output_size(Ia, argv[3]);
    }
    #endif


    free(Ia);
    return 0;
}
