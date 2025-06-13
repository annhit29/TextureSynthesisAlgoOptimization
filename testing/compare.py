import sys
import numpy as np
from PIL import Image

OUTPUT_SIZES = [96, 128, 160, 192, 224, 256] #, 288, 384

"""
MSE should be 0.

Max absolute diff should be 0.

diff.jpg will be all-black if both output images are identical.
"""
def mse(a, b):
    return np.mean((a.astype(float) - b.astype(float))**2)

def compare(img1, img2, size=None): 
    if img1.shape != img2.shape:
        print("Eumeum, Shapes differ:", img1.shape, img2.shape)
        sys.exit(1)

    error = img1.astype(int) - img2.astype(int)
    print("MSE:", mse(img1, img2))
    print("Max absolute diff:", np.max(np.abs(error)))

    # Save a visual “difference map”:
    diff = np.abs(error).astype(np.uint8)
    diff_filename = f"diff{size}.jpg" if size else 'diff.jpg'
    Image.fromarray(diff, mode="L").save(diff_filename)
    print(f"Wrote difference image to {diff_filename}")

    pass


if __name__ == "__main__":
    suff1 = (sys.argv[1])[-4:]
    suff2 = (sys.argv[2])[-4:]

    if suff1 == '.jpg' and suff2 == '.jpg': 
        img1 = np.array(Image.open(sys.argv[1]).convert("L"))
        img2 = np.array(Image.open(sys.argv[2]).convert("L"))

        compare(img1, img2)
    
    elif suff1 != '.jpg' and suff2 != '.jpg': 
        for size in OUTPUT_SIZES: 
            img1 = np.array(Image.open(f'{sys.argv[1]}{size}.jpg').convert("L"))
            img2 = np.array(Image.open(f'{sys.argv[2]}{size}.jpg').convert("L"))
            compare(img1, img2, size)
    
    else: 
        print("Bad arguments: should either both be .jpg or neither")


# USAGE: 
# for single images: 
# python3 compare.py output1.jpg output2.jpg 

# for series of all outputsizes: 
# python3 compare.py outputA outputB
# --> this will compare images names outputA<size>.jpg, outputB<size>.jpg for size in OUTPUT_SIZES


# MSE: 2007.785400390625
# Max absolute diff: 182
# Wrote difference image to diff.jpg
