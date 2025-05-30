# Compiler and flags
CC = gcc
OPT_LEVEL ?= native      # you can override to, e.g., "skylake-avx512"
CFLAGS = -std=c99                                        \
         -Ofast                                           \
         -march=$(OPT_LEVEL)                             \
         -flto                                            \
         -funroll-loops                                  \
         -fstrict-aliasing                               \
         -fomit-frame-pointer                            \
         -ftree-vectorize

# Source file
SRC = ../timing/timing.c

# List of supported optimization versions
OPTS = baseline opt_0 opt_1 opt_2 opt_3 opt_4 opt_5 opt_6a opt_7 opt_8 opt_9

# Arguments for runtime (override via command line if needed)
INPUT_IMG ?= Green0000.jpg
OUTPUT_IMG ?= output
RESULT_NAME ?= result

INPUT_PATH = ../inputs/input_textures/${INPUT_IMG}
OUTPUT_PATH = ../${OPT}/outputs/${OUTPUT_IMG}
RESULT_PATH = ../${OPT}/measurements/${RESULT_NAME}

# Default target: build all versions
all: $(OPTS)

# Individual compilation targets
baseline:
	$(CC) $(CFLAGS) -o timing_baseline $(SRC) -lm

opt_0:
	$(CC) $(CFLAGS) -DOPT_0 -o timing_opt_0 $(SRC) -lm

opt_1:
	$(CC) $(CFLAGS) -DOPT_1 -o timing_opt_1 $(SRC) -lm

opt_2:
	$(CC) $(CFLAGS) -DOPT_2 -o timing_opt_2 $(SRC) -lm

opt_3:
	$(CC) $(CFLAGS) -DOPT_3 -o timing_opt_3 $(SRC) -lm

opt_4:
	$(CC) $(CFLAGS) -DOPT_4 -o timing_opt_4 $(SRC) -lm

opt_5:
	$(CC) $(CFLAGS) -DOPT_5 -o timing_opt_5 $(SRC) -lm
opt_6a:
	$(CC) $(CFLAGS) -DOPT_6A -o timing_opt_6a $(SRC) -lm
opt_7:
	$(CC) $(CFLAGS) -DOPT_7 -o timing_opt_7 $(SRC) -lm
opt_8:
	$(CC) $(CFLAGS) -DOPT_8 -o timing_opt_8 $(SRC) -lm
opt_9:
	$(CC) $(CFLAGS) -DOPT_9 -o timing_opt_9 $(SRC) -lm

opcount_baseline:
	$(CC) $(CFLAGS) -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_0:
	$(CC) $(CFLAGS) -DOPT_0 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_1:
	$(CC) $(CFLAGS) -DOPT_1 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_2:
	$(CC) $(CFLAGS) -DOPT_2 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_3:
	$(CC) $(CFLAGS) -DOPT_3 -DOPCOUNT -o $@ $(SRC) -lm

opcount_opt_4:
	$(CC) $(CFLAGS) -DOPT_4 -DOPCOUNT -o $@ $(SRC) -lm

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

# Clean all binaries
clean:
	rm -f timing_baseline timing_opt_* opcount_*

.PHONY: all clean run $(OPTS)
