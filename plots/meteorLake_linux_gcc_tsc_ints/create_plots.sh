#!/bin/zsh

max_cost=3e11
max_perf=5.5
max_perf_vec=7.5
max_runt=2e11

# # Baseline
# python3 ../perf_plots.py combined plot_baseline b --perf_max $max_perf --cost_max $max_cost --runt_max $max_runt

# # Baseline --> opt_1
# # Precompute Na
# python3 ../perf_plots.py combined plot_b__1 b 0 1 --perf_max $max_perf --cost_max $max_cost --runt_max $max_runt

# # Baseline --> opt_3
# # Unroll channel loops + do scalar replacement
# python3 ../perf_plots.py combined plot_b__3 b 0 1 2 3 --perf_max $max_perf --cost_max $max_cost --runt_max $max_runt
# python3 ../perf_plots.py combined plot_1__3 1 2 3 --perf_max $max_perf --cost_max $max_cost --runt_max $max_runt

# Baseline --> opt_8
# Further optimize in different ways --> small improvements
python3 ../perf_plots.py combined plot_b__8 b 0 1 2 3 4 5 6a 7 8 --perf_max $max_perf --cost_max $max_cost --runt_max $max_runt
python3 ../perf_plots.py combined plot_1__8 1 2 3 4 5 6a 7 8 --perf_max $max_perf --cost_max $max_cost --runt_max $max_runt
# closeup (only for performance)
python3 ../perf_plots.py combined plot_b__8_closeup b 0 1 2 3 4 5 6a 7 8 --perf_min 2.0 --perf_max 4.5 --cost_max $max_cost --runt_max $max_runt
python3 ../perf_plots.py combined plot_1__8_closeup 1 2 3 4 5 6a 7 8 --perf_min 2.0 --perf_max 4.5 --cost_max $max_cost --runt_max $max_runt
rm plot_b__8_closeup_cost.png plot_b__8_closeup_runtimes.png
rm plot_1__8_closeup_cost.png plot_1__8_closeup_runtimes.png

# # Baseline --> opt_9
# # VECTORIZATION 
# # strategy: reordering channels
# python3 ../perf_plots.py combined plot_b__9 b 0 1 2 3 4 5 6a 7 8 9 --perf_max $max_perf_vec --cost_max $max_cost --runt_max $max_runt
# python3 ../perf_plots.py combined plot_1__9 1 2 3 4 5 6a 7 8 9 --perf_max $max_perf_vec --cost_max $max_cost --runt_max $max_runt


# # Baseline --> opt_11
# # VECTORIZATION
# # strategy: channels as they are
# python3 ../perf_plots.py combined plot__all --perf_max $max_perf_vec --cost_max $max_cost --runt_max $max_runt
# python3 ../perf_plots.py combined plot_1__11 1 2 3 4 5 6a 7 8 9 11 --perf_max $max_perf_vec --cost_max $max_cost --runt_max $max_runt --development