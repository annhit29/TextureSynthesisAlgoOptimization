```c
//opt_8 change: use int instead of double for kernel
static const int kernel_int[5][5] = {
    { 1,  4,  6,  4, 1 },
    { 4, 16, 24, 16, 4 },
    { 6, 24, 36, 24, 6 },
    { 4, 16, 24, 16, 4 },
    { 1,  4,  6,  4, 1 }
};
//opt_8 change: single reciprocal, a constant for "1/256"
static const double inv256 = 1.0 / 256.0;
```

make the precomputed kernel table from double to int and not divided by 256 every time. 
Compute 1/256 once and then multiply by this value: `* inv256` (line116-118)

And change all the p_i (line106-108) from double to unsigned char. sizeof(unsigned char) = 1 byte, so it is ranged from 0 to 255.
We use `unsigned char` because the input is in 0-255 range => avoid negative values && reduce memory usage (fewer bytes loaded)

\
Linux OS:

without fully-inlined:
Output Size, 96
tsc_x86, 8465831951.200000

Output Size, 96, 128, 160, 192, 224, 256
tsc_x86, 8392834179.400000, 14912314921.600000, 23899042873.400002, 33736979287.200001, 45751004381.000000, 59707047922.800003

\
fully-inlined:
Output Size, 96
tsc_x86, 10147717342.600000
