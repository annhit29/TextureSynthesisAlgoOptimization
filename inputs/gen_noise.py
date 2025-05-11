import numpy as np
from PIL import Image

output_sizes = [96,128,160,192,224,256]

for side in output_sizes:
    chan = 3
    np.random.seed(0)
    noise = np.random.randint(0, 255, (side,side,chan), dtype=np.uint8)

    # Save via Pillow
    Image.fromarray(noise).save(f"initial_noise{side}.jpg")
    print(f"Wrote initial_noise.jpg ({side}x{side}, {chan} channels)")


# python3 gen_noise.py