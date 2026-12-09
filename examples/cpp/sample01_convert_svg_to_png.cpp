#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

#include <nova/svg/svg.h>

namespace {
    // Case-insensitive extension check
    bool has_svg_extension(const stb::path& file) {
        std::string ext = file.suffix().str();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        return ext == ".svg";
    }
}

int main() {
    const stb::path input_dir = STB_PATH_CWD.parent().parent() / "data";
    const stb::path output_dir = stb::path::cwd() / "output";

    // Create output directory if it doesn't exist
    output_dir.mkdirs();

    if (!input_dir.is_dir()) {
        std::cerr << "Error: Input directory does not exist: " << input_dir.str() << "\n";
        return 1;
    }

    std::cout << "Scanning for SVG files in: " << input_dir.str() << "\n\n";

    int success_count = 0;
    int failure_count = 0;

    // Iterate over all files in the input directory
    std::vector<stb::path> entries;
    input_dir.iterdir(entries);
    std::sort(entries.begin(), entries.end(), [](const stb::path& a, const stb::path& b) { return a.str() < b.str(); });  // iterdir has no order
    for (const stb::path& svg_path : entries) {
        if (!svg_path.is_file() || !has_svg_extension(svg_path)) {
            continue;  // Skip non-svg files and directories
        }

        const stb::path png_path = output_dir / svg_path.with_suffix(".png").name();

        std::cout << "Processing: " << svg_path.name().str() << " ... ";

        // Load svg dom
        auto dom = nova::svg::document::load_file(svg_path);
        if (!dom) {
            std::cerr << "FAILED (load)\n";
            failure_count++;
            continue;
        }

        // Render to a straight-alpha RGBA stb::image
        auto image = dom->render_to_image();
        if (image.empty()) {
            std::cerr << "FAILED (render)\n";
            failure_count++;
            continue;
        }

        // Write PNG
        try {
            image.write_png(png_path);
        } catch (const std::exception&) {
            std::cerr << "FAILED (write)\n";
            failure_count++;
            continue;
        }

        std::cout << "OK → " << png_path.name().str() << "\n";
        success_count++;
    }

    // Summary
    std::cout << "\n=== Conversion Summary ===\n";
    std::cout << "Success: " << success_count << "\n";
    std::cout << "Failed:  " << failure_count << "\n";
    std::cout << "Output directory: " << output_dir.str() << "\n";

    return (failure_count == 0) ? 0 : 1;
}
