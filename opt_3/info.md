scalar replacement: Load -> compute -> store

Do ALL the "unroll by CHANNELS then do scalar replacement" that I can see.

Also,
1)
def precompute_Na_neighborhood: also removed unnecessary parameters `xs` and `ys`, and removed assignment to `Na` of `build_neighborhood` return value

2) in def find_best_match,
`int Ns[21][channels]`; becomes `int Ns[21*3]`;

`double C = match_neighborhood(&Na[(x*H+y)*21*channels], &Ns[0][0], nNs, channels);`
becomes
`double C = match_neighborhood(&Na[(x*H+y)*21*3], Ns, nNs);`

Output Size, 96
tsc_x86, 10694471634.600000


\
a future opt is to replace every single `channels` by `3`.
some other future opts are in `opt3/synth.c`, please ctrl+f `future opt` in `opt3/synth.c`