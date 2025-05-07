import numpy as np
from PIL import Image

np.random.seed(0)
noise = np.random.randint(0, 255, (128,128), dtype=np.uint8)

# Save via Pillow
Image.fromarray(noise).save("initial_noise.jpg")
print("Wrote initial_noise.jpg (128x128 grayscale)")


# python3 gen_noise.py