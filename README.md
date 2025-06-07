* Description
This is a python implementation for Fast Texture synthesis using Tree-structured Vector Quantization found here: https://dl.acm.org/doi/pdf/10.1145/344779.345009
- It only handles input images that have dimensions of the form $2^Lm$ where $L$ the levels of the pyramid used and m any integer.
- It only handles grayscale images but the project should be about colored images.
- It *hasn't* been thoroughly tested.

* Dependencies
- numpy
- matplotlib
- tqdm

# Create new optimization version
1. Copy & rename the folder Z_OPTIMIZATION_FOLDER
2. Replace the synth.c file with the previous version you want to improve on 
3. Define a flag for this version in the timing.c file

# Timing & measurements

## Using Make
Go to the `team66/build` directory and run the following commands from there. 

Compile: 
- `make`: compiles the baseline and all optimizations (both with and without op counting turned on)
- `make timing_<opt>`: compiles the version given by `<opt>`, where `<opt>` in {`baseline`, `opt_X`}
- `make opcount_<opt>`: compiles version `<opt>`, with op counting turned on

Run: 
- `make run OPT=<opt>`: runs the corresponding optimization
    - Uses `team66/inputs/input_textures/INPUT_IMG` as the input image
    - Writes the output texture for each size `<size>` to `team66/<opt>/outputs/OUTPUT_IMG<size>.jpg`
    - Writes the timing measurements into `team66/<opt>/measurements/RESULT_NAME.csv`
    
    where `INPUT_IMG`, `OUTPUT_IMG`, `RESULT_NAME` can be given as additional, optional arguments to `make run`
    Remember to `mkdir` `team66/<opt>/measurements` and `team66/<opt>/outputs` before running.
- `make run_opcount OPT=<opt>`: runs once for every size and writes the **op count** into `team66/<opt>/measurements/RESULT_NAME_opCount.csv`
- `make run_output OPT=<opt>`: same as above, but only outputs the generated textures and does not run the timing measurements

Clean: 
- `make clean`: removes all the binaries from the directory


## Without Make
1. Go to directory of optimization version (Make sure you run the compile & run commands from there!!!!) Eg: `cd opt_10`
2. If Linux OS:
    ```
    sudo cpupower frequency-set -g performance
    ```
    Else: skip this step
3. Compile: (Run without flag for baseline implementation.)
    ```
    gcc -std=c99 -O0 -D<FLAG_FOR_SYNTH_VER> -o timing ../timing/timing.c -lm 
    ```
4. Run: 
If Linux OS:
    ```
    taskset -c 0 ./timing ../inputs/input_textures/<input>.jpg outputs/<output> [measurements/<measurement_filename>]
    ```
Else:\
    ```
    ./timing ../inputs/input_textures/<input>.jpg outputs/<output> [measurements/<measurement_filename>]
    ```
    - argv[1]: input JPG image
    - argv[2]: path to + name for the output JPG image. 
        Should be given without the `.jpg` suffix!
    - argv[3]: path to + name for the measurments file. 
        Should be given without the `.csv` suffix!
        <b>Optional:</b> if not given, the output for the smallest output size is produced, but no measurements are taken. 
    


# Tests


## Test if the outputs of the optimization and the baseline are equal
(From the Team66 directory)

For comparing a single pair of output files: 
```
python3 testing/compare.py baseline/outputs/<output>.jpg opt_<FLAG_FOR_SYNTH_VER>/outputs/<output>.jpg
```

For comparing a series of files for each output size, with files named `<output><size>.jpg`
```
python3 testing/compare.py baseline/outputs/<output> opt_<FLAG_FOR_SYNTH_VER>/outputs/<output>
```

If everything matches, we should see (for each pair of compared files):
```
MSE: 0.0
Max absolute diff: 0
Wrote difference image to diff.jpg
```

\
\
Useful commands:
```
git stash
git pull origin timing
git stash pop
```



# Plots

## Merge results
Use **merge_csv.py** for merging the measurement results across optimizations.  
Call from `team_66/plots/experiment_subdir` where *experiment_subdir* is the directory for this experiment where you want the plots. 
```
python3 ../merge_csv.py <RESULT_NAME> <COMBINED_NAME>
```
This will  
- find all files `<OPT>/measurements/<RESULT_NAME>.csv` and combine them into a new CSV `<COMBINED_NAME>.csv` in *experiment_subdir*
- find all files `<OPT>/measurements/<RESULT_NAME>_opCount.csv` and combine them into a new CSV `<COMBINED_NAME>_opCount.csv` in *experiment_subdir*

## Plot results
Use *perf_plots.py*.  
Call from `team_66/plots/experiment_subdir` where *experiment_subdir* is the directory for this experiment where you want the plots. 

There are currently 6 types of plots available: 
- **Performance**
    - ***Performance Plot:***  
    x-axis: Output Size (96, ..., 256)  
    y-axis: Performance [ops / cycle]
    - ***Performance Development:***
    x-axis: Optimization Versions (baseline, opt_0, ...)
    y-axis: Performance [ops / cycle]
- **Cost (Op Count):**
    - ***Cost Plot:***  
    x-axis: Output Size (96, ..., 256)  
    y-axis: Cost [ops]
    - ***Cost Development:***
    x-axis: Optimization Versions (baseline, opt_0, ...)
    y-axis: Cost [ops]
- **Runtime:**
    - ***Runtime Plot:***  
    x-axis: Output Size (96, ..., 256)  
    y-axis: Runtime [cycles]
    - ***Runtime Development:***
    x-axis: Optimization Versions (baseline, opt_0, ...)
    y-axis: Runtime [cycles]


Run: 


With minimal arguments: 
```
python3 ../perf_plots.py <csv_name> <plot_name> 
```

With all arguments: 
```
python3 ../perf_plots.py <csv_name> <plot_name> <optX> <optY> ...  
        --perf_min p_min --perf_max p_max --cost_min c_min --cost_max c_max runt_min r_min --runt_max r_max
```

- `<csv_name>`: name stem of combined CSV file (`<COMBINED_NAME>` from above)
- `<plot_name>`: name stem for the plots that will be produced:  
    - *`<plot_name>`_cost_development.png*
    - *`<plot_name>`_cost.png*
    - *`<plot_name>`_performance_development.png*
    - *`<plot_name>`_performance.png*
    - *`<plot_name>`_runtime_development.png*
    - *`<plot_name>`_runtimes.png*
- `<optX> <optY> ...`: **Optional.**  Any selection of optimization numbers. Will only include the given optimizations in the plots.  
    Only the number, i.e., `0` for *opt_0*, `3` for *opt_3*, etc.  
    For *baseline*: `baseline` or `b` or `-1`
- The remaining arguments `perf_min`, `perf_max`, `cost_min`, `cost_max`, `runt_min`, `runt_max` are all **optional**.  
    They can be used to give lower and upper limits for the y-axis in the corresponding plots (e.g., `--perf_max 4.0` sets the y-axis range to (0.0, 4.0))  
    If max is given but min is not, min is set to 0.0 by default.  
    If neither flag is given, no defaults. Automatic matplot values are taken.  
    At the moment min will only be set ***if*** max is set. 

By default, the development plots will only be generated for calls *without* optimization selection given. Can be changed by uncommenting the last line. 

See *team66/plots/plots_presentation.sh* for usage examples. 



# Using Scripts for measuring, testing & plotting ALL optimizations
## Time measurements
In **build:** 
```
./run_measurements.sh <compiler>
```
where the desired compiler to use can be given as the `compiler` argument  
(If no compiler is given, it defaults to `gcc` – which for Mac is really ***clang***!)

## Testing
In **testing:** 
``` 
./test_all.sh <output>
```
where `output` is the name of the outputs that should be compared to the baseline (output96.jpg, ...), 
usually 'output'.

## Plotting
In **plots:** 
```
./merge_and_plot.sh <experiment_subdir> <result> <combined>
```
where
- `experiment_subdir` is the name of the subdirectory for the experiment, sth like `<CPU>_<OS>_<compiler>_<timing_fn>`
- `result` is the name stem of the individual optimization results, usually 'result'
- `combined` is the name you want for the created combined files