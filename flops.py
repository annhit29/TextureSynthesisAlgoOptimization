

def flops_build_pyramid(sz, levels): 
    it = 0
    for L in range(1,levels): 
        it_fac = sz >> (L-1) # sz / (2 ** (L-1))
        # print(it_fac)
        it += it_fac * it_fac
    return it * 25 * 2

def flops_total(inSize, outSize, levels):
    flops_Ga = flops_build_pyramid(inSize, levels)
    flops_Gs = flops_build_pyramid(outSize, levels)
    it = 0
    for L in range(levels):
        in_fac = inSize >> L # inSize / (2 ** L)
        out_fac = outSize >> L # outSize / (2 ** L)
        # print(in_fac)
        # print(out_fac)
        it = in_fac * in_fac * out_fac * out_fac
    flops_synth = 3 * it

    return flops_Ga + flops_Gs + flops_synth


# print("Total flops for 64, 128, 3: ", flops_total(64, 128, 3))
# print("Total flops for 64, 256, 3: ", flops_total(64, 256, 3))

