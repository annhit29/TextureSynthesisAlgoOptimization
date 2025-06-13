import numpy as np
from PIL import Image

output_sizes = [96,128,160,192,224,256,288,384]
chan = 3

rng = np.random.default_rng() # seed = none seed = 42

for side in output_sizes:

    noise = rng.integers(low=0, high=255, size=(side, side, chan), dtype=np.uint8)
    
    # Save via Pillow
    Image.fromarray(noise).save(f"initial_noise{side}.jpg")
    print(f"Wrote initial_noise.jpg ({side}x{side}, {chan} channels)")


# python3 gen_noise.py