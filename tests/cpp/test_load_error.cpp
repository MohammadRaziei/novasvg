#include "doctest.h"

#include <string>

#include <nova/svg/svg.h>

// Why a load failed (nova::svg::load_error), the first-match query, and the pixel size at a scale.
namespace {
using nova::svg::document;
using nova::svg::load_error;

const char* const rect = "<svg xmlns='http://www.w3.org/2000/svg' width='%s' height='40'><rect id='a' class='k' width='5' height='5'/><rect id='b' class='k' width='9' height='9'/></svg>";

std::string svg_of(const std::string& width)
{
    std::string text(rect);
    text.replace(text.find("%s"), 2, width);
    return text;
}
}  // namespace

TEST_CASE("a file that is not there says it cannot be opened")
{
    load_error why;
    CHECK(document::load_file("this/file/does/not/exist.svg", &why) == nullptr);
    CHECK(why.reason == load_error::kind::cannot_open);
    CHECK(why.message.find("cannot open") != std::string::npos);
}

TEST_CASE("text that is not XML says where the parser stopped")
{
    load_error why;
    CHECK(document::load_data(std::string("<svg>\n<rect width='1'\n</svg>"), &why) == nullptr);
    CHECK(why.reason == load_error::kind::syntax);
    CHECK(why.line >= 2);  // the tag that is not closed is on line 2; the parser stops at the first byte it did not read, on 2 or just after
    CHECK(why.line <= 3);
    CHECK(why.column >= 1);
    CHECK(why.message.find("line " + std::to_string(why.line)) != std::string::npos);
}

TEST_CASE("well-formed XML without <svg> is its own reason")
{
    load_error why;
    CHECK(document::load_data(std::string("<html></html>"), &why) == nullptr);
    CHECK(why.reason == load_error::kind::no_svg);
    CHECK(why.line == 0);
}

TEST_CASE("the error is left alone on success, and a null pointer is allowed")
{
    load_error why;
    why.message = "kept";
    CHECK(document::load_data(svg_of("40"), &why) != nullptr);
    CHECK(why.message == "kept");
    CHECK(document::load_data(std::string("nope"), nullptr) == nullptr);
    CHECK(document::load_data("nope", 4) == nullptr);
    CHECK(document::load_data("nope", 0) == nullptr);  // a literal 0 length is not ambiguous
}

TEST_CASE("query_selector is the first match of query_selector_all, and null when there is none or the selector is bad")
{
    auto dom = document::load_data(svg_of("40"));
    REQUIRE(dom);
    const auto first = dom->query_selector(".k");
    REQUIRE_FALSE(first.is_null());
    CHECK(first.attribute("id").value() == "a");
    CHECK(dom->query_selector_all(".k").size() == 2);
    CHECK(dom->query_selector("#b").attribute("id").value() == "b");
    CHECK(dom->query_selector(".nothing").is_null());
    CHECK(dom->query_selector("[[").is_null());
}

TEST_CASE("scale multiplies the size and rounds it up, as every other size does")
{
    auto dom = document::load_data(svg_of("100.5"));
    REQUIRE(dom);
    CHECK(dom->render_to_image().width() == 101);                  // ceil(100.5)
    CHECK(dom->render_to_image(-1, -1, nova::color(), 1.5f).width() == 151);  // ceil(150.75); a cast to int would say 150
    CHECK(dom->render_to_image(-1, -1, nova::color(), 1.5f).height() == 60);
    CHECK(dom->render_to_image(-1, -1, nova::color(), 0.f).width() == 101);   // not positive means 1
    CHECK(dom->render_to_image(200, -1, nova::color(), 3.f).width() == 200);  // a given side wins; scale is ignored
}
