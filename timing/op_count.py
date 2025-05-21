INPUT_SIZE = 64
LEVELS = 5
LOWER_NBH_SIZE = 5 * 5 // 2
# TODO: is this sure to be the same as the one in the C code?
# const int neigh_w = 5;
# const int neigh_n = (2*neigh_w) + (neigh_w/2);
UPPER_NBH_SIZE = 3 * 3

OUTPUT_SIZES = [96, 128, 160, 192, 224, 256]
CHANNELS = 3

# iops of pixel_to_idx(): 2 Muls + 2 Add

def ops_gaussian_pyramid(sz, levels): 
    flops = 0
    iops = 0

    # memcpy sizeof(int) * sz * sz
    # TODO: memcpy(pyr[0], image, sizeof(int)*size*size*channels);

    ch = sz; cw = sz
    for L in range(1, levels): 
        # for i in range(0, ch): 
            # for j in range(0, cw): 
                # for c in range(0, channels):
                    # for ki in range(5): 
                        # for kj in range(5): 
        # index calc. + assign
        iops +=  (levels-1) * ch * cw * CHANNELS * 5*5 * (4 + 4 + 4) # 1 pixel_to_idx()
        flops += (levels-1) * ch * cw * CHANNELS * 5*5 * 2 # 1 Add + 1 Mul
        iops += 4 # blur[pixel_to_idx(i, j, cw, c)] = sum;

        # Downsample by 2 into pyr[L]
        ch //= 2
        cw //= 2
        iops += 2 # 2 Divs
        
        # for (int i = 0; i < nh; i++) {
        #     for (int j = 0; j < nw; j++) {
        #         for (int c = 0; c < channels; c++) {
        iops += ch * cw * CHANNELS * (4 * 2 + 2) # 2 pixel_to_idx() + 2 Muls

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
    # TODO: questions:
    # 1. Count greater/smaller operations?
    # 2. Count counter for loops?
    # 3. How to count for if/else?
    # 4. Should we count Adds, Muls, Divs, Mods, etc. separately?
    # 5. We don't need to consider assignment for either doubles or ints, real element or pointer, right?
    flops = 0; iops = 0

    # 0) dynamically allocate all pyramids and buffers
    # TODO: count memory allocation?

    # 1) init white noise of size outputSize
    # load noise w/ stbi_load.
    # generation of in initial Is (randomly generated or from initial_noise file)
    # TODO: count minor operations for loading noise?
    # e.g. char *noise_path = malloc(strlen("../inputs/initial_noise256.jpg")+1);

    # 2) make pyramids
    flga, iga = ops_gaussian_pyramid(size, levels)
    flops += flga; iops += iga

    flgs, igs = ops_gaussian_pyramid(outputSize, levels)
    flops += flgs; iops += igs

    # 3) synthesize from top level down
    for L in range (levels-1, -1, -1):
        fl_bestmatch, i_bestmatch = ops_find_best_match(size, levels, L)
        level_size = outputSize // (2**L)
        # for (int x = 0; x < hs[L]; x++) {
        #     for (int y = 0; y < ws[L]; y++) {
        flops += level_size * level_size * fl_bestmatch; 
        iops  += level_size * level_size * (i_bestmatch + 4) # TODO: why + 4?
        # TODO: count this?
        # for (int c = 0; c < channels; c++) {
        #     Gs[L][pixel_to_idx(x, y, ws[L], c)] = Ga[L][pixel_to_idx(bx, by, wa[L], c)];
        # }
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