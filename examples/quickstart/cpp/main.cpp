#include <cstdio>
#include <filesystem>

#include <nova/svg/svg.h>

int main() {
    std::filesystem::create_directories("out");

    auto doc = nova::svg::document::load_file("nova.svg");
    std::printf("%.1fx%.1f\n", doc->width(), doc->height());

    // The height follows the aspect ratio of the document when only the width is given.
    stb::image image = doc->render_to_image(400, -1, stb::color(255, 255, 255, 255));
    std::printf("%dx%d\n", image.width(), image.height());

    image.write_png("out/nova.png");
    image.write_jpg("out/nova.jpg", 90);
}
