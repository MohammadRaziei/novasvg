#ifndef NOVA_TYPES_H
#define NOVA_TYPES_H
#pragma once

// The types novasvg shares with its callers, under the nova namespace. They are libstb's types: each name below is
// another name for the same type (nova::image is stb::image, not a copy or a wrapper), so a value moves between
// novasvg and libstb code with no conversion. Public headers and the documentation use these names, so that
// someone who only uses novasvg does not have to know that libstb is underneath.
//
// A compiler may still print the stb:: name in a message: an alias does not make a new type.

#include <stb/color.hpp>
#include <stb/image.hpp>
#include <stb/outline.hpp>  // stb::matrix
#include <stb/path.hpp>

namespace nova {

using image = stb::image;
using color = stb::color;
using matrix = stb::matrix;
using path = stb::path;

}  // namespace nova

#endif  // NOVA_TYPES_H
