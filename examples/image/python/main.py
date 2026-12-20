from pathlib import Path

import numpy as np
import novasvg
from novasvg import Color, Matrix

out = Path("out")
out.mkdir(exist_ok=True)

doc = novasvg.Document.load_file("nova.svg")
image = doc.render_to_image(width=200, background_color=Color.white)

# The image is 8-bit RGBA, straight alpha. numpy() is a view of its pixels, not a copy.
pixels = image.numpy()
print(pixels.shape, pixels.dtype)
pixels[:8, :, :] = (255, 0, 0, 255)   # a red bar across the top, written into the image itself
image.write_png(out / "bar.png")

# Encode in memory, no file in between.
print("png:", image.to_png()[1:4].decode())

# Draw the document onto an image of your own, blending over what is there. The matrix places and scales it.
canvas = novasvg.Image(np.full((120, 240, 4), 255, np.uint8))
doc.render(canvas, Matrix().translate(20, 10).scale(0.5))
canvas.write_png(out / "canvas.png")
