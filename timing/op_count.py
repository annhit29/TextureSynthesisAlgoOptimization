INPUT_SIZE = 64
LEVELS = 5
LOWER_NBH_SIZE = 5 * 5 // 2
UPPER_NBH_SIZE = 3 * 3

OUTPUT_SIZES = [96, 128, 160, 192, 224, 256]

def ops_gaussian_pyramid(sz, levels): 
    flops = 0
    iops = 0

    # memcpy sizeof(int) * sz * sz

    ch = sz; cw = sz
    for L in range(1,levels): 
        # for i in range(0,ch): 
            # for j in range(0, cw): 
                # for ki in range(5): 
                    # for kj in range(5): 
        iops +=  (levels-1) * ch * cw * 5*5 * (4 + 4 + 2) # index calculations
        flops += (levels-1) * ch * cw * 5*5 * 2 # 1 Add + 1 Mul
        # index calc. + assign
        # print("ch =", ch)
        # print("cw =", cw)
        ch //= 2
        cw //= 2
    return (flops, iops)

def ops_build_neighborhood(levels, L):
    flops = 0
    iops = 0
    if (L < levels - 1): 
        iops += 3 * 3
    
    neigh_n = 12
    # for k in range(neigh_n):
    iops += neigh_n * (3 + 3 + 3) # incl index comput.
    
    if (L < levels - 1): 
        # for k in range(9):
        iops += 9 * 16 # TODO: really?
    return (flops, iops)

def ops_match_neighbourhood(n): 
    # for i in range(n): 
    flops = n * 3 # 1 SUB + 1 MUL + 1 ADD
    return (flops, 0)

def ops_find_best_match(size_a, levels, L): 
    flops = 0; iops = 0

    flops_Ns, iops_Ns = ops_build_neighborhood(levels, L)
    flops += flops_Ns; iops  += iops_Ns

    H = size_a // (2 ** L)
    W = size_a // (2 ** L)

    flops_Na, iops_Na = ops_build_neighborhood(levels, L)
    n = LOWER_NBH_SIZE
    if L < levels - 1:
        n += UPPER_NBH_SIZE 
    flops_match, iops_match = ops_match_neighbourhood(n)

    # for x in range(H): 
    #     for y in range(W):
    flops += H * W * (flops_Na + flops_match)
    iops  += H * W * (iops_Na  + iops_match)

    return (flops, iops)

def ops_texture_synthesis(size, outputSize, levels):
    flops = 0; iops = 0
    # load noise w/ stbi_load
    # generation of in initial Is (randomly generated or from initial_noise file)
    flga, iga = ops_gaussian_pyramid(size, levels)
    flops += flga; iops += iga

    flgs, igs = ops_gaussian_pyramid(outputSize, levels)
    flops += flgs; iops += igs

    for L in range (levels-1, -1, -1):
        level_size = outputSize // (2**L)
        # for x in range(outputSize // (2**L)): 
            # for y in range(outputSize // (2**L)): 
        fl_bestmatch, i_bestmatch = ops_find_best_match(size, levels, L)
        flops += level_size * level_size * fl_bestmatch; 
        iops  += level_size * level_size * (i_bestmatch + 4)
    return (flops, iops)



def ops_per_output_size(output_sizes): 
    ops_list = []
    for output_size in output_sizes: 
        flops, iops = ops_texture_synthesis(size=INPUT_SIZE, outputSize=output_size, levels=LEVELS)
        ops_list.append(flops + iops)
    return ops_list



# print(ops_gaussian_pyramid(sz=96, levels=LEVELS))
# print(ops_build_neighborhood(LEVELS, 2))
# print(ops_match_neighbourhood(LOWER_NBH_SIZE + UPPER_NBH_SIZE))
# print(ops_find_best_match(size_a=INPUT_SIZE, levels=LEVELS, L=2))

# print(ops_texture_synthesis(size=64, outputSize=128, levels=5))