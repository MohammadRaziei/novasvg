#include "doctest.h"

#include <string>
#include <type_traits>

// Only novasvg headers: the nova:: names must be there without including anything of libstb by hand.
#include <nova/logging.h>
#include <nova/svg/svg.h>

// nova::image, color, matrix and path are other names for the libstb types, not copies of them.
static_assert(std::is_same_v<nova::image, stb::image>);
static_assert(std::is_same_v<nova::color, stb::color>);
static_assert(std::is_same_v<nova::matrix, stb::matrix>);
static_assert(std::is_same_v<nova::path, stb::path>);

TEST_CASE("the public API speaks nova:: types")
{
    auto doc = nova::svg::document::load_data(
        "<svg xmlns='http://www.w3.org/2000/svg' width='8' height='6'><rect width='8' height='6' fill='#ff0000'/></svg>");
    REQUIRE(doc);

    nova::image image = doc->render_to_image(8, 6, nova::color::white());
    CHECK(image.width() == 8);
    CHECK(image.height() == 6);

    const nova::matrix m = doc->document_element().global_matrix();
    CHECK(m.is_identity());
}

TEST_CASE("nova::logging is the logging of libstb")
{
    nova::logging::logger& lg = nova::logging::get_logger("novasvg");
    CHECK(&lg == &stb::logging::get_logger("novasvg"));

    const nova::logging::level before = lg.get_level();
    lg.set_level(nova::logging::level::error);
    CHECK(lg.is_enabled_for(nova::logging::level::error));
    CHECK_FALSE(lg.is_enabled_for(nova::logging::level::warning));
    lg.set_level(before);
}
