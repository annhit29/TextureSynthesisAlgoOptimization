#!/bin/zsh

# Baseline
python3 ../perf_plots.py combined plot_baseline b 

# Baseline --> opt_1
# Precompute Na
python3 ../perf_plots.py combined plot_b__1 b 0 1 

# Baseline --> opt_3
# Unroll channel loops + do scalar replacement
python3 ../perf_plots.py combined plot_b__3 b 0 1 2 3 

# Baseline --> opt_8
# Further optimize in different ways --> small improvements
python3 ../perf_plots.py combined plot_b__8 b 0 1 2 3 4 5 6a 7 8 
# closeup (only for performance)
python3 ../perf_plots.py combined plot_b__8_closeup b 0 1 2 3 4 5 6a 7 8 

# Baseline --> opt_9
# VECTORIZATION 
# strategy: reordering channels
python3 ../perf_plots.py combined plot_b__9 b 0 1 2 3 4 5 6a 7 8 9 


# Baseline --> opt_11
# VECTORIZATION
# strategy: channels as they are
python3 ../perf_plots.py combined plot__all