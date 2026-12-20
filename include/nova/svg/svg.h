/*
 * MIT License
 *
 * Copyright (c) 2023-present Mohammad Raziei
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
*/


#ifndef NOVASVG_SVG_H
#define NOVASVG_SVG_H
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <cctype>
#include <vector>

#include "../config.h"
#include "../types.h"

#define NOVA_VERSION_MAJOR 0
#define NOVA_VERSION_MINOR 12
#define NOVA_VERSION_PATCH 0

#define NOVA_VERSION_ENCODE(major, minor, patch) (((major) * 10000) + ((minor) * 100) + ((patch) * 1))
#define NOVA_VERSION NOVA_VERSION_ENCODE(NOVA_VERSION_MAJOR, NOVA_VERSION_MINOR, NOVA_VERSION_PATCH)

#define NOVA_VERSION_XSTRINGIZE(major, minor, patch) #major"."#minor"."#patch
#define NOVA_VERSION_STRINGIZE(major, minor, patch) NOVA_VERSION_XSTRINGIZE(major, minor, patch)
#define NOVA_VERSION_STRING NOVA_VERSION_STRINGIZE(NOVA_VERSION_MAJOR, NOVA_VERSION_MINOR, NOVA_VERSION_PATCH)


#include "../vg/geometry.h"
#include "foreign_object.h"

namespace nova::vg {
class pixmap;  // @internal: the premultiplied-ARGB32 render target; the public pixel type is nova::image
}

namespace nova::svg {
using namespace vg;

/**
 * @brief Returns the version of the novasvg library encoded in a single integer.
 *
 * Encodes the version of the novasvg library into a single integer for easier comparison.
 * The version is typically represented by combining major, minor, and patch numbers into one integer.
 *
 * @return The novasvg library version as a single integer.
 */
int version();

/**
 * @brief Returns the novasvg library version as a human-readable string in "X.Y.Z" format.
 *
 * Provides the version of the novasvg library as a human-readable string in the format "X.Y.Z",
 * where X represents the major version, Y the minor version, and Z the patch version.
 *
 * @return A pointer to a string containing the version in "X.Y.Z" format.
 */
std::string version_string();

} // namespace nova::svg

namespace nova::svg {
using namespace vg;

class svg_node;
class document;
class svg_text_node;
class svg_element;

class element;
class text_node;
class attribute;

/**
 * @brief A handle to a node of a document: cheap to copy, and it keeps the document it belongs to alive.
 *
 * A node, an element or a text_node can outlive the `std::shared_ptr<document>` it was taken from: the tree stays
 * valid until the last handle is gone, so a handle never dangles (the same goes for Python, where an Element keeps
 * its Document alive without any help from the binding).
 */
class NOVA_API node {
public:
    /**
     * @brief Constructs a null nd.
     */
    node() = default;

    /**
     * @brief Checks if the nd is a text nd.
     * @return True if the nd is a text nd, false otherwise.
     */
    bool is_text_node() const;

    /**
     * @brief Checks if the nd is an el nd.
     * @return True if the nd is an el nd, false otherwise.
     */
    bool is_element() const;

    /**
     * @brief Converts the nd to a text_node.
     * @return A text_node or a null nd if conversion is not possible.
     */
    text_node to_text_node() const;

    /**
     * @brief Converts the nd to an element.
     * @return An element or a null nd if conversion is not possible.
     */
    element to_element() const;

    /**
     * @brief Returns the next node in the children of the parent element (an element or a text node).
     * @return The next sibling, or a null node if this is the last child, has no parent, or is null.
     */
    node next_sibling() const;

    /**
     * @brief Returns the previous node in the children of the parent element.
     * @return The previous sibling, or a null node if this is the first child, has no parent, or is null.
     */
    node previous_sibling() const;

    /**
     * @brief Returns the parent el.
     * @return The parent el of this nd. If this nd has no parent, a null `element` is returned.
     */
    element parent_element() const;

    /**
     * @brief Checks if the nd is null.
     * @return True if the nd is null, false otherwise.
     */
    bool is_null() const { return m_node == nullptr; }

    /**
     * @brief Checks if the nd is not null.
     * @return True if the nd is not null, false otherwise.
     */
    operator bool() const { return !is_null(); }

    /**
     * @brief Checks if two nodes are equal.
     * @param el The nd to compare.
     * @return True if equal, otherwise false.
     */
    bool operator==(const node& nd) const { return m_node == nd.m_node; }

    /**
     * @brief Checks if two nodes are not equal.
     * @param el The nd to compare.
     * @return True if not equal, otherwise false.
     */
    bool operator!=(const node& nd) const { return m_node != nd.m_node; }

protected:
    node(svg_node* nd);
    svg_node* nd() const { return m_node; }
    svg_node* m_node{nullptr};
    std::shared_ptr<document> m_owner;  // keeps the tree m_node points into alive
    friend class element;
};

using node_list = std::vector<node>;

class NOVA_API text_node : public node {
public:
    /**
     * @brief Constructs a null text nd.
     */
    text_node() = default;

    /**
     * @brief Returns the text content of the nd.
     * @return A string representing the text content.
     */
    const std::string& data() const;

    /**
     * @brief Sets the text content of the nd.
     * @param data The new text content to set.
     */
    void set_data(const std::string& data);

private:
    text_node(svg_text_node* text);
    svg_text_node* text() const;
    friend class node;
};

class NOVA_API element : public node {
public:
    /**
     * @brief Constructs a null el.
     */
    element() = default;

    /**
     * @brief Returns the name of the element: `circle`, `rect`, `linearGradient`...
     *
     * It is the name novasvg knows the element by, so `<a>` is `g` (novasvg draws it as a group), and an empty
     * string for a null element.
     */
    std::string name() const;

    /**
     * @brief Returns every attribute of the element, as handles (see `attribute`).
     *
     * Each one has the value it has now (the file's, its style's and the stylesheets' cascaded into one value per
     * name, then what set_attribute() changed). The ones novasvg knows come first, in the order they were first
     * set, then the others (`data-*`, `aria-*`) sorted by name.
     */
    std::vector<nova::svg::attribute> attributes() const;

    /**
     * @brief Checks if the el has a specific attribute.
     * @param name The name of the attribute to check.
     * @return True if the el has the specified attribute, false otherwise.
     */
    bool has_attribute(std::string_view name) const;

    /**
     * @brief Returns the attribute called `name`, as a handle: null while the element has none (set_value() on it
     * then adds it).
     * @param name The name it is written with (`stroke-width`, `data-id`).
     */
    nova::svg::attribute attribute(std::string_view name) const;

    /**
     * @brief Sets the value of an attribute.
     * @param name The name of the attribute to set.
     * @param value The value to assign to the attribute.
     * @return The attribute, or a null one if the element is null.
     */
    nova::svg::attribute set_attribute(std::string_view name, const std::string& value);

    /**
     * @brief Takes an attribute away, whichever source gave it its value (the file, its style, a stylesheet), and
     * puts what it set back to the default.
     * @return False if the element had no such attribute.
     * @param name The name of the attribute to remove.
     */
    bool remove_attribute(std::string_view name);

    /**
     * @brief Renders the el onto an existing image, using a transformation matrix.
     *
     * The el is drawn on a transparent layer the size of `image` and the layer is composited over the
     * image's pixels with nova::image::blend (normal mode, "over" with straight alpha). Because the layer starts
     * transparent, `mix-blend-mode` inside the el blends against the layer, not against what was already in
     * `image`. Any pixel format is accepted; images larger than 32767 pixels on a side are left untouched.
     * @param image The image to render onto (changed in place).
     * @param matrix The root transformation matrix.
     */
    void render(nova::image& image, const nova::matrix& matrix = nova::matrix()) const;

    /**
     * @brief Renders the el to a new straight-alpha RGBA image with specified dimensions.
     * @param width The desired width in pixels, or -1 to auto-scale based on the intrinsic size.
     * @param height The desired height in pixels, or -1 to auto-scale based on the intrinsic size.
     * @param background_color The background color to render onto.
     * @param scale Multiplies the size when neither `width` nor `height` is given (`2` for twice as big); it is ignored when one of them
     * is, and a value that is not positive means 1. The pixel size is the scaled size rounded up, the same rule as without `scale`, so
     * nobody has to turn a float size into a pixel count (and `int()` rounds down).
     * @return The rendered image, or an empty image if the el has nothing to draw or memory ran out.
     */
    nova::image render_to_image(int width = -1, int height = -1, const nova::color& background_color = nova::color(0, 0, 0, 0), float scale = 1.f) const;

#ifdef NOVA_INTERNAL_API  // build tree only: the premultiplied pixmap target is for the library and its tests
    /**
     * @internal Premultiplied-ARGB32 rendering target (pixmap is not part of the public API; use the
     * nova::image overloads above).
     */
    void render(pixmap& bitmap, const nova::matrix& matrix = nova::matrix()) const;

    /**
     * @internal See render(pixmap&).
     */
    pixmap render_to_pixmap(int width = -1, int height = -1, const nova::color& background_color = nova::color(0, 0, 0, 0), float scale = 1.f) const;
#endif

    /**
     * @brief Retrieves the local transformation matrix of the el.
     * @return The matrix that applies only to the el, relative to its parent.
     */
    nova::matrix local_matrix() const;

    /**
     * @brief Retrieves the global transformation matrix of the el.
     * @return The matrix combining the el's local and all parent transformations.
     */
    nova::matrix global_matrix() const;

    /**
     * @brief Retrieves the local bounding box of the el.
     * @return A Box representing the bounding box after applying local transformations.
     */
    box local_bounding_box() const;

    /**
     * @brief Retrieves the global bounding box of the el.
     * @return A Box representing the bounding box after applying global transformations.
     */
    box global_bounding_box() const;

    /**
     * @brief Retrieves the bounding box of the el without any transformations.
     * @return A Box representing the bounding box of the el without any transformations applied.
     */
    box bounding_box() const;

    /**
     * @brief Returns the child nodes of this nd.
     * @return A NodeList containing the child nodes.
     */
    node_list children() const;

    /// The first and the last of children(), or a null node if the element has none.
    node first_child() const;
    node last_child() const;

    /**
     * @brief Writes the element and what it holds as SVG text.
     *
     * The element stands alone: every value it has now (the file's, its style's, the stylesheets', what
     * set_attribute() changed) is written as a plain attribute, so the text draws the same wherever it is put.
     * What novasvg does not draw (`<metadata>`, `<desc>`...) is written too, with the names as written; comments
     * are not kept. The content of a `foreignObject` is written as it was read.
     *
     * @param indent What goes in front of a line once per level; empty writes everything on one line. Nothing is
     * added inside an element that holds text, so the text is not changed.
     */
    std::string to_svg(const std::string& indent = "  ") const;

    /**
     * @brief Returns the first child element called `name` (see name(): `g` also finds `<a>`).
     * @return The element, or a null element if there is none.
     */
    element child(std::string_view name) const;

private:
    element(svg_element* el);
    svg_element* el(bool layout_if_needed = false) const;
    friend class node;
    friend class document;
    friend class attribute;
};

/**
 * @brief An attribute of an element, as a handle: it names the attribute (the element and the name) and reads and
 * writes the current value, so it is cheap to copy, sees what changes, and keeps the document alive like a node.
 *
 * The handle is null while the element has no attribute of that name (before it was set, or after remove()).
 * set_value() on a null handle adds the attribute, so `el.attribute("cx").set_value("5")` works either way.
 */
class NOVA_API attribute {
public:
    /// A null attribute: it belongs to no element.
    attribute() = default;

    /// True if the element has no attribute of this name now.
    bool is_null() const;
    explicit operator bool() const { return !is_null(); }

    /// The name the attribute is written with (`stroke-width`, `data-id`); empty for a default-constructed one.
    const std::string& name() const { return m_name; }
    /// The current value, entities decoded; empty when null.
    std::string value() const;
    /// Sets the value like element::set_attribute(). False for a handle that belongs to no element.
    bool set_value(const std::string& value);
    /// Removes the attribute like element::remove_attribute(); false if it was null.
    bool remove();

    /// The value as a number or a flag, or `def` if it is null or not entirely a number (`1`, `t`, `T`, `y` and `Y` as the first letter mean true).
    int as_int(int def = 0) const;
    double as_double(double def = 0) const;
    bool as_bool(bool def = false) const;

    bool operator==(const attribute& other) const { return m_element == other.m_element && m_name == other.m_name; }
    bool operator!=(const attribute& other) const { return !(*this == other); }

private:
    attribute(element owner, std::string name);
    element m_element;
    std::string m_name;
    friend class element;
};

using attribute_list = std::vector<attribute>;

using element_list = std::vector<element>;

class svg_root_element;

/**
 * @brief Why document::load_file() or document::load_data() returned `nullptr`.
 */
struct load_error {
    enum class kind {
        none,         ///< Nothing went wrong.
        cannot_open,  ///< The file could not be opened.
        syntax,       ///< The text is not well-formed XML or SVG; `line` and `column` say where the parser stopped.
        no_svg,       ///< The XML is fine but has no root `<svg>` element.
        truncated,    ///< The text ends inside an element.
    };
    kind reason = kind::none;
    /// A sentence for a person, `line` and `column` included when they are known.
    std::string message;
    /// Where the parser stopped, counted from 1, or 0 when it is not known. Close to the fault, not always on it.
    size_t line = 0;
    size_t column = 0;
};

class NOVA_API document : public std::enable_shared_from_this<document> {
public:
    /**
     * @brief Load an svg dom from a file.
     * @param path The svg file. A `std::string` or a string literal converts to `nova::path` implicitly.
     * @param error If not null, it says why the load failed (it is left alone on success).
     * @return The loaded `document`, or `nullptr` on failure. The nodes and elements taken from it keep it alive.
     */
    static std::shared_ptr<document> load_file(const nova::path& path, load_error* error = nullptr);

    /**
     * @brief Load an svg dom from a string.
     * @param string The svg data as a string.
     * @param error If not null, it says why the load failed (it is left alone on success).
     * @return The loaded `document`, or `nullptr` on failure. The nodes and elements taken from it keep it alive.
     */
    static std::shared_ptr<document> load_data(const std::string& string, load_error* error = nullptr);

    /**
     * @brief Load an svg dom from a null-terminated string.
     * @param data The string containing the svg data. To learn why a load failed use the overloads with a `load_error`
     * (this one has none, so that `load_data(text, 0)` stays unambiguous).
     * @return The loaded `document`, or `nullptr` on failure. The nodes and elements taken from it keep it alive.
     */
    static std::shared_ptr<document> load_data(const char* data);

    /**
     * @brief Load an svg dom from a string with a specified length.
     * @param data The string containing the svg data.
     * @param length The length of the string in bytes.
     * @param error If not null, it says why the load failed (it is left alone on success).
     * @return The loaded `document`, or `nullptr` on failure. The nodes and elements taken from it keep it alive.
     */
    static std::shared_ptr<document> load_data(const char* data, size_t length_, load_error* error = nullptr);

    /**
     * @brief Applies a CSS stylesheet to the dom.
     * @param content A string containing the CSS rules to apply, with comments removed.
     */
    void apply_style_sheet(const std::string& content);

    /**
     * @brief Selects all elements that match the given CSS selector(s).
     * @param content A string containing the CSS selector(s) to match elements.
     * @return A list of elements matching the selector(s).
     */
    element_list query_selector_all(const std::string& content) const;

    /**
     * @brief The first element, in document order, that matches the CSS selector(s): a null element when none does, or when the selector
     * is not valid (see is_valid_selector()). It stops at the first match and builds no list, so use it when one element is enough.
     */
    element query_selector(const std::string& content) const;

    /**
     * @brief Returns the text of the root `<svg>`'s first `<title>` child (entities decoded, white space trimmed),
     * or an empty string when there is none. render_to_pdf() writes it as the PDF's /Title.
     */
    const std::string& title() const;

    /**
     * @brief Returns the intrinsic width of the dom in pixels.
     * @return The width of the dom.
     */
    float width() const;

    /**
     * @brief Returns the intrinsic height of the dom in pixels.
     * @return The height of the dom.
     */
    float height() const;

    /**
     * @brief Returns the smallest rectangle that encloses the dom content.
     * @return A Box representing the bounding box of the dom.
     */
    box bounding_box() const;

    /**
     * @brief Lays the document out now if something changed since the last layout.
     *
     * Rarely needed: width(), height(), bounding_box() and every render lay out on their own when they have to.
     * Call it to pay the cost up front (before rendering from several threads, say).
     */
    void update_layout();

    /**
     * @brief Renders the dom onto an existing image, using a transformation matrix.
     *
     * The dom is drawn on a transparent layer the size of `image` and the layer is composited over the
     * image's pixels with nova::image::blend (normal mode, "over" with straight alpha). Because the layer starts
     * transparent, `mix-blend-mode` inside the dom blends against the layer, not against what was already in
     * `image`. A root `background-color` is composited over the image too, instead of replacing it. Any pixel
     * format is accepted; images larger than 32767 pixels on a side are left untouched.
     * @param image The image to render onto (changed in place).
     * @param matrix The root transformation matrix.
     */
    void render(nova::image& image, const nova::matrix& matrix = nova::matrix()) const;

    /**
     * @brief Renders the dom to a new straight-alpha RGBA image with specified dimensions.
     * @param width The desired width in pixels, or -1 to auto-scale based on the intrinsic size.
     * @param height The desired height in pixels, or -1 to auto-scale based on the intrinsic size.
     * @param background_color The background color to render onto.
     * @param scale Multiplies the size when neither `width` nor `height` is given (`2` for twice as big); it is ignored when one of them
     * is, and a value that is not positive means 1. The pixel size is the scaled size rounded up, the same rule as without `scale`, so
     * nobody has to turn a float size into a pixel count (and `int()` rounds down).
     * @return The rendered image, or an empty image if the dom has nothing to draw or memory ran out.
     */
    nova::image render_to_image(int width = -1, int height = -1, const nova::color& background_color = nova::color(0, 0, 0, 0), float scale = 1.f) const;

#ifdef NOVA_INTERNAL_API  // build tree only: the premultiplied pixmap target is for the library and its tests
    /**
     * @internal Premultiplied-ARGB32 rendering target (pixmap is not part of the public API; use the
     * nova::image overloads above).
     */
    void render(pixmap& bitmap, const nova::matrix& matrix = nova::matrix()) const;

    /**
     * @internal See render(pixmap&).
     */
    pixmap render_to_pixmap(int width = -1, int height = -1, const nova::color& background_color = nova::color(0, 0, 0, 0), float scale = 1.f) const;
#endif

    /**
     * @brief How render_to_pdf() writes the page.
     *
     * - vector: shapes, text (as outlines), gradients, clips, opacity groups and blend modes stay vector; what PDF
     *   cannot express (masks, clip masks, filters) and pattern tiles are rendered to bitmaps at `dpi` and placed in the
     *   same page, so the page is never worse than the raster mode and usually much smaller and sharper.
     * - raster: the whole page is one bitmap rendered at `dpi`. Every feature of the renderer works, nothing is vector.
     */
    enum class pdf_mode { vector, raster };

    /**
     * @brief How render_to_pdf() writes text in the vector mode (the raster mode has no text).
     *
     * - outlines: the letters are shapes. The page looks the same everywhere and no font is needed to view it; an
     *   invisible text layer on top lets a viewer select, search and copy the text. The default.
     * - embed: real text, shown with a subset of the font that is embedded in the file (only the glyphs the page
     *   uses). A font that may not be embedded (its OS/2 fsType says restricted, bitmaps only, or no subsetting) or
     *   cannot be subset (CFF outlines, a variable font at a chosen weight) keeps its text as outlines, and a warning
     *   is logged once per font.
     * - embed_ignore_license: embed, but the license bits of the font are not read. Whoever asks for this answers for
     *   the license; a font that cannot be subset still stays outlines.
     */
    enum class pdf_text { outlines, embed, embed_ignore_license };

    /**
     * @brief Renders the document as a one-page PDF (page size = the document's size, 1 px = 0.75 pt).
     * @param mode See pdf_mode.
     * @param dpi Resolution of every bitmap in the file (96 is the SVG's own pixel size).
     * @param text How text is written, see pdf_text.
     * @return The PDF file's bytes, or empty when the document has no size.
     */
    std::vector<uint8_t> render_to_pdf(pdf_mode mode = pdf_mode::vector, float dpi = 192.f, pdf_text text = pdf_text::outlines) const;

    /**
     * @brief render_to_pdf() written to a file.
     * @return false if nothing could be rendered or the file could not be written.
     */
    /**
     * @brief Writes the document as SVG text: what novasvg understood of the file, not the file itself.
     *
     * Loading the text gives a document that draws the same, and writing that gives the same text. Kept: the
     * elements and attributes under the names they were written with (also what novasvg does not draw, like
     * `<metadata>`), the text, the content of a `foreignObject`, and the stylesheets, written as `<style>` elements
     * first in the root (each `<style>` of the file is merged into one, and a stylesheet given to
     * apply_style_sheet() is one more). Changed: a `style` attribute is written as it is where it set something
     * a stylesheet could not take back, values a stylesheet gave are not written (the stylesheet gives them
     * again), the formatting and the order of the attributes, and `<a>` stays `a`. Lost: comments, processing
     * instructions, the XML declaration and DOCTYPE.
     *
     * @param indent What goes in front of a line once per level; empty writes everything on one line. Nothing is
     * added inside an element that holds text, so the text is not changed.
     * @return The text, or an empty string for a document without a root.
     */
    std::string to_svg(const std::string& indent = "  ") const;

    /**
     * @brief Writes to_svg() to a file.
     * @param path The file to write.
     * @param indent As in to_svg().
     * @return True if the file was written.
     */
    bool save_svg(const nova::path& path, const std::string& indent = "  ") const;

    bool save_pdf(const nova::path& path, pdf_mode mode = pdf_mode::vector, float dpi = 192.f, pdf_text text = pdf_text::outlines) const;

    /**
     * @brief Returns the topmost el under the specified point.
     * @param x The x-coordinate in viewport space.
     * @param y The y-coordinate in viewport space.
     * @return The topmost element at the given point, or a null `element` if no match is found.
     */
    element element_from_point(float x, float y) const;

    /**
     * @brief Retrieves an el by its ID.
     * @param id The ID of the el to retrieve.
     * @return The element with the specified ID, or a null `element` if not found.
     */
    element element_by_id(const std::string& id) const;

    /**
     * @brief Retrieves the dom el.
     * @return The root element of the dom.
     */
    element document_element() const;

    document(document&&);
    document& operator=(document&&);
    ~document();

    /**
     * @brief Sets the renderer that draws this document's <foreignObject> elements (see foreign_object.h).
     *
     * The default is the built-in simple HTML renderer. A null renderer skips every foreignObject.
     */
    void set_foreign_object_renderer(std::shared_ptr<foreign_object_renderer> renderer);

    /// The renderer in use (null: foreignObject elements are skipped).
    std::shared_ptr<foreign_object_renderer> foreign_object_renderer_ptr() const { return m_foreign_object_renderer; }

private:
    document();
    document(const document&) = delete;
    document& operator=(const document&) = delete;
    svg_root_element* root_element(bool layout_if_needed = false) const;
    bool parse(const char* data, size_t length_, load_error& error);
    bool parse_tree(std::string_view& input, load_error::kind& why);  // what parse() runs; `input` is what it has not read
    std::unique_ptr<svg_root_element> m_root_element;
    std::string m_title;  // the root's first <title> child: the parser skips the element, this keeps its text
    std::shared_ptr<foreign_object_renderer> m_foreign_object_renderer = default_foreign_object_renderer();
    friend class svg_uri_reference;
    friend class svg_node;
};

/**
 * @brief How big a piece of text is, measured the way a `<text>` element is laid out.
 *
 * All values are in user units (pixels at `font_size`).
 */
struct text_metrics {
    float width = 0.f;    ///< Advance of the whole text (kerning and ligatures included).
    float ascent = 0.f;   ///< Distance from the baseline up to the top of the font's line box; never negative.
    float descent = 0.f;  ///< Distance from the baseline down to the bottom of the line box; never negative.
    float line_gap = 0.f; ///< Extra leading the font asks for between two lines.
};

/**
 * @brief Whether document::query_selector_all() understands a CSS selector (or a comma-separated list of them).
 *
 * query_selector_all() returns an empty list both when nothing matches and when the selector is wrong, so a caller
 * that wants to tell the two apart asks this first. False means a syntax error, an empty string, or a selector
 * novasvg does not support.
 */
NOVA_API bool is_valid_selector(const std::string& selector);

/**
 * @brief Measures `utf8_text` with the same font lookup, shaping and kerning that `<text>` uses.
 *
 * `font_family` is a CSS `font-family` list (`"Inter", Arial, sans-serif`): the names are tried in order, fonts
 * embedded by `@font-face` of a loaded document included. Invalid UTF-8 is replaced, not rejected. The result is
 * all zeros when no font can be found at all.
 * @param utf8_text The text, in UTF-8. Line breaks are not interpreted: this is one run.
 * @param font_family A CSS font-family list.
 * @param font_size The size in user units; the metrics scale with it.
 * @param bold `font-weight: bold` when true, `normal` otherwise.
 * @param italic `font-style: italic` when true, `normal` otherwise.
 */
NOVA_API text_metrics measure_text(const std::string& utf8_text, const std::string& font_family, float font_size,
                                   bool bold = false, bool italic = false);

/**
 * @brief The same, for a numeric `font-weight` (`300`, `550`, `700`: a variable font is set to that weight).
 *
 * @param weight CSS font-weight; values outside 1 to 1000 are clamped. 400 is `normal` and 700 is `bold`, so
 *               `measure_text(t, f, s, 700)` and `measure_text(t, f, s, true)` give the same result.
 */
NOVA_API text_metrics measure_text(const std::string& utf8_text, const std::string& font_family, float font_size,
                                   int weight, bool italic = false);

} // namespace nova::svg

#endif // NOVASVG_SVG_H
