from pathlib import Path

import novasvg

out = Path("out")
out.mkdir(exist_ok=True)

doc = novasvg.Document.load_data("""
<svg xmlns="http://www.w3.org/2000/svg" width="300" height="200">
  <title>Two shapes</title>
  <rect id="rect1" class="shape" x="50" y="50" width="100" height="100" fill="blue"/>
  <circle id="circle1" class="shape" cx="220" cy="100" r="40" fill="red"/>
</svg>
""")
print(f"{doc.title}: {doc.width:.0f}x{doc.height:.0f}")

# Find elements by id, or with a CSS selector.
shapes = doc.query_selector_all(".shape")
print(len(shapes), "shapes:", ", ".join(e.name for e in shapes))
rect = doc.element_by_id("rect1")
print("fill before:", rect.attribute("fill").value)

# Change them: an attribute at a time, or a style sheet for the whole document.
rect.set_attribute("fill", "#00FF00")
rect.set_attribute("stroke", "black")
rect.set_attribute("stroke-width", "3")
doc.element_by_id("circle1").attribute("r").value = "55"   # the handle sees and writes the attribute
doc.apply_style_sheet("circle { fill: purple; }")

box = rect.bounding_box
print(f"rect: x={box.x:.0f} y={box.y:.0f} w={box.w:.0f} h={box.h:.0f}")

doc.render_to_image(width=300).write_png(out / "edited.png")
rect.render_to_image(width=100).write_png(out / "rect.png")   # just this element
