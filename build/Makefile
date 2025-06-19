# Compiler and flags
CC ?= gcc
OPT_LEVEL ?= native      # you can override to, e.g., "skylake-avx512"
CFLAGS = -std=c99                                        	\
		 -O3												\
		 -march=$(OPT_LEVEL)								\
         -flto                                            	\
         -funroll-loops                                  	\
         -fstrict-aliasing                               	\
         -fomit-frame-pointer                            	\
         -ftree-vectorize
# HWs: -O3 -march=skylake -fno-tree-vectorize -ffp-contract=off

# 		 -mavx2												\
		 -mfma												\

# Source file
SRC = ../timing/timing.c

# List of supported optimization versions
OPTS = baseline opt_0 opt_1 opt_2 opt_3 opt_4 opt_5 opt_6a opt_7 opt_8 opt_9 opt_11

# Arguments for runtime (override via command line if needed)
INPUT_IMG ?= Green0000.jpg
OUTPUT_IMG ?= output
RESULT_NAME ?= result

INPUT_PATH = ../inputs/input_textures/${INPUT_IMG}
OUTPUT_PATH = ../${OPT}/outputs/${OUTPUT_IMG}
RESULT_PATH = ../${OPT}/measurements/${RESULT_NAME}

# Default target: build all versions
all:  all_timing all_opcount
all_timing: $(addprefix timing_, $(OPTS))
all_opcount: $(addprefix opcount_, $(OPTS))

# Individual compilation targets
timing_baseline: $(SRC) ../baseline/synth.c
	$(CC) $(CFLAGS) -o $@ $(SRC) -lm

timing_opt_0: $(SRC) ../opt_0/synth.c
	$(CC) $(CFLAGS) -DOPT_0 -o $@ $(SRC) -lm

timing_opt_1: $(SRC) ../opt_1/synth.c
	$(CC) $(CFLAGS) -DOPT_1 -o $@ $(SRC) -lm

timing_opt_2: $(SRC) ../opt_2/synth.c
	$(CC) $(CFLAGS) -DOPT_2 -o $@ $(SRC) -lm

timing_opt_3: $(SRC) ../opt_3/synth.c
	$(CC) $(CFLAGS) -DOPT_3 -o $@ $(SRC) -lm

timing_opt_4: $(SRC) ../opt_4/synth.c
	$(CC) $(CFLAGS) -DOPT_4 -o $@ $(SRC) -lm

timing_opt_5: $(SRC) ../opt_5/synth.c
	$(CC) $(CFLAGS) -DOPT_5 -o $@ $(SRC) -lm

timing_opt_6a: $(SRC) ../opt_6a/synth.c
	$(CC) $(CFLAGS) -DOPT_6A -o $@ $(SRC) -lm

timing_opt_7: $(SRC) ../opt_7/synth.c
	$(CC) $(CFLAGS) -DOPT_7 -o $@ $(SRC) -lm

timing_opt_8: $(SRC) ../opt_8/synth.c
	$(CC) $(CFLAGS) -DOPT_8 -o $@ $(SRC) -lm

timing_opt_9: $(SRC) ../opt_9/synth.c
	$(CC) $(CFLAGS) -DOPT_9 -o $@ $(SRC) -lm

timing_opt_11: $(SRC) ../opt_11/synth.c
	$(CC) $(CFLAGS) -DOPT_11 -o $@ $(SRC) -lm


# Compile for Op Count
opcount_baseline: $(SRC) ../baseline/synth.c
	$(CC) $(CFLAGS) -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_0: $(SRC) ../opt_0/synth.c
	$(CC) $(CFLAGS) -DOPT_0 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_1: $(SRC) ../opt_1/synth.c
	$(CC) $(CFLAGS) -DOPT_1 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_2: $(SRC) ../opt_2/synth.c
	$(CC) $(CFLAGS) -DOPT_2 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_3: $(SRC) ../opt_3/synth.c
	$(CC) $(CFLAGS) -DOPT_3 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_4: $(SRC) ../opt_4/synth.c
	$(CC) $(CFLAGS) -DOPT_4 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_5: $(SRC) ../opt_5/synth.c
	$(CC) $(CFLAGS) -DOPT_5 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_6a: $(SRC) ../opt_6a/synth.c
	$(CC) $(CFLAGS) -DOPT_6A -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_7: $(SRC) ../opt_7/synth.c
	$(CC) $(CFLAGS) -DOPT_7 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_8: $(SRC) ../opt_8/synth.c
	$(CC) $(CFLAGS) -DOPT_8 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_9: $(SRC) ../opt_9/synth.c
	$(CC) $(CFLAGS) -DOPT_9 -DOPCOUNT -o $@ $(SRC) -lm
	
opcount_opt_11: $(SRC) ../opt_11/synth.c
	$(CC) $(CFLAGS) -DOPT_11 -DOPCOUNT -o $@ $(SRC) -lm

# Run a compiled binary (e.g., `make run OPT=opt_2`)
run: timing_$(OPT)
	@echo "Running: ./timing_$(OPT) $(INPUT_PATH) $(OUTPUT_PATH) $(RESULT_PATH)"
	./timing_$(OPT) $(INPUT_PATH) $(OUTPUT_PATH) $(RESULT_PATH)

run_output: timing_$(OPT)
	@echo "Running: ./timing_$(OPT) $(INPUT_PATH) $(OUTPUT_PATH)"
	./timing_$(OPT) $(INPUT_PATH) $(OUTPUT_PATH)

run_opcount: opcount_$(OPT)
	@echo "Running: ./opcount_$(OPT) $(INPUT_PATH) $(OUTPUT_PATH) $(RESULT_PATH)"
	./opcount_$(OPT) $(INPUT_PATH) $(OUTPUT_PATH) $(RESULT_PATH)

compiler_ver: 
	$(CC) --version

# Clean all binaries
clean:
	rm -f timing_baseline timing_opt_* opcount_*

del:
	rm -f ../result_size_*.csv

.PHONY: all clean run run_output run_opcount all_timing all_opcount compiler_ver
