// Implementation of the public API declared in include/nova/svg/svg.h.
#include <algorithm>
#include <cstdlib>
#include <limits>
#include "vg/pixmap.h"
#include "nova/svg/svg.h"

// Always included -- see the note above. Defining
// NOVA_IMPLEMENTATION is no longer required and has no effect; it is
// kept as a harmless no-op purely so existing code that still defines it
// keeps compiling unchanged.
//
// This used to be a separate "detail/novasvg_impl.h" file, but that file
// did nothing except forward this exact list of includes to the one
// place (here) that used it, so it's inlined directly instead.
//
// The render/ layer's own extern "C" wrapper is gone too: it's pure
// C++ (/ internal-linkage everywhere), nothing
// in this project links against it from actual C code, and the
// STB headers already manage their own extern "C" internally when
// compiled as C++.

#include <cstring>
#include <fstream>
#include <cmath>

#include "vg/canvas.h"
#include "vg/font.h"
#include "vg/pdf_canvas.h"
#include <stb/logging.hpp>
#include "svgelement.h"
#include "svg_style.h"
#include "svg_serialize.h"

namespace nova::svg {
namespace {
stb::logging::logger& svg_log() { static auto& l = stb::logging::get_logger("novasvg.svg"); return l; }
stb::logging::logger& pdf_log() { static auto& l = stb::logging::get_logger("novasvg.pdf"); return l; }
}  // namespace
using namespace vg;

// ---------------------------------------------------------------
// Implementation (formerly detail/novasvg.hpp -- merged in since
// this header is fully now, there's no reason left
// to keep the public declarations and their definitions apart).
// ---------------------------------------------------------------

using namespace vg; // the drawing layer (nova::vg), the former plutovg

int version()
{
    return NOVA_VERSION;
}

std::string version_string()
{
    return NOVA_VERSION_STRING;
}


node::node(svg_node* nd)
    : m_node(nd)
{
    // weak_from_this(), not shared_from_this(): a handle made while the document is being destroyed owns nothing.
    if(nd)
        m_owner = nd->dom()->weak_from_this().lock();
}

bool node::is_text_node() const
{
    return m_node && m_node->is_text_node();
}

bool node::is_element() const
{
    return m_node && m_node->is_element();
}

text_node node::to_text_node() const
{
    if(m_node && m_node->is_text_node())
        return static_cast<svg_text_node*>(m_node);
    return text_node();
}

element node::to_element() const
{
    if(m_node && m_node->is_element())
        return static_cast<svg_element*>(m_node);
    return element();
}

node node::next_sibling() const
{
    if(m_node == nullptr)
        return node();
    auto sibling = m_node->next_sibling();
    while(sibling && sibling->is_shadow())
        sibling = sibling->next_sibling();
    return node(sibling);
}

node node::previous_sibling() const
{
    if(m_node == nullptr)
        return node();
    auto sibling = m_node->previous_sibling();
    while(sibling && sibling->is_shadow())
        sibling = sibling->previous_sibling();
    return node(sibling);
}

element node::parent_element() const
{
    if(m_node)
        return m_node->parent_element();
    return element();
}

text_node::text_node(svg_text_node* text)
    : node(text)
{
}

const std::string& text_node::data() const
{
    if(m_node)
        return text()->data();
    return empty_string;
}

void text_node::set_data(const std::string& data)
{
    if(m_node) {
        text()->set_data(data);
    }
}

svg_text_node* text_node::text() const
{
    return static_cast<svg_text_node*>(m_node);
}

element::element(svg_element* el)
    : node(el)
{
}

attribute::attribute(element owner, std::string name)
    : m_element(std::move(owner))
    , m_name(std::move(name))
{
}

bool attribute::is_null() const
{
    return m_element.is_null() || !m_element.has_attribute(m_name);
}

std::string attribute::value() const
{
    return is_null() ? std::string() : m_element.el()->attribute(m_name);
}

bool attribute::set_value(const std::string& value)
{
    if(m_element.is_null())
        return false;
    m_element.set_attribute(m_name, value);
    return true;
}

bool attribute::remove()
{
    return m_element.remove_attribute(m_name);
}

int attribute::as_int(int def) const
{
    const auto text = value();
    char* end = nullptr;
    const long number = std::strtol(text.c_str(), &end, 10);
    if(text.empty() || *end != '\0' || number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max())
        return def;
    return static_cast<int>(number);
}

double attribute::as_double(double def) const
{
    const auto text = value();
    char* end = nullptr;
    const double number = std::strtod(text.c_str(), &end);
    return (text.empty() || *end != '\0') ? def : number;
}

bool attribute::as_bool(bool def) const
{
    const auto text = value();
    if(text.empty())
        return def;
    return text.front() == '1' || text.front() == 't' || text.front() == 'T' || text.front() == 'y' || text.front() == 'Y';
}

std::string element::name() const
{
    if(m_node)
        return std::string(el()->tag_name());
    return std::string();
}

std::vector<nova::svg::attribute> element::attributes() const
{
    std::vector<nova::svg::attribute> result;
    if(m_node == nullptr)
        return result;
    // The list keeps the newest first: reversed, it is the order the attributes were first set in.
    for(const auto& entry : el()->attributes()) {
        const auto name = attribute_name(entry);
        if(!name.empty())
            result.push_back(nova::svg::attribute(*this, std::string(name)));
    }
    std::reverse(result.begin(), result.end());
    for(const auto& custom : el()->custom_attributes())
        result.push_back(nova::svg::attribute(*this, custom.first));
    return result;
}

nova::svg::attribute element::attribute(std::string_view name) const
{
    return m_node ? nova::svg::attribute(*this, std::string(name)) : nova::svg::attribute();
}

bool element::remove_attribute(std::string_view name)
{
    return m_node && el()->remove_attribute(name);
}

bool element::has_attribute(std::string_view name) const
{
    if(m_node)
        return el()->has_attribute(name);
    return false;
}

nova::svg::attribute element::set_attribute(std::string_view name, const std::string& value)
{
    if(m_node == nullptr)
        return nova::svg::attribute();
    el()->set_attribute(name, value);
    return nova::svg::attribute(*this, std::string(name));
}

namespace {

// The pixel size to draw a `source_width` x `source_height` box at. A side that is not given (<= 0) follows the other
// one and keeps the aspect ratio; with neither given, the box's own size times `scale` (not positive means 1), rounded up.
// Shared by element and document so the two cannot drift apart, and so that no caller has to turn a float size into pixels.
void fit_size(int& width, int& height, float source_width, float source_height, float scale)
{
    if(width <= 0 && height <= 0) {
        if(!(scale > 0.f))
            scale = 1.f;  // zero, negative or NaN
        const float most = static_cast<float>(std::numeric_limits<int>::max() / 2);  // so that the cast below is defined; the allocation fails after it
        width = static_cast<int>(std::min(std::ceil(source_width * scale), most));
        height = static_cast<int>(std::min(std::ceil(source_height * scale), most));
    } else if(width > 0 && height <= 0) {
        height = static_cast<int>(std::ceil(width * source_height / source_width));
    } else if(height > 0 && width <= 0) {
        width = static_cast<int>(std::ceil(height * source_width / source_height));
    }
}

// Draw onto a transparent layer the size of `target` with `render_into(pixmap&)`, then blend the layer over it.
template<class Render>
void blend_layer_over(stb::image& target, Render&& render_into)
{
    if(target.empty())
        return;
    pixmap layer(target.width(), target.height());  // transparent
    if(layer.is_null())
        return;
    render_into(layer);
    stb::image over = pixmap_release_to_image(std::move(layer));
    if(!over.empty())
        target.blend(over);
}

}  // namespace

void element::render(pixmap& bitmap, const stb::matrix& matrix) const
{
    if(m_node == nullptr || bitmap.is_null())
        return;
    auto canvas = raster_canvas::create(bitmap);
    svg_render_state state(nullptr, nullptr, matrix, svg_render_mode::painting, canvas);
    el(true)->render(state);
}

pixmap element::render_to_pixmap(int width, int height, const color& background_color, float scale) const
{
    if(m_node == nullptr)
        return pixmap();
    auto element_bounds = el(true)->local_transform().map_rect(el()->paint_bounding_box());
    if(element_bounds.empty())
        return pixmap();
    fit_size(width, height, element_bounds.w, element_bounds.h, scale);

    auto x_scale = width / element_bounds.w;
    auto y_scale = height / element_bounds.h;

    stb::matrix matrix{x_scale, 0, 0, y_scale, -element_bounds.x * x_scale, -element_bounds.y * y_scale};
    pixmap bitmap(width, height);
    if(background_color.value()) bitmap.clear(background_color);
    render(bitmap, matrix);
    return bitmap;
}

void element::render(image& image, const stb::matrix& matrix) const
{
    if(m_node == nullptr)
        return;
    blend_layer_over(image, [&](pixmap& layer) { render(layer, matrix); });
}

image element::render_to_image(int width, int height, const color& background_color, float scale) const
{
    return pixmap_release_to_image(render_to_pixmap(width, height, background_color, scale));
}

stb::matrix element::local_matrix() const
{
    if(m_node)
        return el(true)->local_transform().matrix();
    return stb::matrix();
}

stb::matrix element::global_matrix() const
{
    if(m_node == nullptr)
        return stb::matrix();
    auto transform_ = el(true)->local_transform();
    for(auto parent = el()->parent_element(); parent; parent = parent->parent_element())
        transform_.post_multiply(parent->local_transform());
    return transform_.matrix();
}

box element::local_bounding_box() const
{
    return bounding_box().transformed(local_matrix());
}

box element::global_bounding_box() const
{
    return bounding_box().transformed(global_matrix());
}

box element::bounding_box() const
{
    if(m_node)
        return el(true)->paint_bounding_box();
    return box();
}

node_list element::children() const
{
    if(m_node == nullptr)
        return node_list();
    node_list children;
    for(const auto& child : el()->children()) {
        if(!child->is_shadow())
            children.push_back(child.get());
    }
    return children;
}

node element::first_child() const
{
    if(m_node == nullptr)
        return node();
    auto child = el()->first_child();
    while(child && child->is_shadow())
        child = child->next_sibling();
    return node(child);
}

node element::last_child() const
{
    if(m_node == nullptr)
        return node();
    auto child = el()->last_child();
    while(child && child->is_shadow())
        child = child->previous_sibling();
    return node(child);
}

std::string element::to_svg(const std::string& indent) const
{
    return m_node ? serialize_element(el(), indent) : std::string();
}

element element::child(std::string_view name) const
{
    if(m_node == nullptr)
        return element();
    for(const auto& child : el()->children()) {
        if(child->is_element() && !child->is_shadow() && static_cast<svg_element*>(child.get())->tag_name() == name)
            return element(static_cast<svg_element*>(child.get()));
    }
    return element();
}

svg_element* element::el(bool layout_if_needed) const
{
    auto el = static_cast<svg_element*>(m_node);
    if(el && layout_if_needed)
        el->root_element()->layout_if_needed();
    return el;
}

std::shared_ptr<document> document::load_file(const stb::path& path, load_error* error)
{
    std::fstream fs = path.open(std::ios::in | std::ios::binary);  // stb::path opens through the wide API on Windows: a non-ASCII name works
    if(!fs.is_open()) {
        svg_log().error("cannot open '%s'", path.c_str());
        if(error) {
            error->reason = load_error::kind::cannot_open;
            error->message = std::string("cannot open '") + path.c_str() + "'";
            error->line = error->column = 0;
        }
        return nullptr;
    }
    svg_log().debug("loading '%s'", path.c_str());
    std::string content;
    std::getline(fs, content, '\0');
    fs.close();
    return load_data(content.data(), content.size(), error);
}

std::shared_ptr<document> document::load_data(const std::string& string, load_error* error)
{
    return load_data(string.data(), string.size(), error);
}

std::shared_ptr<document> document::load_data(const char* data)
{
    return load_data(data, std::strlen(data));
}

std::shared_ptr<document> document::load_data(const char* data, size_t length_, load_error* error)
{
    std::shared_ptr<document> dom(new document);  // the handles of the tree own it from here on
    load_error why;
    if(!dom->parse(data, length_, why)) {
        svg_log().error("cannot load the document (%zu bytes): %s", length_, why.message.c_str());
        if(error)
            *error = std::move(why);
        return nullptr;
    }
    return dom;
}

const std::string& document::title() const
{
    return m_title;
}

float document::width() const
{
    return root_element(true)->intrinsic_width();
}

float document::height() const
{
    return root_element(true)->intrinsic_height();
}

box document::bounding_box() const
{
    return root_element(true)->local_transform().map_rect(root_element()->paint_bounding_box());
}

void document::update_layout()
{
    m_root_element->layout_if_needed();
}

void document::force_layout()
{
    m_root_element->force_layout();
}

void document::render(pixmap& bitmap, const stb::matrix& matrix) const
{
    if(bitmap.is_null())
        return;

    // A `background-color` in the root <svg>'s own inline style isn't a
    // real svg presentation property -- it's a CSS box-model property
    // that only means something when an svg is displayed as a standalone
    // dom/replaced el (which is exactly how a browser navigated
    // straight to a .svg file treats it, painting that color behind
    // everything). Most pure-vector svg renderers ignore it entirely, but
    // since generated svgs (Mermaid in particular) rely on it for a
    // correct-looking standalone render, honor it here the same way:
    // clear the bitmap to it before any content paints, so it sits under
    // everything and behind any transparency in the content itself. Takes
    // priority over render_to_pixmap()'s own `background_color` argument
    // (this runs after that clear) since that argument means "what to
    // show through transparent content", and content here isn't actually
    // transparent -- it explicitly asked for this color.
    if(const auto& bg = root_element(true)->attribute(property_id::background_color); !bg.empty()) {
        if(const auto parsed = color::try_parse(bg)) {
            const color color_ = *parsed;
            // A fully transparent `background-color` (Mermaid emits `transparent`) paints nothing, so it must
            // not wipe the caller's `background_color` argument -- that made every PNG come out transparent.
            // ponytail: a *semi*-transparent root color still replaces the argument instead of compositing
            // over it; upgrade path is to fill a rect through the canvas instead of clear().
            if(color_.a() > 0)
                bitmap.clear(color_);
        }
    }

    auto canvas = raster_canvas::create(bitmap);
    svg_render_state state(nullptr, nullptr, matrix, svg_render_mode::painting, canvas);
    root_element(true)->render(state);
}

pixmap document::render_to_pixmap(int width, int height, const color& background_color, float scale) const
{
    auto intrinsic_width = root_element(true)->intrinsic_width();
    auto intrinsic_height = root_element()->intrinsic_height();
    if(intrinsic_width == 0.f || intrinsic_height == 0.f)
        return pixmap();
    fit_size(width, height, intrinsic_width, intrinsic_height, scale);

    auto x_scale = width / intrinsic_width;
    auto y_scale = height / intrinsic_height;

    stb::matrix matrix{x_scale, 0, 0, y_scale, 0, 0};
    pixmap bitmap(width, height);
    if(background_color.value()) bitmap.clear(background_color);
    render(bitmap, matrix);
    return bitmap;
}

std::vector<uint8_t> document::render_to_pdf(pdf_mode mode, float dpi, pdf_text text) const
{
    const float width = root_element(true)->intrinsic_width();
    const float height = root_element()->intrinsic_height();
    if(!(width > 0.f) || !(height > 0.f)) {
        pdf_log().error("cannot render to PDF: the document has no size (%g x %g)", width, height);
        return {};
    }
    pdf_log().debug("rendering %g x %g px to PDF, mode %s, %g dpi", width, height, mode == pdf_mode::vector ? "vector" : "raster", dpi);
    if(!(dpi > 0.f))
        dpi = 192.f;
    const float scale = dpi / 96.f;

    auto pdf = pdf_canvas::create(width, height);
    pdf->set_raster_scale(scale);
    pdf->set_text_embedding(text == pdf_text::embed ? pdf_canvas::text_embedding::embed
                            : text == pdf_text::embed_ignore_license ? pdf_canvas::text_embedding::embed_ignore_license
                                                                     : pdf_canvas::text_embedding::outlines);
    pdf->set_info({m_title, "novasvg " + std::to_string(NOVA_VERSION_MAJOR) + "." + std::to_string(NOVA_VERSION_MINOR) + "." + std::to_string(NOVA_VERSION_PATCH)});
    if(mode == pdf_mode::raster) {
        const int pixel_width = static_cast<int>(std::ceil(width * scale));
        const int pixel_height = static_cast<int>(std::ceil(height * scale));
        pixmap bitmap = render_to_pixmap(pixel_width, pixel_height);
        if(bitmap.is_null())
            return {};
        pdf->draw_image(bitmap, rect(0, 0, width, height), rect(0, 0, float(pixel_width), float(pixel_height)), transform());
        return pdf->data();
    }

    // Same rule as render(pixmap&): a root `background-color` sits under everything.
    if(const auto& bg = root_element(true)->attribute(property_id::background_color); !bg.empty()) {
        if(const auto parsed = color::try_parse(bg)) {
            const color color_ = *parsed;
            if(color_.a() > 0) {
                outline page;
                page.add_rect(0, 0, width, height);
                pdf->set_color(red_f(color_), green_f(color_), blue_f(color_), alpha_f(color_));
                pdf->fill_path(page, fill_rule::non_zero, transform());
            }
        }
    }

    svg_render_state state(nullptr, nullptr, transform(), svg_render_mode::painting, pdf);
    root_element(true)->render(state);
    return pdf->data();
}

std::string document::to_svg(const std::string& indent) const
{
    return serialize_document(m_root_element.get(), indent);
}

bool document::save_svg(const stb::path& path, const std::string& indent) const
{
    const auto text = to_svg(indent);
    if(text.empty())
        return false;
    std::fstream out = path.open(std::ios::out | std::ios::binary);
    if(!out)
        return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(out);
}

bool document::save_pdf(const stb::path& path, pdf_mode mode, float dpi, pdf_text text) const
{
    auto bytes = render_to_pdf(mode, dpi, text);
    if(bytes.empty())
        return false;
    std::fstream out = path.open(std::ios::out | std::ios::binary);
    if(!out)
        return false;
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
}

void document::render(image& image, const stb::matrix& matrix) const
{
    blend_layer_over(image, [&](pixmap& layer) { render(layer, matrix); });
}

image document::render_to_image(int width, int height, const color& background_color, float scale) const
{
    return pixmap_release_to_image(render_to_pixmap(width, height, background_color, scale));
}

element document::element_from_point(float x, float y) const
{
    return root_element(true)->element_from_point(x, y);
}

element document::element_by_id(const std::string& id) const
{
    return m_root_element->element_by_id(id);
}

element document::document_element() const
{
    return m_root_element.get();
}

svg_root_element* document::root_element(bool layout_if_needed) const
{
    if(layout_if_needed)
        m_root_element->layout_if_needed();
    return m_root_element.get();
}

document::document(document&&) = default;
document& document::operator=(document&&) = default;

document::document() = default;
document::~document() = default;

} // namespace nova::svg

namespace nova::svg {
using namespace vg;

// ---- foreignObject: the document's CSS, as a renderer may ask for it --------------------------------

namespace {

// css_query over the document's sorted rules, for the markup inside one foreignObject.
class rule_css_query final : public css_query {
public:
    rule_css_query(const rule_data_list& rules, const svg_element* owner) : m_rules(rules), m_owner(owner) {}

    std::optional<css_declaration> declared(const std::vector<html_tag>& tags, int index, std::string_view property) const override
    {
        if(index < 0 || size_t(index) >= tags.size())
            return std::nullopt;
        std::vector<html_node> nodes(tags.size());
        for(size_t i = 0; i < tags.size(); ++i) {
            nodes[i].tag = tags[i].tag;
            nodes[i].id = tags[i].id;
            nodes[i].class_name = tags[i].class_names;
            nodes[i].style = tags[i].style;
            nodes[i].parent = tags[i].parent;
        }

        std::optional<css_declaration> best;
        for(const auto& rule : m_rules) {
            const std::string* wanted = nullptr;
            for(const auto& declaration : rule.declarations()) {
                if(declaration.name == property)
                    wanted = &declaration.name;
            }

            if(wanted == nullptr || !match_html_selector(rule.selector(), nodes, index, m_owner))
                continue;
            for(const auto& declaration : rule.declarations()) {
                if(declaration.name != property)
                    continue;
                if(!best || declaration.specificity >= best->specificity)
                    best = css_declaration{declaration.value, declaration.specificity};
            }
        }

        return best;
    }

private:
    const rule_data_list& m_rules;
    const svg_element* m_owner;
};

void prepare_foreign_object(svg_foreign_object_element* el, const foreign_object_renderer* renderer, const rule_data_list& rules)
{
    if(renderer == nullptr) {
        el->set_prepared(nullptr);
        return;
    }

    rule_css_query css(rules, el);
    el->set_prepared(renderer->prepare(el->raw_content(), css));
}

} // namespace

} // namespace nova::svg

// ---- definitions of public-class members that used to sit in svgelement.h / svg_style.h ----
namespace nova::svg {
using namespace vg;

bool document::parse_tree(std::string_view& input, load_error::kind& why)
{
    const char* const data = input.data();
    const size_t length_ = input.size();
    std::string buffer;
    std::string style_sheet;
    svg_element* current_element = nullptr;
    int ignoring = 0;
    auto handle_text = [&](std::string_view text, bool in_cdata) {
        if(text.empty() || current_element == nullptr || ignoring > 0)
            return;
        if(current_element->is_unknown_element()) {
            if(in_cdata)
                buffer.assign(text);
            else
                decode_text(text, buffer);
            auto nd = std::make_unique<svg_text_node>(this);
            nd->set_data(buffer);
            current_element->add_child(std::move(nd));
            return;
        }
        if(current_element->id() != element_id::text && current_element->id() != element_id::tspan && current_element->id() != element_id::style) {
            return;
        }

        if(in_cdata) {
            buffer.assign(text);
        } else {
            decode_text(text, buffer);
        }

        if(current_element->id() == element_id::style) {
            remove_style_comments(buffer);
            style_sheet.append(buffer);
        } else {
            auto nd = std::make_unique<svg_text_node>(this);
            nd->set_data(buffer);
            current_element->add_child(std::move(nd));
        }
    };

    if(length_ >= 3) {
        auto buffer = (const uint8_t*)(data);

        const auto c1 = buffer[0];
        const auto c2 = buffer[1];
        const auto c3 = buffer[2];
        if(c1 == 0xEF && c2 == 0xBB && c3 == 0xBF) {
            input.remove_prefix(3);
        }
    }

    while(!input.empty()) {
        if(current_element) {
            auto text = input.substr(0, input.find('<'));
            handle_text(text, false);
            input.remove_prefix(text.length());
        } else {
            if(!skip_optional_spaces(input)) {
                break;
            }
        }

        if(!skip_delimiter(input, '<'))
            return false;
        if(skip_delimiter(input, '?')) {
            if(!read_identifier(input, buffer))
                return false;
            auto n = input.find("?>");
            if(n == std::string_view::npos)
                return false;
            input.remove_prefix(n + 2);
            continue;
        }

        if(skip_delimiter(input, '!')) {
            if(skip_string(input, "--")) {
                auto n = input.find("-->");
                if(n == std::string_view::npos)
                    return false;
                if(current_element == nullptr || !current_element->is_unknown_element())
                    handle_text(input.substr(0, n), false);
                input.remove_prefix(n + 3);
                continue;
            }

            if(skip_string(input, "[CDATA[")) {
                auto n = input.find("]]>");
                if(n == std::string_view::npos)
                    return false;
                handle_text(input.substr(0, n), true);
                input.remove_prefix(n + 3);
                continue;
            }

            if(skip_string(input, "DOCTYPE")) {
                while(!input.empty() && input.front() != '>') {
                    if(input.front() == '[') {
                        int depth = 1;
                        input.remove_prefix(1);
                        while(!input.empty() && depth > 0) {
                            if(input.front() == '[') ++depth;
                            else if(input.front() == ']') --depth;
                            input.remove_prefix(1);
                        }
                    } else {
                        input.remove_prefix(1);
                    }
                }

                if(!skip_delimiter(input, '>'))
                    return false;
                continue;
            }

            return false;
        }

        if(skip_delimiter(input, '/')) {
            if(current_element == nullptr && ignoring == 0)
                return false;
            if(!read_identifier(input, buffer))
                return false;
            if(ignoring == 0 && current_element->is_unknown_element()) {
                // Up to the nearest unknown element of that name (what is left open between, like a `<br>`, is closed with it).
                svg_element* target = current_element;
                while(target && target->is_unknown_element() && target->tag_name() != buffer)
                    target = target->parent_element();
                if(target == nullptr || !target->is_unknown_element())
                    return false;  // an end tag for nothing that is open: not XML
                current_element = target->parent_element();
            } else if(ignoring == 0) {
                auto id = elementid(buffer);
                if(id != current_element->id())
                    return false;
                current_element = current_element->parent_element();
            } else {
                --ignoring;
            }

            skip_optional_spaces(input);
            if(!skip_delimiter(input, '>'))
                return false;
            continue;
        }

        if(!read_identifier(input, buffer))
            return false;
        svg_element* el = nullptr;
        bool title_of_root = false;  // a <title> directly under the root <svg>, the first one
        if(ignoring > 0) {
            ++ignoring;
        } else {
            auto id = elementid(buffer);
            if(id == element_id::unknown || (current_element && current_element->is_unknown_element())) {
                // What novasvg does not know is kept in the tree under the name it is written with (whatever it
                // holds is unknown too); outside the root there is nothing to attach it to, and it is passed over.
                title_of_root = id == element_id::unknown && buffer == "title" && current_element == m_root_element.get() && m_title.empty();
                if(current_element == nullptr) {
                    ignoring = 1;
                } else {
                    auto child = std::make_unique<svg_unknown_element>(this, buffer);
                    el = child.get();
                    current_element->add_child(std::move(child));
                }
            } else {
                if(m_root_element && current_element == nullptr)
                    return false;
                if(m_root_element == nullptr) {
                    if(id != element_id::svg)
                        return false;
                    m_root_element = std::make_unique<svg_root_element>(this);
                    el = m_root_element.get();
                } else {
                    auto child = svg_element::create(this, id);
                    child->set_anchor(id == element_id::G && buffer == "a");
                    el = child.get();
                    current_element->add_child(std::move(child));
                }
            }
        }

        skip_optional_spaces(input);
        while(read_identifier(input, buffer)) {
            skip_optional_spaces(input);
            if(!skip_delimiter(input, '='))
                return false;
            skip_optional_spaces(input);
            if(input.empty() || !(input.front() == '\"' || input.front() == '\''))
                return false;
            auto quote = input.front();
            input.remove_prefix(1);
            auto n = input.find(quote);
            if(n == std::string_view::npos)
                return false;
            auto id = property_id::unknown;
            if(el != nullptr)
                id = propertyid(buffer);
            if(id != property_id::unknown && !el->keeps_by_name(id)) {
                const bool prefixed = is_prefixed_spelling(id, buffer);
                decode_text(input.substr(0, n), buffer);
                if(id == property_id::style) {
                    remove_style_comments(buffer);
                    parse_inline_style(buffer, el);
                } else {
                    if(id == property_id::id)
                        m_root_element->add_element_by_id(buffer, el);
                    el->set_attribute(specificity::presentation_attribute, id, buffer, prefixed);
                }
            } else if(el != nullptr) {
                // Not an attribute novasvg knows: keep it for CSS attribute selectors.
                std::string name = buffer;
                decode_text(input.substr(0, n), buffer);
                el->set_custom_attribute(name, buffer);
            }

            input.remove_prefix(n + 1);
            skip_optional_spaces(input);
        }

        if(skip_delimiter(input, '>')) {
            if(title_of_root) {
                // Skipped like any element the parser does not know, but its text is the document's title.
                const auto end = input.find("</title>");
                if(end != std::string_view::npos) {
                    std::string text;
                    decode_text(input.substr(0, end), text);
                    const auto first = text.find_first_not_of(" \t\r\n");
                    if(first != std::string::npos)
                        m_title = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
                }
            }
            if(el != nullptr) {
                if(el->id() == element_id::foreign_object) {
                    // foreignObject content is arbitrary HTML/XML, not svg --
                    // capture it verbatim instead of trying (and failing) to
                    // parse div/span/p/etc. as svg elements. Mirrors the
                    // CDATA/comment handling above: find the matching close
                    // tag and skip straight past it.
                    static constexpr std::string_view close_tag = "</foreignObject>";
                    auto n = input.find(close_tag);
                    if(n == std::string_view::npos)
                        return false;
                    static_cast<svg_foreign_object_element*>(el)->set_raw_content(std::string(input.substr(0, n)));
                    input.remove_prefix(n + close_tag.length());
                } else {
                    current_element = el;
                }
            }
            continue;
        }

        if(skip_delimiter(input, '/')) {
            if(!skip_delimiter(input, '>'))
                return false;
            if(ignoring > 0)
                --ignoring;
            continue;
        }

        return false;
    }

    if(m_root_element == nullptr || ignoring > 0 || !input.empty()) {
        if(input.empty())  // everything was read, and it is not enough
            why = ignoring > 0 ? load_error::kind::truncated : load_error::kind::no_svg;
        return false;
    }
    apply_style_sheet(style_sheet);
    m_root_element->build();
    return true;
}

bool document::parse(const char* data, size_t length_, load_error& error)
{
    std::string_view input(data, length_);
    auto why = load_error::kind::syntax;  // what a failure inside the loop is; parse_tree() says when it knows better
    if(parse_tree(input, why))
        return true;
    error.reason = why;
    error.line = error.column = 0;
    if(why != load_error::kind::no_svg) {
        // Where it stopped: the first byte it did not read. Counted here, on the failure only.
        const std::string_view read(data, length_ - input.size());
        const auto last_line = read.rfind('\n');
        error.line = 1 + static_cast<size_t>(std::count(read.begin(), read.end(), '\n'));
        error.column = 1 + read.size() - (last_line == std::string_view::npos ? 0 : last_line + 1);
    }
    const auto where = " near line " + std::to_string(error.line) + ", column " + std::to_string(error.column);
    switch(why) {
    case load_error::kind::no_svg: error.message = "there is no <svg> root element"; break;
    case load_error::kind::truncated: error.message = "the document ends inside an element" + where; break;
    default: error.message = "not well-formed XML or SVG" + where; break;
    }
    return false;
}

void document::apply_style_sheet(const std::string& content)
{
    auto rules = parse_style_sheet(content);
    std::sort(rules.begin(), rules.end());
    if(!rules.empty()) {
        const rule_index index(rules);
        std::vector<uint32_t> candidates;
        m_root_element->transverse([&](svg_element* el) {
            index.candidates(el, candidates);
            for(auto i : candidates) {
                const auto& rule = rules[i];
                if(rule.match(el)) {
                    for(const auto& declaration : rule.declarations()) {
                        if(declaration.id != property_id::unknown)
                            el->set_attribute(declaration.specificity, declaration.id, declaration.value);
                        else if(is_custom_property_name(declaration.name))
                            el->set_custom_property(declaration.specificity, declaration.name, declaration.value);
                    }
                }
            }
        });
    }

    // Every custom property is known now (the elements' own `style`, and every sheet so far): the values that
    // use var() are given theirs.
    m_root_element->transverse([](svg_element* el) { el->resolve_variables(); });

    if(!content.empty())
        m_root_element->add_style_sheet(content);

    // The HTML in a foreignObject is not part of the el tree above, so it is styled here, from every
    // sheet applied so far (a stylesheet given later than the one in the file sits after it in the cascade).
    // Built only if there is a foreignObject to style; and when `content` is the only sheet so far those
    // rules are exactly the ones just parsed and sorted, so they are not parsed a second time.
    rule_data_list html_rules;
    bool have_html_rules = false;
    m_root_element->transverse([&](svg_element* el) {
        if(el->id() != element_id::foreign_object)
            return;
        if(!have_html_rules) {
            const auto& sheets = m_root_element->style_sheets();
            if(!content.empty() && sheets.size() == 1)
                html_rules = std::move(rules);
            else
                html_rules = parse_style_sheets(sheets);
            have_html_rules = true;
        }

        prepare_foreign_object(static_cast<svg_foreign_object_element*>(el), m_foreign_object_renderer.get(), html_rules);
    });
}

void document::set_foreign_object_renderer(std::shared_ptr<foreign_object_renderer> renderer)
{
    m_foreign_object_renderer = std::move(renderer);
    if(!m_root_element)
        return;
    // What a renderer prepared belongs to that renderer: ask the new one, from every sheet applied so far.
    rule_data_list rules;
    bool have_rules = false;
    m_root_element->transverse([&](svg_element* el) {
        if(el->id() != element_id::foreign_object)
            return;
        if(!have_rules) {
            rules = parse_style_sheets(m_root_element->style_sheets());
            have_rules = true;
        }

        prepare_foreign_object(static_cast<svg_foreign_object_element*>(el), m_foreign_object_renderer.get(), rules);
    });
}

element_list document::query_selector_all(const std::string& content) const
{
    auto selectors = parse_query_selectors(content);
    if(selectors.empty())
        return element_list();
    element_list elements;
    m_root_element->transverse_all([&](svg_element* el) {
        for(const auto& selector : selectors) {
            if(match_selector(selector, el)) {
                elements.push_back(el);
                break;
            }
        }
    });

    return elements;
}

element document::query_selector(const std::string& content) const
{
    const auto selectors = parse_query_selectors(content);
    if(selectors.empty())
        return element();
    auto found = m_root_element->find_first([&](svg_element* el) {
        for(const auto& selector : selectors) {
            if(match_selector(selector, el))
                return true;
        }
        return false;
    });
    return found ? element(found) : element();
}

bool is_valid_selector(const std::string& selector)
{
    return !parse_query_selectors(selector).empty();
}

text_metrics measure_text(const std::string& utf8_text, const std::string& font_family, float font_size, bool bold, bool italic)
{
    return measure_text(utf8_text, font_family, font_size, bold ? font_weight_bold : font_weight_normal, italic);
}

text_metrics measure_text(const std::string& utf8_text, const std::string& font_family, float font_size, int weight, bool italic)
{
    const sized_font font = make_font(font_family, font_size, std::clamp(weight, 1, 1000), italic);
    text_metrics metrics;
    metrics.width = font.measure_text(utf8_to_u32(utf8_text));
    metrics.ascent = font.ascent();
    metrics.descent = -font.descent(); // the font reports it negative (below the baseline)
    metrics.line_gap = font.line_gap();
    return metrics;
}

} // namespace nova::svg
