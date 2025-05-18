Inline functions only for those in the actual computation
- inline match_neighborhood() in find_best_match()
- inline precompute_Na_neighborhood() in texture_synthesis(), and replce `W` with `wa[L]` 
- inline find_best_match() in texture_synthesis()

Output Size, 96
tsc_x86, 10212200796.200001



\
a future opt: def pixel_to_idx() becomes a MACRO `#define pixel_to_idx(x,y,size,c) ...)` so the compiler can eliminate the call overhead instead of inline the `pixel_to_idx` function