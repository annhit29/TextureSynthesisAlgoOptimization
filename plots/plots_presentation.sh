#!/bin/zsh

# Baseline
python3 ../perf_plots.py combined plot_baseline b --perf_max 2.0 --cost_max 3.0e11 --runt_max 3.0e11

# Baseline --> opt_1
# Precompute Na
python3 ../perf_plots.py combined plot_b__1 b 0 1 --perf_max 2.0 --cost_max 3.0e11 --runt_max 3.0e11

# Baseline --> opt_3
# Unroll channel loops + do scalar replacement
python3 ../perf_plots.py combined plot_b__3 b 0 1 2 3 --perf_max 2.0 --cost_max 3.0e11 --runt_max 3.0e11

# Baseline --> opt_8
# Further optimize in different ways --> small improvements
python3 ../perf_plots.py combined plot_b__8 b 0 1 2 3 4 5 6a 7 8 --perf_max 2.0 --cost_max 3.0e11 --runt_max 3.0e11
# closeup (only for performance)
python3 ../perf_plots.py combined plot_b__8_closeup b 0 1 2 3 4 5 6a 7 8 --perf_max 2.0 --cost_max 3.0e11 --runt_max 3.0e11 --perf_min 1.0

# Baseline --> opt_9
# VECTORIZATION 
# strategy: reordering channels
python3 ../perf_plots.py combined plot_b__9 b 0 1 2 3 4 5 6a 7 8 9 --perf_max 4.0


# Baseline --> opt_11
# VECTORIZATION
# strategy: channels as they are
python3 ../perf_plots.py combined plot__all