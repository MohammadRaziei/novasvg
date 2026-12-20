from pathlib import Path

import novasvg
import novasvg.fonts as fonts

out = Path("out")
out.mkdir(exist_ok=True)

# Leave the installed fonts out: the text is the same on every machine. Fonts you add yourself and the fonts built into
# the library are always used.
fonts.set_system_fonts_enabled(False)

# Register every face of a font file; it returns how many faces it added.
print("faces added:", fonts.add_font_file("DejaVuSans.ttf"))

# Measure a run of text the way <text> lays it out, without building a document.
m = fonts.measure_text("Hello, nova", "DejaVu Sans", 16)
print(f"width {m.width:.1f}, ascent {m.ascent:.1f}, descent {m.descent:.1f}")

# A document that names the family draws with the font you added.
doc = novasvg.Document.load_data("""
<svg xmlns="http://www.w3.org/2000/svg" width="160" height="40">
  <text x="8" y="26" font-family="DejaVu Sans" font-size="16">Hello, nova</text>
</svg>
""")
doc.render_to_image(width=320).write_png(out / "hello.png")
