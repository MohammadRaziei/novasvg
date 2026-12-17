#ifndef NOVA_SVG_SERIALIZE_H
#define NOVA_SVG_SERIALIZE_H

#include <string>

namespace nova::svg {

class svg_element;
class svg_root_element;

// The document as SVG text, stylesheets included (one <style> each), so that it draws the same when loaded again.
// `indent` is what goes in front of a line once per level; empty writes everything on one line.
std::string serialize_document(svg_root_element* root, const std::string& indent);

// One element and what it holds, standing alone: every value it has now is written as an attribute.
std::string serialize_element(svg_element* el, const std::string& indent);

} // namespace nova::svg

#endif
