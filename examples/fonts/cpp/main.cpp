#include <cstdio>

#include <nova/svg/svg.h>
#include <nova/vg/font.h>

int main() {
    nova::path("out").mkdirs();

    // Leave the installed fonts out: the text is the same on every machine. Fonts you add yourself and the fonts built
    // into the library are always used.
    nova::vg::set_system_fonts_enabled(false);

    // Register every face of a font file; it returns how many faces it added.
    std::printf("faces added: %d\n", nova::vg::add_font_file("DejaVuSans.ttf"));

    // Measure a run of text the way <text> lays it out, without building a document.
    nova::svg::text_metrics m = nova::svg::measure_text("Hello, nova", "DejaVu Sans", 16.f);
    std::printf("width %.1f, ascent %.1f, descent %.1f\n", m.width, m.ascent, m.descent);

    // A document that names the family draws with the font you added.
    auto doc = nova::svg::document::load_data(R"(
<svg xmlns="http://www.w3.org/2000/svg" width="160" height="40">
  <text x="8" y="26" font-family="DejaVu Sans" font-size="16">Hello, nova</text>
</svg>
)");
    doc->render_to_image(320).write_png("out/hello.png");
}
