from pathlib import Path

import novasvg
from novasvg import Color

out = Path("out")
out.mkdir(exist_ok=True)

doc = novasvg.Document.load_file("nova.svg")
print(f"{doc.width:.1f}x{doc.height:.1f}")

# The height follows the aspect ratio of the document when only the width is given.
image = doc.render_to_image(width=400, background_color=Color.white)
print(f"{image.width}x{image.height}")

image.write_png(out / "nova.png")
image.write_jpg(out / "nova.jpg", quality=90)
