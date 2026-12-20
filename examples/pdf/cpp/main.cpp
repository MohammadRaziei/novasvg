#include <cstdio>
#include <fstream>

#include <nova/svg/svg.h>

int main() {
    nova::path("out").mkdirs();

    auto doc = nova::svg::document::load_file("nova.svg");

    // A one-page vector PDF at the size of the SVG. Shapes, masks and text stay vector.
    std::vector<uint8_t> pdf = doc->render_to_pdf();
    std::printf("vector: %.5s\n", reinterpret_cast<const char*>(pdf.data()));
    std::ofstream("out/nova.pdf", std::ios::binary).write(reinterpret_cast<const char*>(pdf.data()), static_cast<std::streamsize>(pdf.size()));

    // Or write the file directly. save_pdf returns false when nothing could be rendered or written.
    std::printf("saved: %s\n", doc->save_pdf("out/nova-saved.pdf") ? "True" : "False");

    // The raster mode makes the page one bitmap at the given resolution.
    std::printf("saved: %s\n", doc->save_pdf("out/nova-raster.pdf", nova::svg::document::pdf_mode::raster, 96.f) ? "True" : "False");

    // Letters as real text in a font subset instead of outlines (outlines is the default).
    std::printf("saved: %s\n", doc->save_pdf("out/nova-text.pdf", nova::svg::document::pdf_mode::vector, 192.f, nova::svg::document::pdf_text::embed) ? "True" : "False");
}
