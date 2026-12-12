#include <iostream>

#include <nova/svg/svg.h>

int main()
{
    // the repository's data/ folder, found from this file: nova::path is a UTF-8 path with '/' on every system
    const nova::path input = STB_PATH_CWD.parent().parent() / "data" / "circle.svg";

    auto dom = nova::svg::document::load_file(input);
    if(!dom)
    {
        std::cerr << "Failed to load SVG: " << input.str() << "\n";
        return 1;
    }

    std::cout << "SVG size: " << dom->width() << "x" << dom->height() << "\n";
    return 0;
}
