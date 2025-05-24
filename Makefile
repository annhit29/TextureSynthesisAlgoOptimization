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
SRC = timing/timing.c

# List of supported optimization versions
OPTS = baseline opt_0 opt_1 opt_2 opt_3 opt_4 opt_5 opt_6 opt_7

# Arguments for runtime (override via command line if needed)
INPUT_IMG ?= inputs/input_textures/Green0000.jpg
# OUTPUT_IMG ?= opt_5/outputs/output.jpg
OUTPUT_IMG ?= $(OPT)/outputs/output.jpg
# RESULT_NAME ?= opt_5/result
RESULT_NAME ?= $(OPT)_result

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
opt_6:
	$(CC) $(CFLAGS) -DOPT_6A -o timing_opt_6 $(SRC) -lm
opt_7:
	$(CC) $(CFLAGS) -DOPT_7 -o timing_opt_7 $(SRC) -lm

# Run a compiled binary (e.g., `make run OPT=opt_2`)
run:
	@echo "Running: ./timing_$(OPT) $(INPUT_IMG) $(OUTPUT_IMG) $(RESULT_NAME)"
	./timing_$(OPT) $(INPUT_IMG) $(OUTPUT_IMG) $(RESULT_NAME)

# Clean all binaries
clean:
	rm -f timing_baseline timing_opt_*

.PHONY: all clean run $(OPTS)
