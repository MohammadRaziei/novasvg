#include "doctest.h"

#include <cstdint>
#include <cstdio>
#include <string>

#include <nova/svg/svg.h>

using nova::svg::document;

namespace {

std::shared_ptr<document> load(const std::string& body)
{
    auto doc = document::load_data("<svg xmlns='http://www.w3.org/2000/svg' width='40' height='20'>" + body + "</svg>");
    REQUIRE(doc != nullptr);
    return doc;
}

nova::svg::element first(const document& doc, const std::string& selector)
{
    auto found = doc.query_selector_all(selector);
    REQUIRE(found.size() == 1);
    return found.front();
}

// "rrggbbaa" of a pixel of an 8-bit RGBA image.
std::string pixel(const nova::image& image, int x, int y)
{
    const std::uint8_t* p = image.data() + y * image.stride() + x * 4;
    char text[9];
    std::snprintf(text, sizeof(text), "%02x%02x%02x%02x", p[0], p[1], p[2], p[3]);
    return text;
}

std::string flat(const std::vector<nova::svg::attribute>& attributes)
{
    std::string text;
    for(const auto& attribute : attributes)
        text += attribute.name() + "=" + attribute.value() + ";";
    return text;
}

}

TEST_CASE("element::name is the tag as written, a included")
{
    auto doc = load("<rect id='r' width='4' height='4'/><linearGradient id='g'/><a id='a'><circle id='c' r='2'/></a>");
    CHECK(first(*doc, "#r").name() == "rect");
    CHECK(first(*doc, "#g").name() == "linearGradient");
    CHECK(first(*doc, "#c").name() == "circle");
    CHECK(first(*doc, "#a").name() == "a");
    CHECK(nova::svg::element().name().empty());
}

TEST_CASE("element::attributes lists the known ones in order, then the unknown ones sorted")
{
    auto doc = load("<rect id='r' x='1' data-z='9' width='4' data-a='1' fill='red' height='4'/>");
    CHECK(flat(first(*doc, "#r").attributes()) == "id=r;x=1;width=4;fill=red;height=4;data-a=1;data-z=9;");
}

TEST_CASE("element::attributes is a copy of the cascaded values")
{
    auto doc = load("<style>rect { fill: blue }</style><rect id='r' style='stroke:green' fill='red' width='4' height='4'/>");
    auto rect = first(*doc, "#r");
    const auto before = rect.attributes();
    CHECK(flat(before) == "id=r;stroke=green;fill=blue;width=4;height=4;");
    rect.set_attribute("x", "3");
    CHECK(flat(before).find("x=3") == std::string::npos);
    CHECK(flat(rect.attributes()).find("x=3") != std::string::npos);
}

TEST_CASE("the unknown attributes are read, written and removed")
{
    auto doc = load("<rect id='r' data-k='1' width='4' height='4'/>");
    auto rect = first(*doc, "#r");
    CHECK(rect.has_attribute("data-k"));
    CHECK(rect.attribute("data-k").value() == "1");
    rect.set_attribute("data-k", "2");
    rect.set_attribute("data-new", "x");
    CHECK(rect.attribute("data-k").value() == "2");
    CHECK(doc->query_selector_all("[data-new='x']").size() == 1);
    rect.remove_attribute("data-k");
    CHECK_FALSE(rect.has_attribute("data-k"));
    rect.remove_attribute("data-k");
    CHECK_FALSE(rect.has_attribute("data-k"));
}

TEST_CASE("remove_attribute puts the default back, whatever the source of the value")
{
    auto doc = load("<style>rect { fill: blue }</style><rect id='r' width='40' height='20' fill='red' rx='10'/>");
    auto image = doc->render_to_image();
    CHECK(pixel(image, 20, 10) == "0000ffff");
    CHECK(pixel(image, 0, 0).substr(6) == "00");

    auto rect = first(*doc, "#r");
    rect.remove_attribute("fill");
    rect.remove_attribute("rx");
    CHECK_FALSE(rect.has_attribute("fill"));
    image = doc->render_to_image();
    CHECK(pixel(image, 20, 10) == "000000ff");
    CHECK(pixel(image, 0, 0).substr(6) == "ff");
}

TEST_CASE("a null element has no attributes and removes nothing")
{
    nova::svg::element null;
    CHECK(null.attributes().empty());
    null.remove_attribute("fill");
}

TEST_CASE("a handle keeps its document alive")
{
    nova::svg::element rect;
    nova::svg::element root;
    nova::svg::node child;
    {
        auto doc = load("<g id='g'><rect id='r' width='4' height='4'/></g>");
        rect = first(*doc, "#r");
        root = doc->document_element();
        child = first(*doc, "#g").children().front();
    }  // the last shared_ptr<document> is gone
    CHECK(rect.name() == "rect");
    CHECK(rect.parent_element().name() == "g");
    CHECK(root.name() == "svg");
    CHECK(child.to_element().name() == "rect");
    CHECK(rect.bounding_box().w == doctest::Approx(4));
}

TEST_CASE("an attribute is a live handle: it sees changes, sets, removes and converts")
{
    auto doc = load("<circle id='c' cx='5' r='2' data-on='yes' data-n='x7'/>");
    auto circle = first(*doc, "#c");

    auto cx = circle.attribute("cx");
    REQUIRE(cx);
    CHECK(cx.name() == "cx");
    CHECK(cx.value() == "5");
    CHECK(cx.as_int() == 5);
    CHECK(cx.as_double() == doctest::Approx(5));
    circle.set_attribute("cx", "9");
    CHECK(cx.value() == "9");  // the handle was not a copy
    CHECK(cx.set_value("12"));
    CHECK(circle.attribute("cx").value() == "12");

    CHECK(circle.attribute("data-on").as_bool());
    CHECK_FALSE(circle.attribute("data-n").as_bool(true));  // it is there, and `x` is not a yes
    CHECK(circle.attribute("data-n").as_int(-1) == -1);  // not a number: the default
    CHECK(circle.attribute("data-absent").as_double(3.5) == doctest::Approx(3.5));

    CHECK(cx.remove());
    CHECK(cx.is_null());
    CHECK(cx.value().empty());
    CHECK_FALSE(cx.remove());
    CHECK(cx.set_value("4"));  // a null handle adds the attribute
    CHECK_FALSE(cx.is_null());
    CHECK(circle.attribute("cx").value() == "4");

    auto absent = circle.attribute("cy");
    CHECK(absent.is_null());
    CHECK(absent.name() == "cy");
    CHECK(absent == circle.attribute("cy"));
    CHECK(absent != cx);

    nova::svg::attribute none;
    CHECK(none.is_null());
    CHECK_FALSE(none.set_value("1"));
    CHECK(nova::svg::element().attribute("x").is_null());
    CHECK(circle.set_attribute("r", "3").value() == "3");
    CHECK(nova::svg::element().set_attribute("r", "3").is_null());
}

TEST_CASE("navigation: first_child, last_child, siblings and child(name)")
{
    auto doc = load("<g id='g'><rect id='a'/><circle id='b'/><rect id='c'/></g>"
                    "<text id='t'>one<tspan id='s'>two</tspan>three</text><g id='empty'/>");
    auto group = first(*doc, "#g");
    CHECK(group.first_child().to_element().attribute("id").value() == "a");
    CHECK(group.last_child().to_element().attribute("id").value() == "c");

    std::string walked;
    for(auto child = group.first_child(); child; child = child.next_sibling())
        walked += child.to_element().attribute("id").value();
    CHECK(walked == "abc");
    walked.clear();
    for(auto child = group.last_child(); child; child = child.previous_sibling())
        walked += child.to_element().attribute("id").value();
    CHECK(walked == "cba");

    CHECK(group.child("circle").attribute("id").value() == "b");
    CHECK(group.child("rect").attribute("id").value() == "a");  // the first one
    CHECK(group.child("ellipse").is_null());
    CHECK(doc->document_element().child("g").attribute("id").value() == "g");

    auto text = first(*doc, "#t");
    auto first_text = text.first_child();  // a text node in the middle of elements: siblings reach it too
    CHECK(first_text.is_text_node());
    CHECK(first_text.next_sibling().to_element().attribute("id").value() == "s");
    CHECK(first_text.next_sibling().next_sibling().is_text_node());
    CHECK(first_text.next_sibling().next_sibling().next_sibling().is_null());
    CHECK(first_text.previous_sibling().is_null());

    CHECK(first(*doc, "#empty").first_child().is_null());
    CHECK(first(*doc, "#empty").last_child().is_null());
    CHECK(doc->document_element().next_sibling().is_null());
    CHECK(doc->document_element().previous_sibling().is_null());
    CHECK(nova::svg::node().next_sibling().is_null());
    CHECK(nova::svg::element().first_child().is_null());
    CHECK(nova::svg::element().child("g").is_null());
}

TEST_CASE("an element novasvg does not know stays in the tree, with what it holds")
{
    auto doc = load("<title>T</title>"
                    "<metadata id='m' x:k='v' style='a:b'>hi<rdf:RDF><inner a='1'/></rdf:RDF><br></metadata>"
                    "<g id='g'><desc>d</desc><rect id='r' width='40' height='20' fill='red'/><use href='#m'/></g>");
    const auto root = doc->document_element();

    auto title = root.first_child().to_element();
    CHECK(title.name() == "title");
    CHECK(title.first_child().to_text_node().data() == "T");

    auto metadata = root.child("metadata");
    REQUIRE_FALSE(metadata.is_null());
    CHECK(metadata.name() == "metadata");
    CHECK(flat(metadata.attributes()) == "id=m;style=a:b;x:k=v;");  // id, class: properties; the rest as written
    CHECK(metadata.attribute("style").value() == "a:b");
    CHECK(metadata.set_attribute("x:k", "w").value() == "w");
    CHECK(metadata.attribute("x:k").value() == "w");
    CHECK(metadata.remove_attribute("style"));
    CHECK_FALSE(metadata.has_attribute("style"));

    CHECK(metadata.first_child().to_text_node().data() == "hi");
    auto rdf = metadata.first_child().next_sibling().to_element();
    CHECK(rdf.name() == "rdf:RDF");
    CHECK(rdf.child("inner").attribute("a").as_int() == 1);
    CHECK(rdf.next_sibling().to_element().name() == "br");

    CHECK(doc->query_selector_all("metadata").size() == 1);
    CHECK(doc->query_selector_all("#m").size() == 1);
    CHECK(doc->query_selector_all("inner").size() == 1);
    CHECK(doc->query_selector_all("foo").empty());
    CHECK(doc->query_selector_all("g > *").size() == 3);    // desc, rect and use
    CHECK(doc->query_selector_all("rect:nth-child(2)").size() == 1);  // desc counts
    CHECK(doc->query_selector_all("desc:first-child").size() == 1);
    CHECK(doc->query_selector_all("rdf").empty());
    CHECK(doc->element_by_id("m").name() == "metadata");

    // nothing of it is drawn, and a use does not draw it
    const auto image = doc->render_to_image();
    CHECK(pixel(image, 20, 10) == "ff0000ff");
    CHECK(pixel(image, 1, 1) == "ff0000ff");
}

TEST_CASE("an unknown element's end tag finds its start tag")
{
    auto doc = load("<a1><b1><c1/></a1><rect id='r' width='4' height='4'/>");
    CHECK(doc->query_selector_all("a1").size() == 1);
    CHECK(doc->query_selector_all("b1").size() == 1);
    CHECK(doc->query_selector_all("rect").size() == 1);
    CHECK(doc->query_selector_all("a1 > rect").empty());  // the rect is a sibling of a1, not inside it
}

TEST_CASE("the spelling of a, xlink:href and xml:space is kept")
{
    auto doc = load("<g id='g'/><a id='a' xlink:href='#g'><text id='t' xml:space='preserve'>x</text></a>"
                    "<use id='u1' xlink:href='#g'/><use id='u2' href='#g'/>");
    CHECK(first(*doc, "#a").name() == "a");
    CHECK(first(*doc, "#g").name() == "g");
    CHECK(flat(first(*doc, "#a").attributes()) == "id=a;xlink:href=#g;");
    CHECK(flat(first(*doc, "#u1").attributes()) == "id=u1;xlink:href=#g;");
    CHECK(flat(first(*doc, "#u2").attributes()) == "id=u2;href=#g;");
    CHECK(flat(first(*doc, "#t").attributes()) == "id=t;xml:space=preserve;");
    // either name finds it
    CHECK(first(*doc, "#u1").attribute("href").value() == "#g");
    CHECK(first(*doc, "#u2").attribute("xlink:href").value() == "#g");
    // setting by a name writes that name
    auto u2 = first(*doc, "#u2");
    u2.set_attribute("xlink:href", "#a");
    CHECK(flat(u2.attributes()) == "id=u2;xlink:href=#a;");
    u2.set_attribute("href", "#g");
    CHECK(flat(u2.attributes()) == "id=u2;href=#g;");
    // `a` and `g` are not the same tag for a selector
    CHECK(doc->query_selector_all("a").size() == 1);
    CHECK(doc->query_selector_all("g").size() == 1);
    CHECK(doc->query_selector_all("a:first-of-type").size() == 1);
    CHECK(doc->query_selector_all("g:first-of-type").size() == 1);
    // what a use instantiates is not part of the document: not a child, not found by a selector
    CHECK(first(*doc, "#u2").children().empty());
    CHECK(first(*doc, "#u2").first_child().is_null());
    CHECK(first(*doc, "#u2").last_child().is_null());
    CHECK(doc->query_selector_all("#g").size() == 1);
}

TEST_CASE("an unclosed unknown element does not swallow the rest of the document")
{
    const std::string head = "<svg xmlns='http://www.w3.org/2000/svg' width='40' height='20'>";
    // `<br>` is not XML: the end tag of the g finds no open unknown element of its name, so the load fails
    CHECK(document::load_data(head + "<g><br><rect width='4' height='4'/></g></svg>") == nullptr);
    // an unknown element closed by its own end tag after something left open inside it is fine
    CHECK(document::load_data(head + "<metadata><br></metadata><rect width='4' height='4'/></svg>") != nullptr);
    // and so is what an author writes right: `<br/>`
    CHECK(document::load_data(head + "<g><br/><rect width='4' height='4'/></g></svg>") != nullptr);
}

namespace {

std::string svg_head()
{
    return "<svg xmlns='http://www.w3.org/2000/svg' width='40' height='20'>";
}

std::shared_ptr<document> load_all(const std::string& text)
{
    auto doc = document::load_data(text);
    REQUIRE(doc != nullptr);
    return doc;
}

// Loading what to_svg() wrote draws the same, and writing that gives the same text.
void check_round_trip(const document& doc)
{
    const auto text = doc.to_svg();
    auto again = document::load_data(text);
    REQUIRE(again != nullptr);
    CHECK(again->to_svg() == text);
    const auto a = doc.render_to_image(40, 20);
    const auto b = again->render_to_image(40, 20);
    REQUIRE(a.stride() == b.stride());
    CHECK(std::equal(a.data(), a.data() + 20 * a.stride(), b.data()));
}

}

TEST_CASE("to_svg writes the sheets once and what a sheet gave is not written")
{
    auto doc = load_all(svg_head() + "<style>rect { fill: blue }</style>"
                                     "<rect id='r' width='4' height='4' fill='red' style='stroke:green'/></svg>");
    CHECK(doc->to_svg("") ==
          "<svg width=\"40\" height=\"20\" xmlns=\"http://www.w3.org/2000/svg\">"
          "<style><![CDATA[rect { fill: blue }]]></style>"
          "<rect id=\"r\" width=\"4\" height=\"4\" style=\"stroke:green\"/></svg>");
    check_round_trip(*doc);
}

TEST_CASE("to_svg keeps what set_attribute() changed winning over a stylesheet")
{
    auto doc = load_all(svg_head() + "<style>rect { fill: blue }</style>"
                                     "<rect id='r' width='40' height='20' style='stroke:green'/></svg>");
    first(*doc, "#r").set_attribute("fill", "#ffff00");
    first(*doc, "#r").set_attribute("width", "30");  // not a CSS property: a plain attribute
    CHECK(pixel(doc->render_to_image(), 5, 5) == "ffff00ff");
    CHECK(doc->to_svg("").find("<rect id=\"r\" width=\"30\" height=\"20\" style=\"stroke:green;fill:#ffff00 !important\"/>") != std::string::npos);
    auto again = load_all(doc->to_svg());
    CHECK(pixel(again->render_to_image(), 5, 5) == "ffff00ff");
    check_round_trip(*doc);
}

TEST_CASE("to_svg: text is not indented, foreignObject is as read, unknown elements and escapes are kept")
{
    auto doc = load_all(svg_head() +
        "<metadata><rdf:RDF a='1'>x &amp; y</rdf:RDF></metadata>"
        "<text id='t' x='1' y='10'>a <tspan>b</tspan>  c</text>"
        "<foreignObject width='20' height='10'><div xmlns=\"http://www.w3.org/1999/xhtml\">hi<br/>there</div></foreignObject>"
        "<g data-k='a&amp;b&quot;&#10;c'><use xlink:href='#t'/></g></svg>");
    const auto text = doc->to_svg();
    CHECK(text.find("<rdf:RDF a=\"1\">x &amp; y</rdf:RDF>") != std::string::npos);
    CHECK(text.find("<text id=\"t\" x=\"1\" y=\"10\">a <tspan>b</tspan>  c</text>") != std::string::npos);
    CHECK(text.find("<div xmlns=\"http://www.w3.org/1999/xhtml\">hi<br/>there</div></foreignObject>") != std::string::npos);
    CHECK(text.find("data-k=\"a&amp;b&quot;&#10;c\"") != std::string::npos);
    CHECK(first(*doc, "g").attribute("data-k").value() == "a&b\"\nc");
    CHECK(text.find("xmlns:xlink=\"http://www.w3.org/1999/xlink\"") != std::string::npos);  // added: xlink:href is used
    CHECK(text.find("<use xlink:href=\"#t\"/>") != std::string::npos);
    CHECK(text.find("\n    <rdf:RDF") != std::string::npos);  // elements only: indented
    check_round_trip(*doc);
}

TEST_CASE("to_svg: an a stays a, a use does not write what it instantiated, an empty indent is one line")
{
    auto doc = load_all(svg_head() + "<g id='g'><rect width='4' height='4'/></g><a><use href='#g'/></a></svg>");
    CHECK(doc->to_svg("") ==
          "<svg width=\"40\" height=\"20\" xmlns=\"http://www.w3.org/2000/svg\">"
          "<g id=\"g\"><rect width=\"4\" height=\"4\"/></g><a><use href=\"#g\"/></a></svg>");
    check_round_trip(*doc);
}

TEST_CASE("element::to_svg writes the element alone, every value it has now as an attribute")
{
    auto doc = load_all(svg_head() + "<style>rect { fill: blue }</style>"
                                     "<g id='g'><rect id='r' width='4' height='4' fill='red' style='stroke:green'/></g></svg>");
    CHECK(first(*doc, "#r").to_svg("") == "<rect id=\"r\" width=\"4\" height=\"4\" fill=\"blue\" stroke=\"green\"/>");
    CHECK(first(*doc, "#g").to_svg("") == "<g id=\"g\"><rect id=\"r\" width=\"4\" height=\"4\" fill=\"blue\" stroke=\"green\"/></g>");
    CHECK(nova::svg::element().to_svg().empty());
}

TEST_CASE("save_svg writes the file to_svg gives")
{
    auto doc = load_all(svg_head() + "<rect width='4' height='4'/></svg>");
    const std::string file = "test_element_attributes_save.svg";
    REQUIRE(doc->save_svg(file));
    auto read = document::load_file(file);
    REQUIRE(read != nullptr);
    CHECK(read->to_svg() == doc->to_svg());
    std::remove(file.c_str());
    CHECK_FALSE(doc->save_svg("no/such/directory/x.svg"));
}
