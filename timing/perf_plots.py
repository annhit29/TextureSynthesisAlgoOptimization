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

op_count = op_counts['Op Count'] #ops_per_output_size(x_axis)
print(type(op_count))
# print(x_axis)
# print(op_count)

fig, ax = plt.subplots(figsize=(5,2.5))
ax.set_xlabel('output size')
ax.set_ylabel('P(n)')
colors = list(mcolors.TABLEAU_COLORS.keys())

for j, meas_method in enumerate(list(measurements.columns)):
    cycles = measurements[meas_method]
    color = colors[j]

    for i in range(len(x_axis)): 
        outSize = int(x_axis[i])
        P_n = op_count.iloc[i] / cycles.iloc[i]
        # print(f'for outSize = {int(x_axis[i])}: P_n = {op_count.iloc[i]} / {cycles.iloc[i]} = {P_n}')
        ax.plot(x_axis[i] , P_n , 'o', markersize=10, markeredgewidth=1, color=color, label="P_comp1("+str(x_axis[i])+")") #'#B55748'

    # plt.show()
    fig.savefig(meas_dir / f'{plot_name}.png', bbox_inches='tight')
    plt.close(fig)


# call: (from baseline or opt directory)
# python3 ../timing/perf_plots.py