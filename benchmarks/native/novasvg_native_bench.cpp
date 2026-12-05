// Drives novasvg through its own C++ API directly (nova::svg::document /
// stb::image) -- see manifest.h for the shared timing/manifest
// protocol every native_*_bench binary speaks.
//
// Before timing anything, one throwaway render pays novasvg's process-wide
// font-cache warm-up cost so that one-time cost doesn't land arbitrarily
// on whichever sample happens to render text first.

#include "manifest.h"
#include <nova/svg/svg.h>

int main(int argc, char** argv)
{
    if(argc < 3) {
        std::cerr << "usage: novasvg_native_bench <manifest.tsv> <runs>\n";
        return 2;
    }
    const auto jobs = bench::readManifest(argv[1]);
    const int runs = std::max(1, std::stoi(argv[2]));
    std::cout << "@@VERSION\t" << nova::svg::version_string() << "\n";

    {
        auto warm = nova::svg::document::load_data(
            "<svg xmlns='http://www.w3.org/2000/svg' width='1' height='1'>"
            "<text x='0' y='1'>x</text></svg>");
        if(warm)
            warm->render_to_image(1, 1, stb::color::transparent());
    }

    bench::runAll(jobs, runs, [](const bench::Job& job, bool isLast) {
        auto doc = nova::svg::document::load_file(job.svg_path);
        if(!doc)
            throw std::runtime_error("failed to load/parse SVG");
        auto image = doc->render_to_image(job.width, job.height, stb::color::transparent());
        if(image.empty())
            throw std::runtime_error("render_to_image returned an empty image");
        if(isLast)
            image.write_png(job.out_path);  // throws when the file cannot be written
        return true;
    });

    return 0;
}
