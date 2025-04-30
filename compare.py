import sys
import numpy as np
from PIL import Image

"""
MSE should be 0.

Max absolute diff should be 0.

diff.jpg will be all-black if both output images are identical.
"""
def mse(a, b):
    return np.mean((a.astype(float) - b.astype(float))**2)

if __name__ == "__main__":
    py_img = np.array(Image.open(sys.argv[1]).convert("L"))
    c_img  = np.array(Image.open(sys.argv[2]).convert("L"))

    if py_img.shape != c_img.shape:
        print("Eumeum, Shapes differ:", py_img.shape, c_img.shape)
        sys.exit(1)

    error = py_img.astype(int) - c_img.astype(int)
    print("MSE:", mse(py_img, c_img))
    print("Max absolute diff:", np.max(np.abs(error)))

    # Save a visual “difference map”:
    diff = np.abs(error).astype(np.uint8)
    Image.fromarray(diff, mode="L").save("diff.jpg")
    print("Wrote difference image to diff.jpg")

# python3 compare.py output.jpg output_c.jpg 

# MSE: 2007.785400390625
# Max absolute diff: 182
# Wrote difference image to diff.jpg
