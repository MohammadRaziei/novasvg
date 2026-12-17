// Writing a document or an element back as SVG text.
//
// The tree is not the file: it holds what novasvg understood. So what is written is the document as novasvg sees
// it (see document::to_svg()), and it is made to draw the same when it is loaded again: every attribute is written
// in the form that keeps its value winning in the cascade.

#include "svg_serialize.h"

#include "svg_elements.h"
#include "svg_node.h"

#include <algorithm>

namespace nova::svg {

namespace {

constexpr std::string_view svg_namespace = "http://www.w3.org/2000/svg";
constexpr std::string_view xlink_namespace = "http://www.w3.org/1999/xlink";

void escape_text(std::string& out, std::string_view text)
{
    for(char ch : text) {
        switch(ch) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '\r': out += "&#13;"; break;
        default: out += ch;
        }
    }
}

// Tabs and line breaks are written as references, or loading would turn them into spaces.
void escape_attribute(std::string& out, std::string_view text)
{
    for(char ch : text) {
        switch(ch) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '"': out += "&quot;"; break;
        case '\t': out += "&#9;"; break;
        case '\n': out += "&#10;"; break;
        case '\r': out += "&#13;"; break;
        default: out += ch;
        }
    }
}

void write_cdata(std::string& out, std::string_view text)
{
    out += "<![CDATA[";
    for(size_t pos = 0;;) {
        const auto end = text.find("]]>", pos);
        if(end == std::string_view::npos) {
            out.append(text.substr(pos));
            break;
        }
        out.append(text.substr(pos, end - pos));
        out += "]]]]><![CDATA[>";
        pos = end + 3;
    }
    out += "]]>";
}

using name_value = std::pair<std::string, std::string>;

struct attribute_list {
    std::vector<name_value> items;
    // The attributes novasvg keeps as strings (sorted by name) sit between these two: a written declaration goes
    // among them, so that writing what was loaded gives the same text.
    size_t custom_begin = 0;
    size_t custom_end = 0;
};

// The attributes of an element as they are written. With `keep_sheets` the stylesheets are written too, so what
// they gave is left out and the rest goes where it keeps winning: the file's attributes stay attributes, what a
// `style` gave stays in a `style`, and what set_attribute() changed to a CSS property goes into a `style` as
// !important (a plain attribute would lose to a stylesheet). Without, the element stands alone, and every value
// it has now is a plain attribute.
attribute_list collect_attributes(const svg_element* el, bool keep_sheets)
{
    std::vector<name_value> attributes;
    size_t custom_begin = 0;
    std::string style;
    const auto declare = [&](std::string_view name, std::string_view value, bool important) {
        if(!style.empty())
            style += ';';
        style.append(name);
        style += ':';
        style.append(value);
        if(important)
            style += " !important";
    };

    // The list keeps the newest first: reversed, it is the order the attributes were first set in.
    std::vector<const attribute_entry*> entries;
    for(const auto& entry : el->attributes())
        entries.push_back(&entry);
    std::reverse(entries.begin(), entries.end());

    for(const auto* entry : entries) {
        const auto name = attribute_name(*entry);
        if(name.empty())
            continue;
        std::string value = entry->value();
        if(keep_sheets) {
            // var(--x) stays var(--x): the value it gave is not what the file said.
            if(const auto* source = el->variable_source(entry->id()))
                value = *source;
        }

        const int specificity = entry->specificity();
        if(!keep_sheets || specificity == specificity::presentation_attribute) {
            attributes.emplace_back(std::string(name), std::move(value));
        } else if(specificity == specificity::stylesheet || specificity == specificity::stylesheet_important) {
            continue;
        } else if(specificity == specificity::inline_style || specificity == specificity::inline_important) {
            declare(name, value, specificity == specificity::inline_important);
        } else if(is_css_property(entry->id())) {
            declare(name, value, true);
        } else {
            attributes.emplace_back(std::string(name), std::move(value));
        }
    }

    custom_begin = attributes.size();
    for(const auto& custom : el->custom_attributes())
        attributes.emplace_back(custom.first, custom.second);
    const size_t custom_end = attributes.size();

    if(keep_sheets) {
        for(const auto& [name, property] : el->custom_properties()) {
            if(property.first == specificity::inline_style || property.first == specificity::inline_important)
                declare(name, property.second, property.first == specificity::inline_important);
        }
    }

    if(!style.empty())
        attributes.emplace_back("style", std::move(style));
    return {std::move(attributes), custom_begin, custom_end};
}

bool is_text_content(const svg_element* el)
{
    return el->id() == element_id::text || el->id() == element_id::tspan;
}

// Whitespace must not be added inside an element that holds text, or the text changes.
bool holds_inline_content(const svg_element* el)
{
    if(is_text_content(el) || el->id() == element_id::foreign_object)
        return true;
    for(const auto& child : el->children()) {
        if(child->is_text_node() && !child->is_shadow())
            return true;
    }
    return false;
}

class writer {
public:
    writer(const std::string& indent, bool keep_sheets)
        : m_indent(indent)
        , m_keep_sheets(keep_sheets)
    {
    }

    std::string write(svg_element* el, const std::vector<std::string>* sheets)
    {
        m_sheets = sheets;
        m_root = el;
        m_uses_xlink = false;
        el->transverse_all([&](svg_element* each) {
            for(const auto& entry : each->attributes()) {
                if(entry.prefixed() && entry.id() == property_id::href)
                    m_uses_xlink = true;
            }
        });
        write_element(el, 0, !m_indent.empty());
        return std::move(m_out);
    }

private:
    void newline(int depth)
    {
        m_out += '\n';
        for(int i = 0; i < depth; ++i)
            m_out += m_indent;
    }

    void write_attributes(const svg_element* el)
    {
        auto list = collect_attributes(el, m_keep_sheets);
        auto& attributes = list.items;
        if(el == m_root && el->id() == element_id::svg) {
            const auto declare = [&](std::string_view name, std::string_view value) {
                const auto first = attributes.begin() + static_cast<std::ptrdiff_t>(list.custom_begin);
                const auto last = attributes.begin() + static_cast<std::ptrdiff_t>(list.custom_end);
                const auto at = std::lower_bound(first, last, name, [](const name_value& item, std::string_view key) { return item.first < key; });
                if(at != last && at->first == name)
                    return;
                attributes.insert(at, name_value(std::string(name), std::string(value)));
                ++list.custom_end;
            };
            declare("xmlns", svg_namespace);
            if(m_uses_xlink)
                declare("xmlns:xlink", xlink_namespace);
        }
        for(const auto& [name, value] : attributes) {
            m_out += ' ';
            m_out += name;
            m_out += "=\"";
            escape_attribute(m_out, value);
            m_out += '"';
        }
    }

    void write_text(const svg_text_node* nd)
    {
        escape_text(m_out, nd->data());
    }

    void write_element(const svg_element* el, int depth, bool pretty)
    {
        m_out += '<';
        m_out += el->tag_name();
        write_attributes(el);

        if(el->id() == element_id::foreign_object) {
            const auto& content = static_cast<const svg_foreign_object_element*>(el)->raw_content();
            if(content.empty()) {
                m_out += "/>";
            } else {
                m_out += '>';
                m_out += content;
                m_out += "</foreignObject>";
            }
            return;
        }

        const bool is_root = el == m_root;
        const bool with_sheets = is_root && m_keep_sheets && m_sheets && !m_sheets->empty();
        std::vector<const svg_node*> children;
        for(const auto& child : el->children()) {
            if(child->is_shadow())
                continue;
            // the stylesheets are written once, below, in place of the <style> elements (they hold no text)
            if(m_keep_sheets && child->is_element() && static_cast<const svg_element*>(child.get())->id() == element_id::style)
                continue;
            children.push_back(child.get());
        }

        if(children.empty() && !with_sheets) {
            m_out += "/>";
            return;
        }
        m_out += '>';

        const bool inline_content = !pretty || holds_inline_content(el);
        const auto write_child = [&](const svg_node* child, int child_depth) {
            if(child->is_text_node()) {
                write_text(static_cast<const svg_text_node*>(child));
                return;
            }
            if(!inline_content)
                newline(child_depth);
            write_element(static_cast<const svg_element*>(child), child_depth, !inline_content);
        };

        if(with_sheets) {
            for(const auto& sheet : *m_sheets) {
                if(!inline_content)
                    newline(depth + 1);
                m_out += "<style>";
                write_cdata(m_out, sheet);
                m_out += "</style>";
            }
        }
        for(const auto* child : children)
            write_child(child, depth + 1);
        if(!inline_content)
            newline(depth);
        m_out += "</";
        m_out += el->tag_name();
        m_out += '>';
    }

    std::string m_out;
    std::string m_indent;
    bool m_keep_sheets;
    const std::vector<std::string>* m_sheets = nullptr;
    const svg_element* m_root = nullptr;
    bool m_uses_xlink = false;
};

} // namespace

std::string serialize_document(svg_root_element* root, const std::string& indent)
{
    if(root == nullptr)
        return std::string();
    writer w(indent, true);
    return w.write(root, &root->style_sheets());
}

std::string serialize_element(svg_element* el, const std::string& indent)
{
    if(el == nullptr)
        return std::string();
    writer w(indent, false);
    return w.write(el, nullptr);
}

} // namespace nova::svg
