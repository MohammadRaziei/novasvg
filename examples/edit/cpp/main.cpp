#include <cstdio>

#include <nova/svg/svg.h>

int main() {
    nova::path("out").mkdirs();

    auto doc = nova::svg::document::load_data(R"(
<svg xmlns="http://www.w3.org/2000/svg" width="300" height="200">
  <title>Two shapes</title>
  <rect id="rect1" class="shape" x="50" y="50" width="100" height="100" fill="blue"/>
  <circle id="circle1" class="shape" cx="220" cy="100" r="40" fill="red"/>
</svg>
)");
    std::printf("%s: %.0fx%.0f\n", doc->title().c_str(), doc->width(), doc->height());

    // Find elements by id, or with a CSS selector.
    auto shapes = doc->query_selector_all(".shape");
    std::printf("%zu shapes: %s, %s\n", shapes.size(), shapes[0].name().c_str(), shapes[1].name().c_str());
    auto rect = doc->element_by_id("rect1");
    std::printf("fill before: %s\n", rect.attribute("fill").value().c_str());

    // Change them: an attribute at a time, or a style sheet for the whole document.
    rect.set_attribute("fill", "#00FF00");
    rect.set_attribute("stroke", "black");
    rect.set_attribute("stroke-width", "3");
    doc->element_by_id("circle1").attribute("r").set_value("55");   // the handle sees and writes the attribute
    doc->apply_style_sheet("circle { fill: purple; }");

    auto box = rect.bounding_box();
    std::printf("rect: x=%.0f y=%.0f w=%.0f h=%.0f\n", box.x, box.y, box.w, box.h);

    doc->render_to_image(300).write_png("out/edited.png");
    rect.render_to_image(100).write_png("out/rect.png");   // just this element
}
