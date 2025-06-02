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

# select optimizations
opt_selection = ['baseline' if arg == -1 or arg == 'baseline' or arg == 'b' else f'opt_{arg}' for arg in sys.argv[3:]]


# Cycle measurements
measurements = pd.read_csv(dir / timing_csv)
measurements = measurements.set_index('Output Size')
measurements = measurements.transpose()
measurements = measurements[opt_selection] if len(opt_selection) != 0 else measurements

# print(measurements)
# print(measurements.columns)
# print(list(measurements.columns))


x_axis = [int(n) for n in measurements.index]


# Op count
op_counts = pd.read_csv(dir / opcount_csv)
op_counts = op_counts.set_index('Output Size')
op_counts = op_counts.transpose()
op_counts = op_counts[opt_selection] if len(opt_selection) != 0 else op_counts
# print(type(op_counts))

# op_count = op_counts['Op Count'] #ops_per_output_size(x_axis)
# print(type(op_count))
# print(x_axis)
# print(op_count)

def performance_plot():
    fig, ax = plt.subplots() #figsize=(5,2.5))
    ax.set_xlabel('output size')
    ax.set_ylabel('Performance [ops / cycle]')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    for j, opt_ver in enumerate(list(measurements.columns)):
        cycles = measurements[opt_ver]
        ops = op_counts[opt_ver]
        color = colors[j]

        ax.plot(x_axis, [ops.iloc[i] / cycles.iloc[i] for i in range(len(x_axis))], color=color, linewidth=2, label=f"{opt_ver}")

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    plot_path = dir / f'{plot_name}_performance.png'
    fig.savefig(plot_path, bbox_inches='tight')
    plt.close(fig)
    print(f'Saved performance plot to: {plot_path}')




def runtime_plot(): 
    fig, ax = plt.subplots() #figsize=(5,2.5))
    ax.set_xlabel('output size')
    ax.set_ylabel('Runtime [cylces]')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    for j, opt_ver in enumerate(list(measurements.columns)):
        cycles = measurements[opt_ver]
        color = colors[j]

        ax.plot(x_axis, [cycles.iloc[i] for i in range(len(x_axis))], color=color, linewidth=2, label=f"{opt_ver}")

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    plot_path = dir / f'{plot_name}_runtimes.png'
    fig.savefig(plot_path, bbox_inches='tight')
    plt.close(fig)
    print(f'Saved runtime plot to: {plot_path}')


def opcount_plot():
    fig, ax = plt.subplots() #figsize=(5,2.5))
    ax.set_xlabel('output size')
    ax.set_ylabel('Number of Operations')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    for j, opt_ver in enumerate(list(measurements.columns)):
        ops = op_counts[opt_ver]
        color = colors[j]

        ax.plot(x_axis, [ops.iloc[i] for i in range(len(x_axis))], color=color, linewidth=2, label=f"{opt_ver}")

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    plot_path = dir / f'{plot_name}_cost.png'
    fig.savefig(plot_path, bbox_inches='tight')
    plt.close(fig)
    print(f'Saved opcount plot to: {plot_path}')


def performance_development(): 
    fig, ax = plt.subplots() #figsize=(5,2.5))
    ax.set_xlabel('Optimization Version')
    ax.set_ylabel('Performance [ops / cycle]')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    x_axis = list(measurements.columns)

    for j, outSize in enumerate(list(measurements.index)):
        color = colors[j]
        ops = op_counts.iloc[[j]].values.flatten().tolist()
        cycles = measurements.iloc[[j]].values.flatten().tolist()

        ax.plot(x_axis, [ops[i] / cycles[i] for i in range(len(x_axis))], color=color, linewidth=2, label=f"{outSize}")

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    plot_path = dir / f'{plot_name}_performance_development.png'
    fig.savefig(plot_path, bbox_inches='tight')
    plt.close(fig)
    print(f'Saved opcount plot to: {plot_path}')


def runtime_development():
    fig, ax = plt.subplots() #figsize=(5,2.5))
    ax.set_xlabel('Optimization Version')
    ax.set_ylabel('Runtime [cycles]')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    x_axis = list(measurements.columns)

    for j, outSize in enumerate(list(measurements.index)):
        color = colors[j]
        cycles = measurements.iloc[[j]].values.flatten().tolist()
        # print(type(cycles))
        # # print(x_axis)
        # print(cycles)
        # print(outSize)

        ax.plot(x_axis, cycles, color=color, linewidth=2, label=f"{outSize}")

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    plot_path = dir / f'{plot_name}_runtime_development.png'
    fig.savefig(plot_path, bbox_inches='tight')
    plt.close(fig)
    print(f'Saved opcount plot to: {plot_path}')

def cost_development(): 
    fig, ax = plt.subplots() #figsize=(5,2.5))
    ax.set_xlabel('Optimization Version')
    ax.set_ylabel('Number of Operations')
    colors = list(mcolors.TABLEAU_COLORS.keys())

    x_axis = list(measurements.columns)

    for j, outSize in enumerate(list(measurements.index)):
        color = colors[j]
        ops = op_counts.iloc[[j]].values.flatten().tolist()

        ax.plot(x_axis, ops, color=color, linewidth=2, label=f"{outSize}")

        # plt.show()
    ax.legend(loc='lower center', bbox_to_anchor=(0.5, 1.05),
            ncol=3, fancybox=True, shadow=False)
    plot_path = dir / f'{plot_name}_cost_development.png'
    fig.savefig(plot_path, bbox_inches='tight')
    plt.close(fig)
    print(f'Saved opcount plot to: {plot_path}')


def along_sizes(): 
    performance_plot()
    runtime_plot()
    opcount_plot()

def along_opts(): 
    performance_development()
    runtime_development()
    cost_development()



along_sizes()

if len(opt_selection) == 0: 
    along_opts()

# Call from the directory where you want the plots. 
# python3 path_to/timing/perf_plots.py csv_name plot_name
# argv[1] - csv_name: base of CSV filenames (result.csv, result_opCount.csv ==> argv[1] := result)
# argv[2] - plot_name: base of plot filenames (argv[2]==plot ==> plot_performance.png, plot_runtimes.png, plot_cost.png)
