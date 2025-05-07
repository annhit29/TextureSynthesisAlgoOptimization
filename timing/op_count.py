

def gaussian_pyramid(sz, levels): 
    flops = 0
    ch, cw = sz
    for L in range(1,levels): 
        for i in range(0,ch): 
            for j in range(0, cw): 
                for ki in range(5): 
                    for kj in range(5): 
                        # index calculatins
                        flops += 2 # 1 Add + 1 Mul
        # index calc. + assign
        ch /= 2
        cw /= 2
    return (flops, -1)

def build_neighborhood(levels, L):
    flops = 0
    iops = 0
    if (L < levels - 1): 
        iops += 3 * 3
    neigh_n = 12
    for k in range(neigh_n):
        iops += 2
        # iops += 1 # count++
    if (L < levels - 1): 
        for k in range(9):
            iops += 2
            # iops += 1
    return (flops, iops)


