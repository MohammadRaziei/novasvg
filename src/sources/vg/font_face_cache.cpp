// The font-face cache: which face answers a request for a family, bold and italic. libstb tells what a font file is
// called (family, weight, width, bold, italic: font::scan and font::system_fonts) and reads the font; this file only
// keeps the table and picks.
#include "font.h"
#include <nova/vg/font.h>
#include "internal.h"
#include "../utils/text.h"
#include <stb/logging.hpp>
#include <stb/util.hpp>

#include <stb/font.hpp>

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(_WIN32)
// <windows.h> defines min and max as macros unless NOMINMAX comes first (see nova/config.h).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L && defined(HAVE_THREADS_H) && !defined(__STDC_NO_THREADS__)
#include <threads.h>
#endif

namespace nova {
namespace vg {
namespace {
stb::logging::logger& font_log() { static auto& l = stb::logging::get_logger("novasvg.font"); return l; }
}  // namespace


void font_face_cache::add_entry(const std::string& family, entry e)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_families[family].push_back(std::move(e));
}

namespace {

// The weight range of a variable font: its own `wght` axis, or false when it has none.
bool weight_axis_of(const font_face& face, int& lo, int& hi)
{
    for(const stb::font_axis& axis : face.get()->axes()) {
        if(axis.tag != "wght")
            continue;
        lo = int(std::lround(axis.min));
        hi = int(std::lround(axis.max));
        return true;
    }
    return false;
}

}  // namespace

bool font_face_cache::add_font_face(const std::string& family, bool bold, bool italic, const font_face& face)
{
    if(face.is_null())
        return false;
    entry e;
    e.slot_ = std::make_shared<slot>();
    e.slot_->face = face;
    e.bold = bold;
    e.italic = italic;
    e.weight = e.weight_min = e.weight_max = bold ? 700 : 400;
    // No weights declared: a variable font reaches every weight of its axis.
    if(int lo, hi; weight_axis_of(face, lo, hi)) {
        e.variable = true;
        e.weight_min = lo;
        e.weight_max = hi;
        e.weight = STB_MIN(STB_MAX(e.weight, lo), hi);
    }
    add_entry(family, std::move(e));
    return true;
}

bool font_face_cache::add_font_face(const std::string& family, int weight_min, int weight_max, bool italic, const font_face& face)
{
    if(face.is_null())
        return false;
    weight_min = STB_MIN(STB_MAX(weight_min, 1), 1000);
    weight_max = STB_MIN(STB_MAX(weight_max, 1), 1000);
    if(weight_min > weight_max)
        std::swap(weight_min, weight_max);

    entry e;
    e.slot_ = std::make_shared<slot>();
    e.slot_->face = face;
    e.italic = italic;
    e.bold = weight_max >= 600;
    e.weight = weight_min;
    e.weight_min = weight_min;
    e.weight_max = weight_min;  // a static font is the face of one weight
    if(int lo, hi; weight_axis_of(face, lo, hi)) {
        e.variable = true;
        // a variable font serves the declared range as far as its axis goes (nothing in common: all of its axis)
        const int from = STB_MAX(weight_min, lo), to = STB_MIN(weight_max, hi);
        e.weight_min = from <= to ? from : lo;
        e.weight_max = from <= to ? to : hi;
        e.weight = STB_MIN(STB_MAX(400, e.weight_min), e.weight_max);
    }
    add_entry(family, std::move(e));
    return true;
}

bool font_face_cache::add_file(const std::string& family, bool bold, bool italic, const char* filename, int ttcindex)
{
    font_face face = font_face::from_file(filename, ttcindex);
    if(face.is_null()) {
        font_log().warning("cannot add '%s' to the font cache (family '%s')", filename, family.c_str());
        return false;
    }
    return add_font_face(family, bold, italic, face);
}

font_face_cache::font_face_cache(std::vector<std::filesystem::path> system_dirs)
    : m_system_dirs(std::move(system_dirs))
{
}

void font_face_cache::reset()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_families.clear();
    m_system_loaded.store(false, std::memory_order_release);
}

void font_face_cache::use_system_fonts(bool enabled)
{
    m_use_system.store(enabled, std::memory_order_relaxed);
}

bool font_face_cache::uses_system_fonts() const
{
    return m_use_system.load(std::memory_order_relaxed);
}

void font_face_cache::ensure_system_fonts()
{
    if(!m_use_system.load(std::memory_order_relaxed) || m_system_loaded.load(std::memory_order_acquire))
        return;
    std::lock_guard<std::mutex> lock(m_system_mutex);   // the thread that comes second waits for the first to finish
    if(m_system_loaded.load(std::memory_order_relaxed))
        return;
    load_system();
    m_system_loaded.store(true, std::memory_order_release);
}

namespace {

// The better of two faces of a family for a request, first argument wins only if it is better.
template <class Entry>
bool entry_better(const Entry& a, const Entry& b, int target, bool italic)
{
    const bool bold = target >= 600;  // the face's own bold flag only knows regular and bold
    // a face with a weight range (a variable font) agrees when the range holds the weight, whatever its bold flag says
    const auto weight_match = [&](const Entry& e) {
        return e.variable && target >= e.weight_min && target <= e.weight_max ? true : bold == e.bold;
    };
    const int a_score = weight_match(a) + (italic == a.italic);
    const int b_score = weight_match(b) + (italic == b.italic);
    if(a_score != b_score)
        return a_score > b_score;
    if(std::abs(a.width - 5) != std::abs(b.width - 5))
        return std::abs(a.width - 5) < std::abs(b.width - 5);
    // a variable font reaches every weight of its axis: the distance is to the range, not to the default instance
    const auto distance = [target](const Entry& e) {
        return target < e.weight_min ? e.weight_min - target : target > e.weight_max ? target - e.weight_max : 0;
    };
    const int da = distance(a), db = distance(b);
    if(da != db)
        return da < db;
    if(std::abs(a.weight - target) != std::abs(b.weight - target))
        return std::abs(a.weight - target) < std::abs(b.weight - target);
    // equally far on both sides: CSS looks at the heavier faces first for a request above 500 and at the lighter ones first
    // for any other
    return target > 500 ? a.weight > b.weight : a.weight < b.weight;
}

}  // namespace

font_face font_face_cache::get_font_face_local(const std::string& family, int weight, bool italic) const
{
    std::lock_guard<std::mutex> lock(m_mutex);

    auto found = m_families.find(family);
    if(found == m_families.end())
        return font_face();

    // The newest face wins a tie, so walk from the newest to the oldest and replace only on a better score. The installed
    // faces take no part when the system fonts are switched off.
    const bool installed_used = m_use_system.load(std::memory_order_relaxed);
    const std::vector<entry>& faces = found->second;
    const entry* selected = nullptr;
    for(std::size_t i = faces.size(); i-- > 0;) {
        if(faces[i].installed && !installed_used)
            continue;
        if(!selected || entry_better(faces[i], *selected, weight, italic))
            selected = &faces[i];
    }
    if(!selected)
        return font_face();

    slot& s = *selected->slot_;
    if(!s.filename.empty() && s.face.is_null())
        s.face = font_face::from_file(s.filename.c_str(), s.ttcindex);

    // A variable font is one face for every weight it has: set the weight the request asks for.
    // (a weight the axis does not reach gets the nearest one it has, as for a family of static faces)
    const bool variable = selected->variable;
    const int target = variable ? STB_MIN(STB_MAX(weight, selected->weight_min), selected->weight_max) : weight;
    if(!s.face.is_null() && variable && target != s.face.get()->weight()) {
        auto [at, made] = s.weighted.try_emplace(target);
        if(made)
            at->second = s.face.with_weight(target);
        return at->second;
    }
    return s.face;
}

#ifndef NOVA_DISABLE_FONT_FACE_CACHE_LOAD

// A face found by libstb goes in under its family (name id 16, "DejaVu Sans") and, when that differs, under the name a
// program that knows only regular and bold uses (id 1, "DejaVu Sans Light"): font-family can say either.
int font_face_cache::add_found(const std::string& path, int index, bool bold, bool italic, int weight, int width,
                               const std::string& family_name, const std::string& legacy_family_name, int weight_min, int weight_max,
                               bool installed)
{
    entry e;
    e.installed = installed;
    e.slot_ = std::make_shared<slot>();
    e.slot_->filename = path;
    e.slot_->ttcindex = index;
    e.bold = bold;
    e.italic = italic;
    e.weight = weight;
    e.weight_min = weight_min;
    e.weight_max = weight_max;
    e.variable = weight_min < weight_max;
    e.width = width;

    int added = 0;
    if(!family_name.empty()) {
        add_entry(family_name, e);
        added = 1;
    }
    if(!legacy_family_name.empty() && legacy_family_name != family_name) {
        add_entry(legacy_family_name, e);
        added = 1;
    }
    return added;
}

int font_face_cache::load_file(const char* filename)
{
    try {
        const stb::path path(filename);  // UTF-8, '/' separators on every system
        int num_faces = 0;
        for(const stb::font_face_info& info : stb::font::scan(path))
            num_faces += add_found(path.str(), info.index, info.bold, info.italic, info.weight, info.width, info.family_name, info.legacy_family_name, info.weight_min, info.weight_max, false);
        return num_faces;
    } catch(const std::exception&) {
        return 0; // not a font, or not readable
    }
}

int font_face_cache::load_dir(const char* dirname)
{
    int num_faces = 0;
    for(const stb::system_font_info& info : stb::font::system_fonts({stb::path(dirname)}))
        num_faces += add_found(info.path.str(), info.index, info.bold, info.italic, info.weight, info.width, info.family_name, info.legacy_family_name, info.weight_min, info.weight_max, false);
    return num_faces;
}

int font_face_cache::load_system()
{
    int num_faces = 0;
    std::vector<stb::path> dirs;  // libstb takes its own path type (UTF-8 text), not std::filesystem::path
    dirs.reserve(m_system_dirs.size());
    for(const std::filesystem::path& dir : m_system_dirs)
        dirs.emplace_back(dir.u8string());
    for(const stb::system_font_info& info : dirs.empty() ? stb::font::system_fonts() : stb::font::system_fonts(dirs))
        num_faces += add_found(info.path.str(), info.index, info.bold, info.italic, info.weight, info.width, info.family_name, info.legacy_family_name, info.weight_min, info.weight_max, true);
    return num_faces;
}

#else

int font_face_cache::add_found(const std::string&, int, bool, bool, int, int, const std::string&, const std::string&, int, int, bool) { return 0; }
int font_face_cache::load_file(const char*) { return -1; }
int font_face_cache::load_dir(const char*) { return -1; }
int font_face_cache::load_system() { return -1; }

#endif // NOVA_DISABLE_FONT_FACE_CACHE_LOAD

int add_font_file(const std::string& path)
{
    return global_font_face_cache()->load_file(path.c_str());
}

} // namespace vg
} // namespace nova
