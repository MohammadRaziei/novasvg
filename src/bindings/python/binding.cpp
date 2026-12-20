#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <optional>
#include <nanobind/stl/string.h>
#include <nanobind/stl/string_view.h>
#include <nanobind/stl/vector.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/ndarray.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <stdexcept>
#include <string>
#include <vector>

// Include the main library header
#include "nova/svg/svg.h"
#include "nova/vg/font.h" // public: add_font_file()
#include "vg/canvas.h" // Transform, Path, ...
#include "vg/font.h"
#include "svg/svgelement.h" // private: foreignObject text measurement
#include <stb/nanobind/path.hpp>  // str | os.PathLike -> stb::path
#include <stb/nanobind/logging.hpp>  // stb::nanobind::logging_bridge

namespace nb = nanobind;
using namespace nb::literals;


// A loader of the library that says why it failed, as a Python exception: OSError for a file that cannot be opened, ValueError for the rest.
template<class Load>
std::shared_ptr<nova::svg::document> or_raise(Load&& load)
{
    nova::svg::load_error why;
    if(auto doc = load(&why))
        return doc;
    PyErr_SetString(why.reason == nova::svg::load_error::kind::cannot_open ? PyExc_OSError : PyExc_ValueError, why.message.c_str());
    throw nb::python_error();
}

NB_MODULE(novasvg_py, m) {
    m.doc() = "Python bindings for NovaSVG using nanobind";

    // Image, Matrix and Color are libstb's classes (nova::image is stb::image, nova::matrix is stb::matrix, nova::color is
    // stb::color), and InvalidColorError is its exception for them: importing the module registers all of them, so what
    // is taken and returned below is libstb.Image, libstb.Matrix and libstb.Color.
    nb::module_::import_("libstb");

    // The C++ loggers of novasvg ("novasvg", "novasvg.svg", "novasvg.pdf", "novasvg.font") write to Python's `logging` under the
    // same names. The bridge is installed from this module, not through libstb's Python module: a handler is only seen in the
    // registry of the libstb this extension is linked with, and on musllinux libstb_py has a static copy of the core of its own.
    stb::nanobind::logging_bridge(true, "novasvg");

    // --- Bind Static Utility Functions ---
    m.def("version_string", &nova::svg::version_string, "Get the library version as a string (e.g., '0.1.0').");
    m.def("add_font_face_from_file", &nova::vg::add_font_face_from_file, 
          "family"_a, "bold"_a, "italic"_a, "filename"_a,
          "Add a font face from a file to the cache.");
    
    // The bytes are copied, so the Python object may go away.
    m.def("add_font_face_from_data",
          [](const char* family, bool bold, bool italic, nb::bytes data) -> bool {
               return nova::vg::add_font_face_from_data(family, bold, italic, data.data(), data.size());
          },
          "family"_a, "bold"_a, "italic"_a, "data"_a,
          "Add a font face from a memory buffer (bytes) to the cache.");

    // --- Bind FontFace / Font (text measurement) ---
    // Exposes novasvg's own font stack (built on libstb's stb::font,
    // src/sources/vg/font.cpp) to Python, so callers that need
    // to measure text -- e.g. mermaidx computing label/box sizes before it
    // ever builds the svg -- can ask the exact same engine that will later
    // paint the glyphs, instead of hand-rolling a second TTF parser that
    // has to be kept in sync with it by hand.
    nb::class_<nova::vg::font_face>(m, "FontFace")
        .def(nb::init<>(), "Construct a null font face.")
        .def(nb::init<const char*>(), "filename"_a, "Load a font face directly from a font file (no cache involved).")
        .def("__init__", [](nova::vg::font_face* self, nb::bytes data) {
            new (self) nova::vg::font_face(data.data(), data.size());
        }, "data"_a, "Load a font face directly from a memory buffer (bytes), no cache involved.")
        .def("is_null", &nova::vg::font_face::is_null, "Check if the font face is null/invalid.")
        .def("__bool__", [](const nova::vg::font_face& face) { return !face.is_null(); })
        .def_prop_ro("units_per_em", &nova::vg::font_face::units_per_em,
             "Raw font design-unit space this face's own tables are defined in "
             "(e.g. head.unitsPerEm). Pair with advance_width_units()/ascent_units()/"
             "descent_units() to build a complete, size-independent advance table -- "
             "e.g. to hand text-measurement data to a JS engine that can't call back "
             "into Python per string (mermaidx's v8_engine does exactly this).")
        .def_prop_ro("ascent_units", &nova::vg::font_face::ascent_units, "Ascent in raw font design units (unscaled).")
        .def_prop_ro("descent_units", &nova::vg::font_face::descent_units, "Descent in raw font design units (unscaled).")
        .def("advance_width_units", [](const nova::vg::font_face& face, uint32_t codepoint) {
            return face.advance_width_units(static_cast<char32_t>(codepoint));
        }, "codepoint"_a, "Advance width of a single Unicode codepoint, in raw font design units (unscaled).")
        .def("kern_advance_units", [](const nova::vg::font_face& face, uint32_t first, uint32_t second) {
            return face.kern_advance_units(static_cast<char32_t>(first), static_cast<char32_t>(second));
        }, "first"_a, "second"_a,
           "Kerning adjustment between two consecutive codepoints, in raw font design units "
           "(unscaled) -- see FontFace::kernAdvanceUnits() in font.h for why this is a per-pair "
           "query rather than a bulk table like codepoints().")
        .def_prop_ro("notdef_advance_width_units", &nova::vg::font_face::notdef_advance_width_units,
             "The advance width used for any codepoint outside this font's cmap "
             "(glyph id 0, the \".notdef\" glyph) -- what advance_width_units() itself "
             "already falls back to for such a codepoint.")
        .def("codepoints", [](const nova::vg::font_face& face) {
            auto cps = face.codepoints();
            std::vector<uint32_t> out;
            out.reserve(cps.size());
            for(auto cp : cps)
                out.push_back(static_cast<uint32_t>(cp));
            return out;
        }, "Every Unicode codepoint this face's cmap maps to a glyph (see FontFace::codepoints() in font.h "
           "for exactly which cmap formats are covered -- virtually every real-world font).");

    m.def("get_font_face", [](const std::string& family, bool bold, bool italic) {
        return nova::vg::global_font_face_cache()->get_font_face(family, bold, italic);
    }, "family"_a, "bold"_a = false, "italic"_a = false,
       "Look up a font face previously registered via add_font_face_from_file/_data "
       "(falling back to novasvg's built-in generic-family table, e.g. \"sans-serif\").");

    m.def("get_font_face_for_family_stack", [](const std::string& family_stack, bool bold, bool italic) {
        return nova::vg::global_font_face_cache()->get_font_face_for_family_stack(family_stack, bold, italic);
    }, "family_stack"_a, "bold"_a = false, "italic"_a = false,
       "Resolve a CSS-style comma-separated font-family stack (e.g. "
       "'\"trebuchet ms\", verdana, arial, sans-serif') name by name: a face registered or "
       "installed under that exact name, then a metric-compatible substitute from novasvg's "
       "built-in table (case-insensitive, e.g. 'arial' -> Liberation Sans), then generic "
       "keywords. Names nothing matches are skipped; returns a null face if none resolve.");

    nb::class_<nova::vg::sized_font>(m, "Font")
        .def(nb::init<>(), "Construct a null font.")
        .def(nb::init<const nova::vg::font_face&, float>(), "face"_a, "size"_a,
             "Construct a font from a face at a given pixel size.")
        .def_prop_ro("ascent", &nova::vg::sized_font::ascent, "Ascent in pixels, at this font's size.")
        .def_prop_ro("descent", &nova::vg::sized_font::descent, "Descent in pixels (typically negative), at this font's size.")
        .def_prop_ro("height", &nova::vg::sized_font::height, "ascent - descent.")
        .def_prop_ro("line_gap", &nova::vg::sized_font::line_gap, "Recommended extra spacing between lines, in pixels.")
        .def_prop_ro("x_height", &nova::vg::sized_font::x_height, "Height of a lowercase 'x' glyph, in pixels.")
        .def_prop_ro("size", &nova::vg::sized_font::size, "The pixel size this font was constructed with.")
        .def_prop_ro("face", &nova::vg::sized_font::face, nb::rv_policy::reference_internal, "The underlying FontFace.")
        .def("is_null", &nova::vg::sized_font::is_null, "Check if the font is null/invalid.")
        .def("__bool__", [](const nova::vg::sized_font& font) { return !font.is_null(); })
        .def("measure_text", [](const nova::vg::sized_font& font, const std::string& text) {
            // Python str arrives as UTF-8 (nanobind's std::string conversion);
            // Font::measureText wants UTF-32, same as novasvg's own svg text
            // layout path (see svg_text_fragments_builder), so route through the
            // identical utf8ToU32() conversion for byte-for-byte consistency
            // with what novasvg will actually paint.
            auto u32text = nova::svg::utf8_to_u32(text);
            return font.measure_text(u32text);
        }, "text"_a, "Measure the advance width of a UTF-8 string, in pixels, at this font's size.");

    // nb::class_<Font> chain above ends with measure_text; attach glyph_boxes to it.
    m.attr("Font").attr("glyph_boxes") = nb::cpp_function(
        [](const nova::vg::sized_font& font, const std::string& text) {
            nb::list out;
            for(const auto& box : font.glyph_boxes(nova::svg::utf8_to_u32(text)))
                out.append(nb::make_tuple(box.pen, box.ink_left, box.ink_right, box.ink_top, box.ink_bottom));
            return out;
        }, nb::is_method(), "text"_a,
        "Per-glyph (pen_x, ink_left, ink_right, ink_top, ink_bottom) in pixels (top/bottom relative to the baseline, y down) for every glyph that has an outline "
        "(spaces are skipped), shaped by libstb, like measure_text().");

    m.def("set_system_fonts_enabled", &nova::vg::set_system_fonts_enabled, "enabled"_a,
          "Whether the fonts installed on the machine are used for text (True by default). Fonts you added yourself and the "
          "fonts built into the library are always used, so with this off a document is laid out and drawn the same on every "
          "machine. It can be changed at any time and takes effect on the next lookup.");
    m.def("system_fonts_enabled", &nova::vg::system_fonts_enabled, "The setting of set_system_fonts_enabled().");

    m.def("add_font_file", &nova::vg::add_font_file, "path"_a,
          "Register every face of a font file (.ttf, .otf, .ttc) with the font cache, under the family names the "
          "file declares. Returns how many faces were added; 0 when the file cannot be read.");

    nb::class_<nova::svg::text_metrics>(m, "TextMetrics")
        .def_ro("width", &nova::svg::text_metrics::width, "Advance of the whole text (kerning and ligatures included).")
        .def_ro("ascent", &nova::svg::text_metrics::ascent, "Baseline up to the top of the line box; never negative.")
        .def_ro("descent", &nova::svg::text_metrics::descent, "Baseline down to the bottom of the line box; never negative.")
        .def_ro("line_gap", &nova::svg::text_metrics::line_gap, "Extra leading between two lines.")
        .def("__repr__", [](const nova::svg::text_metrics& t) {
            return "TextMetrics(width=" + std::to_string(t.width) + ", ascent=" + std::to_string(t.ascent) +
                   ", descent=" + std::to_string(t.descent) + ", line_gap=" + std::to_string(t.line_gap) + ")";
        });
    // bool first: Python's True is also an int, and must stay `bold`, not weight 1.
    m.def("measure_text", nb::overload_cast<const std::string&, const std::string&, float, bool, bool>(&nova::svg::measure_text),
          "text"_a, "font_family"_a, "font_size"_a, "bold"_a = false, "italic"_a = false,
          "Measure one run of text the way <text> does: `font_family` is a CSS font-family list.");
    m.def("measure_text", nb::overload_cast<const std::string&, const std::string&, float, int, bool>(&nova::svg::measure_text),
          "text"_a, "font_family"_a, "font_size"_a, "weight"_a, "italic"_a = false,
          "The same for a numeric font-weight (a variable font is set to it).");
    m.def("is_valid_selector", &nova::svg::is_valid_selector, "selector"_a,
          "Whether Document.query_selector_all() understands the CSS selector. query_selector_all() returns [] for a "
          "selector that matches nothing and for one that is wrong; this tells the two apart.");

    m.def("measure_foreign_object", [](const std::string& html, const nova::vg::sized_font& font, std::optional<float> max_width,
                                       std::optional<std::string> family, bool bold, bool italic) {
        auto renderer = nova::svg::default_foreign_object_renderer();
        if(!renderer)
            throw std::runtime_error("novasvg was built without the simple foreignObject renderer");
        nova::svg::foreign_object_size size;
        if(auto measured = nova::svg::measure_foreign_object(*renderer, html, font, family.value_or(std::string()), bold ? 700 : 400, italic, max_width.value_or(-1.f)))
            size = *measured;
        nb::dict result;
        result["height"] = size.height;
        result["width"] = size.width;
        result["line_count"] = size.line_count;
        result["line_height"] = size.line_height;
        return result;
    }, "html"_a, "font"_a, "max_width"_a = nb::none(), "family"_a = nb::none(), "bold"_a = false, "italic"_a = false,
       "Height/width (and line count/line-height) novasvg will use when painting <foreignObject> "
       "content, computed WITHOUT rendering -- the exact same logic ForeignObjectSimple::render() "
       "itself uses (see measureForeignObjectContent() in svgelement.h), so a caller building the "
       "SVG's own layout (e.g. mermaidx's headless JS DOM shim sizing a node box for an HTML label) "
       "can ask novasvg what size it will need instead of guessing separately. "
       "Text soft-wraps only if the HTML's own CSS `white-space` allows it (not `nowrap`/`pre`), "
       "at `max_width` (px) if given, else at the px `width`/`max-width` the HTML itself declares "
       "-- the same rule render() applies at the foreignObject's own width, so layout and paint "
       "agree. Bold and italic runs (<b>, <strong>, <i>, <em>, inline font-weight / font-style) are "
       "measured with the faces they are painted with when `family` is given: `font` is then the face of "
       "the base style (`bold` / `italic` say which it is) and the other variants are looked up in `family` "
       "exactly as SVG <text> looks them up. Without `family` every run is measured with `font` alone, as "
       "if it had no bold or italic in it. "
       "Returns {'height': float, 'width': float, 'line_count': int, 'line_height': float}; "
       "'width' is the widest resulting line.");

    // --- Bind Box Class ---
    nb::class_<nova::vg::box>(m, "Box")
        .def(nb::init<>(), "Construct a box with zero dimensions.")
        .def(nb::init<float, float, float, float>(), "x"_a, "y"_a, "w"_a, "h"_a, "Construct a box with position and size.")
        .def_rw("x", &nova::vg::box::x, "X-coordinate of the box.")
        .def_rw("y", &nova::vg::box::y, "Y-coordinate of the box.")
        .def_rw("w", &nova::vg::box::w, "Width of the box.")
        .def_rw("h", &nova::vg::box::h, "Height of the box.")
        .def("transform", &nova::vg::box::transform, "matrix"_a, "Transform the box by a matrix in place.")
        .def("transformed", &nova::vg::box::transformed, "matrix"_a, "Return a new transformed box.");

    // --- Bind node Class ---
    nb::class_<nova::svg::node>(m, "Node")
        .def("is_text_node", &nova::svg::node::is_text_node, "Check if the node is a text node.")
        .def("is_element", &nova::svg::node::is_element, "Check if the node is an element node.")
        .def("to_text_node", &nova::svg::node::to_text_node, "Convert the node to a TextNode.")
        .def("to_element", &nova::svg::node::to_element, "Convert the node to an Element.")
        .def("next_sibling", &nova::svg::node::next_sibling, "The next node among the parent's children; null for the last one.")
        .def("previous_sibling", &nova::svg::node::previous_sibling, "The previous node among the parent's children; null for the first one.")
        .def("parent_element", &nova::svg::node::parent_element, "Get the parent element.")
        .def("is_null", &nova::svg::node::is_null, "Check if the node is null.")
        .def("__bool__", &nova::svg::node::operator bool, "Check if the node is valid.")
        .def("__eq__", &nova::svg::node::operator==, "Check equality.")
        .def("__ne__", &nova::svg::node::operator!=, "Check inequality.");

    // --- Bind text_node Class ---
    nb::class_<nova::svg::text_node, nova::svg::node>(m, "TextNode")
        .def(nb::init<>(), "Construct a null text node.")
        .def("data", &nova::svg::text_node::data, nb::rv_policy::reference, "Get the text content.")
        .def("set_data", &nova::svg::text_node::set_data, "data"_a, "Set the text content.");

    // --- Bind attribute Class ---
    nb::class_<nova::svg::attribute>(m, "Attribute")
        .def(nb::init<>(), "Construct a null attribute.")
        .def_prop_ro("name", &nova::svg::attribute::name, "The name the attribute is written with (`stroke-width`, `data-id`).")
        .def_prop_rw("value", &nova::svg::attribute::value,
                     [](nova::svg::attribute& self, const std::string& value) { self.set_value(value); },
                     "The current value; assigning sets it (and adds the attribute if the element has none).")
        .def("is_null", &nova::svg::attribute::is_null, "True if the element has no attribute of this name now.")
        .def("__bool__", [](const nova::svg::attribute& self) { return !self.is_null(); })
        .def("remove", &nova::svg::attribute::remove, "Remove the attribute; False if it was null.")
        .def("as_int", &nova::svg::attribute::as_int, "default"_a = 0, "The value as an int, or `default` if it is null or not a whole number.")
        .def("as_double", &nova::svg::attribute::as_double, "default"_a = 0.0, "The value as a float, or `default` if it is null or not a number.")
        .def("as_bool", &nova::svg::attribute::as_bool, "default"_a = false, "The value as a flag (`1`, `t`, `T`, `y`, `Y` first letter mean True), or `default` if null.")
        .def("__eq__", &nova::svg::attribute::operator==, "Check equality.")
        .def("__ne__", &nova::svg::attribute::operator!=, "Check inequality.");

    // --- Bind element Class ---
    nb::class_<nova::svg::element, nova::svg::node>(m, "Element")
        .def(nb::init<>(), "Construct a null element.")
        .def_prop_ro("name", &nova::svg::element::name, "The name of the element (`circle`, `rect`...); `g` for `<a>`; empty for a null element.")
        .def("attributes", &nova::svg::element::attributes, "Every attribute (as Attribute handles): the known ones in the order they were set, then the others sorted by name.")
        .def("remove_attribute", &nova::svg::element::remove_attribute, "name"_a, "Remove an attribute and put what it set back to the default; False if there was none.")
        .def("has_attribute", &nova::svg::element::has_attribute, "name"_a, "Check if an attribute exists.")
        .def("attribute", &nova::svg::element::attribute, "name"_a, "Get the attribute called `name` as an Attribute handle (null while the element has none).")
        .def("set_attribute", &nova::svg::element::set_attribute, "name"_a, "value"_a, "Set an attribute value; returns the Attribute.")
        .def("render", static_cast<void (nova::svg::element::*)(nova::image&, const nova::matrix&) const>(&nova::svg::element::render), "image"_a, "matrix"_a = nova::matrix(),
             "Render the element onto an existing Image (straight RGBA), blending over what is there.")
        .def("render_to_image", &nova::svg::element::render_to_image, 
             "width"_a = -1, "height"_a = -1, "background_color"_a = nova::color::transparent(), "scale"_a = 1.f,
             "Render the element to a new Image. `scale` multiplies the size when neither width nor height is given; the size is rounded up.")
        .def("local_matrix", &nova::svg::element::local_matrix, "Get the local transformation matrix.")
        .def("global_matrix", &nova::svg::element::global_matrix, "Get the global transformation matrix.")
        .def("local_bounding_box", &nova::svg::element::local_bounding_box, "Get the local bounding box.")
        .def("global_bounding_box", &nova::svg::element::global_bounding_box, "Get the global bounding box.")
        .def("bounding_box", &nova::svg::element::bounding_box, "Get the bounding box without transformations.")
        .def("children", &nova::svg::element::children, "Get child nodes.")
        .def("to_svg", &nova::svg::element::to_svg, "indent"_a = "  ",
             "The element and what it holds as SVG text, standing alone (every value it has now is a plain attribute). `indent` goes in front of a line once per level; empty writes one line.")
        .def("first_child", &nova::svg::element::first_child, "The first child node; null if there is none.")
        .def("last_child", &nova::svg::element::last_child, "The last child node; null if there is none.")
        .def("child", &nova::svg::element::child, "name"_a, "The first child element called `name`; null if there is none.");

    // --- Bind document Class ---
    nb::enum_<nova::svg::document::pdf_mode>(m, "PdfMode")
        .value("VECTOR", nova::svg::document::pdf_mode::vector)
        .value("RASTER", nova::svg::document::pdf_mode::raster);

    nb::enum_<nova::svg::document::pdf_text>(m, "PdfText")
        .value("OUTLINES", nova::svg::document::pdf_text::outlines)
        .value("EMBED", nova::svg::document::pdf_text::embed)
        .value("EMBED_IGNORE_LICENSE", nova::svg::document::pdf_text::embed_ignore_license);

    nb::class_<nova::svg::document>(m, "Document")
        .def_static("load_file", [](const nova::path& path) { return or_raise([&](nova::svg::load_error* why) { return nova::svg::document::load_file(path, why); }); }, "path"_a,
            "Load an SVG document from a file. Raises OSError when the file cannot be opened and ValueError when it is not an SVG; the message says why, with the line and column of a syntax error.")
        .def_static("load_data", 
            [](const std::string& string) { return or_raise([&](nova::svg::load_error* why) { return nova::svg::document::load_data(string, why); }); }, 
            "string"_a, "Load an SVG document from a string. Raises ValueError when it is not an SVG; the message says why, with the line and column of a syntax error.")
        .def_static("load_data", 
            [](const nb::bytes& data) {
                return or_raise([&](nova::svg::load_error* why) { return nova::svg::document::load_data(reinterpret_cast<const char*>(data.data()), data.size(), why); });
            }, 
            "data"_a, "Load an SVG document from a bytes object. Raises ValueError when it is not an SVG.")
        .def("apply_style_sheet", &nova::svg::document::apply_style_sheet, "content"_a, "Apply a CSS stylesheet to the document.")
        .def("query_selector_all", &nova::svg::document::query_selector_all, "selector"_a, "Select elements matching a CSS selector.")
        .def("query_selector", &nova::svg::document::query_selector, "selector"_a,
             "The first element, in document order, that matches the CSS selector; a null element when none does or the selector is not valid. It stops at the first match.")
        .def_prop_ro("width", &nova::svg::document::width, "Get the intrinsic width of the document.")
        .def_prop_ro("height", &nova::svg::document::height, "Get the intrinsic height of the document.")
        .def("bounding_box", &nova::svg::document::bounding_box, "Get the bounding box of the document content.")
        .def("update_layout", &nova::svg::document::update_layout, "Update the layout of the document if needed.")
        .def("force_layout", &nova::svg::document::force_layout, "Force an immediate layout update.")
        .def("render", static_cast<void (nova::svg::document::*)(nova::image&, const nova::matrix&) const>(&nova::svg::document::render), "image"_a, "matrix"_a = nova::matrix(),
             "Render the document onto an existing Image (straight RGBA), blending over what is there.")
        .def("render_to_image", &nova::svg::document::render_to_image, 
             "width"_a = -1, "height"_a = -1, "background_color"_a = nova::color::transparent(), "scale"_a = 1.f,
             "Render the document to a new Image. `scale` multiplies the size when neither width nor height is given (`scale=2` for twice as big); the size is rounded up, so no int() of a float size is needed.")
        .def_prop_ro("title", &nova::svg::document::title,
                     "The text of the root <svg>'s first <title> child, '' when there is none. It is the PDF's /Title.")
        .def("render_to_pdf", [](const nova::svg::document& dom, nova::svg::document::pdf_mode mode, float dpi, nova::svg::document::pdf_text text) {
            const auto bytes = dom.render_to_pdf(mode, dpi, text);
            return nb::bytes(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        }, "mode"_a = nova::svg::document::pdf_mode::vector, "dpi"_a = 192.f, "text"_a = nova::svg::document::pdf_text::outlines,
           "Render the document as a one-page PDF and return its bytes (empty when the document has no size). "
           "PdfMode.VECTOR keeps shapes and text vector, PdfMode.RASTER makes the page one bitmap at `dpi`. "
           "`text` (PdfText, vector mode): OUTLINES draws letters as shapes (with an invisible text layer for selecting and "
           "searching), EMBED writes real text with an embedded subset of the font (a font whose license forbids it, or that "
           "cannot be subset, stays outlines, with a warning), EMBED_IGNORE_LICENSE embeds without reading the license: you answer for it.")
        .def("to_svg", &nova::svg::document::to_svg, "indent"_a = "  ",
             "The document as SVG text: what novasvg understood of the file, drawing the same when loaded again. `indent` goes in front of a line once per level; empty writes one line.")
        .def("save_svg", [](const nova::svg::document& self, const std::string& path, const std::string& indent) { return self.save_svg(path, indent); },
             "path"_a, "indent"_a = "  ", "Write to_svg() to a file; False if it could not be written.")
        .def("save_pdf", &nova::svg::document::save_pdf, "path"_a,
             "mode"_a = nova::svg::document::pdf_mode::vector, "dpi"_a = 192.f, "text"_a = nova::svg::document::pdf_text::outlines,
             "Write render_to_pdf() to a file; False when nothing could be rendered or written.")
        .def("element_from_point", &nova::svg::document::element_from_point, "x"_a, "y"_a, "Get the topmost element at a specific point.")
        .def("element_by_id", &nova::svg::document::element_by_id, "id"_a, "Get an element by its ID.")
        .def("document_element", &nova::svg::document::document_element, "Get the root element of the document.");
}
