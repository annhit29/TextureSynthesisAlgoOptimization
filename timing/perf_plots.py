import sys
import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path
import matplotlib.colors as mcolors

# from flops import flops_total
# from op_count import ops_per_output_size

# csv_name = "measurements.csv"
meas_dir = Path("measurements")
# csv_name = "runtime_measurements.csv"
# plot_name = "performance_plot"
csv_name = sys.argv[1]
plot_name = sys.argv[2]
timing_csv = f'{csv_name}.csv'
opcount_csv = f'{csv_name}_opCount.csv'


# Cycle measurements
measurements = pd.read_csv(meas_dir / timing_csv)

measurements = measurements.set_index('Output Size')

measurements = measurements.transpose()

# print(measurements)
# print(measurements.columns)
# print(list(measurements.columns))


x_axis = [int(n) for n in measurements.index]


# Op count
op_counts = pd.read_csv(meas_dir / opcount_csv)
op_counts = op_counts.set_index('Output Size')
op_counts = op_counts.transpose()
print(type(op_counts))

# op_count = op_counts['Op Count'] #ops_per_output_size(x_axis)
# print(type(op_count))
# print(x_axis)
# print(op_count)

fig, ax = plt.subplots(figsize=(5,2.5))
ax.set_xlabel('output size')
ax.set_ylabel('P(n)')
colors = list(mcolors.TABLEAU_COLORS.keys())

for j, opt_ver in enumerate(list(measurements.columns)):
    cycles = measurements[opt_ver]
    ops = op_counts[opt_ver]
    color = colors[j]

    for i in range(len(x_axis)): 
        outSize = int(x_axis[i])
        P_n = ops.iloc[i] / cycles.iloc[i]
        # print(f'for outSize = {int(x_axis[i])}: P_n = {op_count.iloc[i]} / {cycles.iloc[i]} = {P_n}')
        ax.plot(x_axis[i] , P_n , 'o', markersize=10, markeredgewidth=1, color=color, label=f"{opt_ver}" if i == 0 else None) #'#B55748'

    # plt.show()
ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
          ncol=3, fancybox=True, shadow=False)
fig.savefig(meas_dir / f'{plot_name}.png', bbox_inches='tight')
plt.close(fig)




fig2, ax2 = plt.subplots(figsize=(5,2.5))
ax2.set_xlabel('output size')
ax2.set_ylabel('Performance [ops / cylce]')
colors = list(mcolors.TABLEAU_COLORS.keys())

for j, opt_ver in enumerate(list(measurements.columns)):
    cycles = measurements[opt_ver]
    ops = op_counts[opt_ver]
    color = colors[j]

    for i in range(len(x_axis)): 
        outSize = int(x_axis[i])
        T_n = cycles.iloc[i]
        # print(f'for outSize = {int(x_axis[i])}: P_n = {op_count.iloc[i]} / {cycles.iloc[i]} = {P_n}')
        ax2.plot(x_axis[i] , P_n , 'o', markersize=10, markeredgewidth=1, color=color, label=f"{opt_ver}" if i == 0 else None) #'#B55748'

    # plt.show()
ax2.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
          ncol=3, fancybox=True, shadow=False)
fig2.savefig(meas_dir / f'{plot_name}_runtimes.png', bbox_inches='tight')
plt.close(fig2)


# call: (from baseline or opt directory)
# python3 ../timing/perf_plots.py