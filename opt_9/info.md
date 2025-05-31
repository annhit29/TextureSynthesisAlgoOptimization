**opt_9**
1. Reorder color channels from "RGBRGB..." to "RR...RGG...GBB...B". (The current version is without padding.)
2. For Ns, the order is "RR...RGG...GBB...B", each channel with nNs elements. Similar for each pNa. The whole Na is composed of H*W of pNa. (Normally nNs=21. But Note that nNs=12 if L==levels-1.)
3. Vectorization for the 5x5 convolution in gaussian_pyramids().
4. Vectorization for the sum of squared differences in (the used to be) find_best_match().


\
**Measurement on Ko-Wei's computer with Makefile**
1. With turbo boost DISABLED:

| Output Size | 96 | 128 | 160 | 192 | 224 | 256|
|---|---:|---:|---:|---:|---:|---:|
| opt_6a | 30021013459.200001 | 54289859695.200005 | 83528588049.000000 | 114367448584.800003 | 155374781175.399994 | 203163014767.800018 |
| opt_9 | 2660462548.800000 | 4754806663.000000 | 7778502866.600000 | 11020828078.600000 | 15542051432.800001 | 19205171226.200001 |
| speed up | 11.28413308 | 11.41789005 | 10.7383888 | 10.37739159 | 9.997057457 | 10.57855785

2. With turbo boost ENABLED:

| Output Size | 96 | 128 | 160 | 192 | 224 | 256|
|---|---:|---:|---:|---:|---:|---:|
| opt_6a | 26933695458.200001 | 46569013609.000000 | 74187456423.400009 | 106471112201.200012 | 145516436329.399994 | 187338640632.000000 |
| opt_9 | 2303676930.000000 | 4080734071.600000 | 6363394359.200001 | 9193204444.600000 | 12737074425.000000 | 18995490830.400002 |
| speed up | 11.6916114 | 11.4119207 | 11.65847223 | 11.58150162 | 11.42463579 | 9.862269015 |
