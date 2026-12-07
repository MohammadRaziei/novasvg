from pathlib import Path

import novasvg
from novasvg import Color

out = Path("out")
out.mkdir(exist_ok=True)

doc = novasvg.Document.load_from_file("nova.svg")
print(f"{doc.width:.1f}x{doc.height:.1f}")

# The height follows the aspect ratio of the document when only the width is given.
bitmap = doc.render_to_bitmap(width=400, background_color=Color.white())
print(f"{bitmap.width}x{bitmap.height}")

bitmap.write_to_png(str(out / "nova.png"))
bitmap.write_to_jpg(str(out / "nova.jpg"), quality=90)
