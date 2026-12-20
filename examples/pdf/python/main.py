from pathlib import Path

import novasvg

out = Path("out")
out.mkdir(exist_ok=True)

doc = novasvg.Document.load_file("nova.svg")

# A one-page vector PDF at the size of the SVG. Shapes, masks and text stay vector.
pdf = doc.render_to_pdf()
print("vector:", pdf[:5].decode())
(out / "nova.pdf").write_bytes(pdf)

# Or write the file directly. save_pdf returns False when nothing could be rendered or written.
print("saved:", doc.save_pdf(out / "nova-saved.pdf"))

# The raster mode makes the page one bitmap at the given resolution.
print("saved:", doc.save_pdf(out / "nova-raster.pdf", mode=novasvg.PdfMode.RASTER, dpi=96))

# Letters as real text in a font subset instead of outlines (OUTLINES is the default).
print("saved:", doc.save_pdf(out / "nova-text.pdf", text=novasvg.PdfText.EMBED))
