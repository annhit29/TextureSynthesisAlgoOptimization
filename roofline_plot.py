#!/usr/bin/env python3
"""
plot_roofline_size256.py

– Reads all result_size_*.csv files (one per output size) in the current directory.
– Extracts iop_count and read_count for each of these variants:
    baseline, opt_1, opt_3, opt_4, opt_7, opt_9, opt_11.
– Reads runtimes from plots/meteorLake_linux_gcc_tsc_ints/combined.csv
  (wide format: first column “opt”, then one column per size).
– Filters to output size = 256 only.
– Computes:
     intensity   = iop_count / read_count
     performance = iop_count / runtime
– Draws a roofline:
     • raw memory roofline:        P = β · I,  β = 89.6/2.3
     • scalar roofline clipped:    P = min(β·I, πₛ), πₛ = 5
     • vector roofline clipped:    P = min(β·I, πᵥ), πᵥ = 12
– Plots each point with:
     • marker shape = variant (opt)  
     • color        = black  
– Builds one legend:
     • marker shapes → variant  
– Zooms plot to I ∈ [0,2], P ∈ [0,13].
"""

import glob
import re
import pandas as pd
import numpy as np
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D

# --- 1) Variants and marker shapes ---
variants = ['baseline','opt_1','opt_3','opt_4','opt_7','opt_9','opt_11']
marker_map = {
    'baseline': 'o',
    'opt_1':    's',
    'opt_3':    '^',
    'opt_4':    'v',
    'opt_7':    'D',
    'opt_9':    'P',
    'opt_11':   'X',
}

# --- 2) Read combined runtimes (wide format) ---
combined_path = 'plots/meteorLake_linux_gcc_tsc_ints/combined.csv'
combined_df = pd.read_csv(combined_path)

# Clean up column names
combined_df.columns = [c.strip() for c in combined_df.columns]
combined_df = combined_df.rename(columns={combined_df.columns[0]:'opt'})

# Filter to our variants
combined_df = combined_df[combined_df['opt'].isin(variants)]

# Melt to long form: one row per (opt, size, runtime)
size_cols = [c for c in combined_df.columns if c != 'opt']
runtimes = combined_df.melt(
    id_vars=['opt'],
    value_vars=size_cols,
    var_name='size',
    value_name='runtime'
)
runtimes['size'] = runtimes['size'].astype(int)

# --- 3) Read result_size CSVs and collect data ---
records = []
for fname in glob.glob('result_size_*.csv'):
    m = re.match(r'result_size_(\d+)\.csv', fname)
    if not m:
        continue
    size = int(m.group(1))
    if size != 256:
        continue
    df = pd.read_csv(fname)
    df = df[df['opt'].isin(variants)]
    for _, row in df.iterrows():
        opt = row['opt']
        iop = float(row['iop_count'])
        rd  = float(row['read_count']) if row['read_count'] != 0 else 1.0
        run = runtimes.loc[
            (runtimes['opt'] == opt) & (runtimes['size'] == size),
            'runtime'
        ].iat[0]
        intensity   = iop / rd
        performance = iop / run
        records.append({
            'opt': opt,
            'intensity': intensity,
            'performance': performance
        })

results = pd.DataFrame(records)

# --- 4) Compute roofline curves ---
I = np.linspace(0, 2, 500)                   # x-axis: I from 0 to 2
beta_factor = 89.6 / 2.3                     # ≃ 38.9565
beta = beta_factor * I                       # raw memory-bound line
pi_s = np.full_like(I, 5.0)                  # scalar peak
pi_v = np.full_like(I, 12.0)                 # vector peak

# --- 5) Plot ---
fig, ax = plt.subplots(figsize=(10, 6))

# Raw memory roofline
ax.plot(I, beta,
        linestyle='--', color='gray', linewidth=1.25,
        label=r'Memory roofline ($βI$)')

# Clipped scalar roofline
clip_s = np.minimum(beta, pi_s)
ax.plot(I, clip_s,
        linestyle='-', color='black', linewidth=1.5,
        label=r'Scalar roofline ($\min(βI,π_s)$)')

# Clipped vector roofline
clip_v = np.minimum(beta, pi_v)
ax.plot(I, clip_v,
        linestyle=':', color='black', linewidth=1.5,
        label=r'Vector roofline ($\min(βI,π_v)$)')

# Scatter data points (all black)
for _, pt in results.iterrows():
    ax.scatter(pt['intensity'],
               pt['performance'],
               marker=marker_map[pt['opt']],
               color='black',
               s=100,
               edgecolors='k',
               alpha=0.8)

# --- 6) Legend: variants only ---
variant_handles = [
    Line2D([], [], marker=marker_map[v], color='black', linestyle='None',
           markersize=8, label=v)
    for v in variants
]
ax.legend(handles=variant_handles,
          title='Variant (opt)',
          loc='lower right')

# --- 7) Axis limits, labels, grid ---
ax.set_xlim(0, 2)
ax.set_ylim(0, 13)
ax.set_xlabel(r'$I = \mathrm{iops} / \mathrm{bytes}$', fontsize=14)
ax.set_ylabel(r'$P = \mathrm{iops} / \mathrm{cycles}$', fontsize=14)
ax.set_title('Roofline Plot for Output Size 256', fontsize=16)
ax.grid(True, which='both', linestyle='--', linewidth=0.5)

plt.tight_layout()
plt.savefig('roofline_size256.png', dpi=300)
plt.show()
