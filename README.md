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
1. Go to directory of optimization version (Make sure you run the compile & run commands from there!!!!)
2. Compile: (Run without flag for baseline implementation.)
    ```
    gcc -std=c99 -O0 -D<FLAG_FOR_SYNTH_VER> -o timing ../timing/timing.c -lm 
    ```
3. Run: 
    ```
    ./timing ../inputs/input_textures/<input>.jpg outputs/<output>.jpg [measurement_filename]
    ```
    - argv[1]: input JPG image
    - argv[2]: name for the output JPG image
    - argv[3]: name for the measurments file. 
        Should be given without the `.csv` suffix!
        Optional: if not given, the output for the smallest output size is produced, but no measurements are taken. 
    


# Tests
## Test1: Test if the output of synth.py and synth.c is equal
1. Generate a fixed “initial_noise.jpg” from Python, which is our `Is` value
2. The Python synthesizer (synth.py) loads that `Is` instead of making a new random `Is`, and run synth.py: 
    ```
    python3 synth.py
    ```
3. The translated C version synthesizer (synth.c) loads that same `Is`, and run synth.c:
    ```
    gcc -std=c99 -O0 -o synth synth.c -lm
    ./synth input1.jpg output_c.jpg
    ```
4. `python3 compare.py output.jpg output_c.jpg`

If everything matches, we should see:
```
MSE: 0.0
Max absolute diff: 0
Wrote difference image to diff.jpg
```

## Test2: Test if the outputs of the optimization and the baseline are equal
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
