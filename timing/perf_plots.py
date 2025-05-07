import pandas as pd
import matplotlib.pyplot as plt

from team66.timing.flops import flops_total

# Fixed parameters
inSize = 64
levels = 3


measurements = pd.read_csv("perf_measurements_v5.csv")


x_axis = list(measurements.iloc[:, 1]) # Output size

T_n = list(measurements.iloc[:, 3]) # Cycles



fig, ax = plt.subplots(figsize=(5,2.5))

ax.set_xlabel('output size')
ax.set_ylabel('P(n)')

# ax.plot(x_axis, y_axis, color='tab:olive', linewidth=2, label='P(n) <= beta * I(n)')
for i in range(len(x_axis)): 
    outSize = x_axis[i]
    flops = flops_total(inSize, outSize, levels)
    P_n = flops / T_n[i]

    ax.plot(x_axis[i] , P_n , 'o', markersize=5, markeredgewidth=1, color='#B55748', label="P_comp1("+str(x_axis[i])+")")


# plt.show()

fig.savefig('performance_plot_v5.png', bbox_inches='tight')
plt.close(fig)
