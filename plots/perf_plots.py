import sys
import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path
import matplotlib.colors as mcolors


# csv_name = "measurements.csv"
dir = Path(".") 
# csv_name = "runtime_measurements.csv"
# plot_name = "performance_plot"
csv_name = sys.argv[1]
plot_name = sys.argv[2]
timing_csv = f'{csv_name}.csv'
opcount_csv = f'{csv_name}_opCount.csv'


# Cycle measurements
measurements = pd.read_csv(dir / timing_csv)
measurements = measurements.set_index('Output Size')
measurements = measurements.transpose()

# print(measurements)
# print(measurements.columns)
# print(list(measurements.columns))


x_axis = [int(n) for n in measurements.index]


# Op count
op_counts = pd.read_csv(dir / opcount_csv)
op_counts = op_counts.set_index('Output Size')
op_counts = op_counts.transpose()
# print(type(op_counts))

# op_count = op_counts['Op Count'] #ops_per_output_size(x_axis)
# print(type(op_count))
# print(x_axis)
# print(op_count)

def performance_plot():
    fig, ax = plt.subplots(figsize=(5,2.5))
    ax.set_xlabel('output size')
    ax.set_ylabel('Performance [ops / cycle]')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    for j, opt_ver in enumerate(list(measurements.columns)):
        cycles = measurements[opt_ver]
        ops = op_counts[opt_ver]
        color = colors[j]

        for i in range(len(x_axis)): 
            P_n = ops.iloc[i] / cycles.iloc[i]
            # print(f'for outSize = {int(x_axis[i])}: P_n = {op_count.iloc[i]} / {cycles.iloc[i]} = {P_n}')
            ax.plot(x_axis[i] , P_n , 'o', markersize=10, markeredgewidth=1, color=color, label=f"{opt_ver}" if i == 0 else None) #'#B55748'

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    fig.savefig(dir / f'{plot_name}_performance.png', bbox_inches='tight')
    plt.close(fig)




def runtime_plot(): 
    fig, ax = plt.subplots(figsize=(5,2.5))
    ax.set_xlabel('output size')
    ax.set_ylabel('Runtime [cylces]')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    for j, opt_ver in enumerate(list(measurements.columns)):
        cycles = measurements[opt_ver]
        color = colors[j]

        for i in range(len(x_axis)): 
            T_n = cycles.iloc[i]
            # print(f'for outSize = {int(x_axis[i])}: P_n = {op_count.iloc[i]} / {cycles.iloc[i]} = {P_n}')
            ax.plot(x_axis[i] , T_n , 'o', markersize=10, markeredgewidth=1, color=color, label=f"{opt_ver}" if i == 0 else None) #'#B55748'

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    fig.savefig(dir / f'{plot_name}_runtimes.png', bbox_inches='tight')
    plt.close(fig)


def opcount_plot():
    fig, ax = plt.subplots(figsize=(5,2.5))
    ax.set_xlabel('output size')
    ax.set_ylabel('Number of Operations')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    for j, opt_ver in enumerate(list(measurements.columns)):
        ops = op_counts[opt_ver]
        color = colors[j]

        for i in range(len(x_axis)): 
            C_n = ops.iloc[i]
            # print(f'for outSize = {int(x_axis[i])}: P_n = {op_count.iloc[i]} / {cycles.iloc[i]} = {P_n}')
            ax.plot(x_axis[i] , C_n , 'o', markersize=10, markeredgewidth=1, color=color, label=f"{opt_ver}" if i == 0 else None) #'#B55748'

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    fig.savefig(dir / f'{plot_name}_cost.png', bbox_inches='tight')
    plt.close(fig)


performance_plot()
runtime_plot()
opcount_plot()

# Call from the directory where you want the plots. 
# python3 path_to/timing/perf_plots.py csv_name plot_name
# argv[1] - csv_name: base of CSV filenames (result.csv, result_opCount.csv ==> argv[1] := result)
# argv[2] - plot_name: base of plot filenames (argv[2]==plot ==> plot_performance.png, plot_runtimes.png, plot_cost.png)
