#ifndef NOVAVG_INTERNAL_FONT_H
#define NOVAVG_INTERNAL_FONT_H
#pragma once

// Font: TrueType font loading, face caching, and text measurement.
// Self-contained -- doesn't need pixmap, raster_canvas, or the svg layer -- so it
// can be used entirely on its own (e.g. to measure how wide some text
// would come out in a given font) without pulling in the rest of novasvg.

#include "parserutils.h" // stripLeadingAndTrailingSpaces() -- generic string utils only, no svg-tree dependency, consistent with this header's own self-contained goal
#include "render.h"  // path_move_to/line_to/cubic_to, used to extract glyph outlines
#include <stb/font.hpp>

#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <cctype>
#include <cstddef>
#include <utility>
#include <vector>

namespace nova::vg {

// A text shaped by libstb (font::shape): the glyphs to draw, in visual order, with the pen already placed (kerning,
// ligatures, joined and mirrored letters, marks), in pixels at the font size, y down.
struct shaped_glyph_t {
    std::uint32_t glyph; // glyph index of the font
    float x;             // where the glyph is drawn, from the start of the text
    float y;             // offset from the baseline (mark placement)
};

// A font as libstb reads it, shared between every holder (a copy of a font_face is a pointer copy; two copies are the
// same face when get() is equal). Null when there is no font.
class font_face {
public:
    font_face() = default;
    explicit font_face(stb::font font) : m_font(std::make_shared<const stb::font>(std::move(font))) {}
    /// Copies the bytes of a font file (TrueType, OpenType or WOFF 1.0); a null face when they are not one libstb reads.
    font_face(const void* data, size_t length_);
    explicit font_face(std::vector<uint8_t>&& bytes) : font_face(from_memory(std::move(bytes))) {}
    font_face(const char* filename) : font_face(from_file(filename)) {}
    /// A null face (and a logged warning) when the bytes or the file are not a font libstb reads; `ttcindex` picks the
    /// face of a collection.
    static font_face from_memory(std::vector<uint8_t> bytes, int ttcindex = 0);
    static font_face from_file(const char* filename, int ttcindex = 0);

    bool is_null() const { return m_font == nullptr; }
    const stb::font* get() const { return m_font.get(); }

    /// The same face set to `weight` when it is a variable font with a weight axis (clamped to the axis); the face itself
    /// for any other font and for a null face.
    font_face with_weight(int weight) const { return m_font ? font_face(m_font->with_weight(weight)) : font_face(); }

    // Raw font design units (unscaled by any particular pixel size) -- the
    // same space a font file's own tables (head.unitsPerEm, hmtx advance
    // widths) are defined in. Together these let a caller build a
    // size-independent advance table once and rescale it later (by
    // size / unitsPerEm) without coming back through novasvg per size --
    // e.g. handing the whole table to a JS engine that can't make
    // synchronous calls back into Python/C++ (see mermaidx's v8_engine,
    // which needs exactly this to replace its own hand-rolled TTF-table
    // parser). Font::measureText()/ascent()/etc. remain the right choice
    // whenever a single already-known pixel size is enough.
    float units_per_em() const;
    float ascent_units() const;
    float descent_units() const;
    float advance_width_units(char32_t codepoint) const;

    // Kerning adjustment between two consecutive codepoints, in raw font
    // design units (unscaled) -- the same "kern"/GPOS lookup
    // Font::measureText() itself applies between every glyph pair (see
    // sized_font::measure_text() in src/sources/vg/font.cpp), exposed per-pair
    // so a caller that (unlike Font::measureText()) can't call back into
    // novasvg per string -- e.g. mermaidx's V8 engine, which sums a
    // shipped per-codepoint advance table in JS instead -- can still fold
    // kerning into that sum for whichever pairs it queries up front.
    // Deliberately NOT a bulk enumeration like codepoints(): kerning may live
    // in either a legacy "kern" table or an OpenType GPOS pair-adjustment
    // lookup, which libstb (stb::font::glyph_kerning) resolves per pair.
    float kern_advance_units(char32_t first, char32_t second) const;

    // The advance width used for any codepoint outside the font's cmap
    // (glyph id 0, the ".notdef" glyph) -- what advanceWidthUnits() itself
    // already falls back to for such a codepoint (the glyph index is 0
    // when the cmap has nothing for it), exposed under its own name
    // purely so callers building a fallback value don't have to know that.
    float notdef_advance_width_units() const { return advance_width_units(0); }

    // Every Unicode codepoint this face's cmap maps to a glyph (see
    // font_face_enumerate_codepoints() for exactly which cmap formats are
    // covered). Pair with advanceWidthUnits()/unitsPerEm() to build a
    // complete, size-independent advance table -- e.g. for a caller that
    // needs to reproduce Font::measureText() without being able to call
    // back into novasvg per string (see mermaidx's v8_engine, which ships
    // such a table into a V8 isolate once at boot).
    std::vector<char32_t> codepoints() const;

private:
    std::shared_ptr<const stb::font> m_font;
};

// The last-resort fonts: Latin subsets of DejaVu Sans (regular, bold, oblique and bold oblique), of DejaVu Sans Mono
// and of Tinos (regular, bold, italic and bold italic; it has the metrics of Times New Roman), compiled into the library (see embedded_font.cpp). The face matching
// `bold` / `italic` is returned. Mono has no oblique here, so an italic request for it gets the upright
// face. A null face when built with NOVA_DISABLE_EMBEDDED_FONT.
enum class fallback_family { sans, serif, mono };
font_face embedded_fallback_font(bool bold = false, bool italic = false, fallback_family family = fallback_family::sans);

// The faces a family name can be asked for. They come from two places: faces that were added (add_*, load_file, load_dir:
// the application's own, always there) and the fonts installed on the machine (load_system). The installed ones can be
// switched off at any time (use_system_fonts), which leaves the added ones and the embedded fallback fonts, so that text is
// laid out the same on every machine. A face is known by its file and loaded on first use.
// Thread-safe. A request is answered by the face of that family that fits bold and italic best (see get_font_face_local).
class font_face_cache {
public:
    /// `system_dirs`: where the installed fonts are, instead of the system's own font directories.
    explicit font_face_cache(std::vector<std::filesystem::path> system_dirs = {});

    font_face_cache(const font_face_cache&) = delete;
    font_face_cache& operator=(const font_face_cache&) = delete;

    /// Adds a face under `family` ("" makes it a fallback); a null face is refused. The newest face wins a tie.
    bool add_font_face(const std::string& family, bool bold, bool italic, const font_face& face);
    /// The same for a face that declares the weights it serves, as an `@font-face` `font-weight` descriptor does (one
    /// weight, or a range `300 800`): a static font serves `weight_min` (it is the face of that weight), a variable
    /// font serves the part of its own `wght` axis that lies inside the declared range.
    bool add_font_face(const std::string& family, int weight_min, int weight_max, bool italic, const font_face& face);
    /// Loads face `ttcindex` of a font file and adds it; false (and a warning) when that is not a font.
    bool add_file(const std::string& family, bool bold, bool italic, const char* filename, int ttcindex = 0);

    /// The faces libstb finds in one font file, or in every font under a directory: added like any other face. Each returns
    /// the number of families added (0 when there is none). A face is listed under its typographic family (name id 16) and, when that
    /// differs, under the one a regular/bold program uses (id 1).
    int load_file(const stb::path& path);
    int load_dir(const char* dirname);

    /// The fonts installed on the machine, found the same way: in the system's font directories, or in `system_dirs` when
    /// the cache was given some (what the tests do). They are kept apart from the added faces: use_system_fonts(false)
    /// hides them. Call it once; ensure_system_fonts() does that on demand.
    int load_system();
    /// Whether the faces of load_system() are used (they are, by default). Takes effect on the next lookup, whatever
    /// the order of the calls, and can be undone.
    void use_system_fonts(bool enabled);
    bool uses_system_fonts() const;
    /// load_system() when system fonts are used and have not been loaded since the last reset(): the first call does the
    /// work, a later one is a flag check. The global cache calls it before it is handed out.
    void ensure_system_fonts();

    /// Forgets every face, the installed ones too (ensure_system_fonts() loads them again).
    void reset();

    // Local-only lookup: just this cache's literal-name scan (system fonts by their own internal name, plus anything
    // explicitly registered via add_font_face(), including an @font-face-embedded font under the exact family name its
    // CSS declared). No generic "sans-serif"-style fallback table and no OS substitution; used by
    // svg_layout_state::font()'s per-name stack loop so an embedded font is found (and wins) before falling through to
    // guessing at a substitute for names later in the stack.
    //
    // Of the faces of the family: the one that agrees on bold and italic, then the one nearest the normal width, then
    // the one whose weight is nearest to regular (400) or bold (700); the newest wins a tie. Null when there is none.
    font_face get_font_face_local(const std::string& family, int weight, bool italic) const;
    font_face get_font_face_local(const std::string& family, bool bold, bool italic) const { return get_font_face_local(family, bold ? 700 : 400, italic); }

    // get_font_face_local(), then the hardcoded generic-family table
    // ("sans-serif" -> "DejaVu Sans" and similar) as a last resort. `serif` is Times New Roman or a font with its
    // metrics (Liberation Serif, Tinos, ...), then the embedded Tinos; an empty family is `serif`, the default of a
    // browser.
    font_face get_font_face(const std::string& family, int weight, bool italic) const;
    font_face get_font_face(const std::string& family, bool bold, bool italic) const { return get_font_face(family, bold ? 700 : 400, italic); }

    // Resolves a CSS-style comma-separated family stack (e.g.
    // `"trebuchet ms", verdana, arial, sans-serif`) the way a browser walks
    // it: name by name, in order, and the first name that yields a face
    // wins. For each name: a font registered or installed under exactly
    // that name, then a metric-compatible substitute from novasvg's own
    // table (`arial` -> Liberation Sans / Arimo / ..., matched
    // case-insensitively), then the generic keywords ("sans-serif", ...).
    // A name nothing matches is skipped, not guessed at; returns a null
    // face when the whole stack is unresolved. A generic keyword nothing on
    // the machine satisfies resolves to the embedded fallback font.
    font_face get_font_face_for_family_stack(const std::string& family_stack, int weight, bool italic) const;
    font_face get_font_face_for_family_stack(const std::string& family_stack, bool bold, bool italic) const
    {
        return get_font_face_for_family_stack(family_stack, bold ? 700 : 400, italic);
    }

private:
    // One face of a family: loaded already or only known by its file. A face listed under two family names has two
    // entries and one slot, so it is loaded once.
    struct slot {
        font_face face;
        std::string filename;   // empty for a face that was added directly
        int ttcindex = 0;
        std::map<int, font_face> weighted;   // a variable font at the weights asked for so far, made once
    };
    struct entry {
        std::shared_ptr<slot> slot_;
        bool installed = false; // found on the machine by load_system(): hidden by use_system_fonts(false)
        bool bold = false;
        bool italic = false;
        int weight = 400;       // OS/2 usWeightClass
        int weight_min = 400;   // the range of a variable font's weight axis; both equal `weight` for any other font
        int weight_max = 400;
        bool variable = false;  // a variable font: its weight is set to the one asked for, within weight_min..weight_max
        int width = 5;          // OS/2 usWidthClass, 5 is normal
    };
    void add_entry(const std::string& family, entry e);
    int add_found(const std::string& path, int index, bool bold, bool italic, int weight, int width,
                  const std::string& family_name, const std::string& legacy_family_name, int weight_min, int weight_max,
                  bool installed);

    mutable std::mutex m_mutex;
    std::map<std::string, std::vector<entry>> m_families;   // the faces of a family, oldest first
    const std::vector<std::filesystem::path> m_system_dirs;  // empty: the system's own
    std::atomic<bool> m_use_system{true};
    std::atomic<bool> m_system_loaded{false};
    std::mutex m_system_mutex;                               // one thread loads the installed fonts, the others wait
};

// The cache text rendering uses. The installed fonts are loaded the first time it is handed out (unless they are
// switched off, see set_system_fonts_enabled() in nova/vg/font.h).
font_face_cache* global_font_face_cache();

class sized_font {
public:
    sized_font() = default;
    sized_font(const font_face& face, float size_);

    float ascent() const { return m_ascent; }
    float descent() const { return m_descent; }
    float height() const { return m_ascent - m_descent; }
    float line_gap() const { return m_line_gap; }
    float x_height() const;

    // `context`: shape `text` (a view into context.run) as a part of its run, see shaping_context.
    float measure_text(const std::u32string_view& text, const shaping_context& context = {}) const;

    // Shapes `text`: fills `glyphs` (when not null) and returns the advance of the whole text.
    float shape(const std::u32string_view& text, std::vector<shaped_glyph_t>* glyphs, const shaping_context& context = {}) const;

    // The outline of a glyph (an index, as shape() returns it) with its pen at (x, y): quadratics are raised to cubics,
    // contours are left to the fill to close.
    void traverse_glyph_path(std::uint32_t glyph, float x, float y, path_traverse_func_t traverse_func, void* closure) const;
    void add_glyph_path(std::uint32_t glyph, float x, float y, outline& path_) const;

    // One entry per glyph that has an outline (spaces and other empty glyphs
    // are left out): where its pen starts and where its ink begins/ends, in
    // pixels. inkLeft/inkRight are along the baseline relative to the glyph's
    // own pen; inkTop/inkBottom are relative to the baseline with y pointing
    // DOWN (so ink above the baseline is negative). Walks the text exactly
    // like measure_text() (shaped by libstb), so `pen` is where the
    // glyph is painted. These are the raw outline extents -- no pixel
    // rounding; that is a consumer's (browser-emulation) decision, not the
    // font engine's.
    struct glyph_box {
        float pen;
        float ink_left;
        float ink_right;
        float ink_top;
        float ink_bottom;
    };
    std::vector<glyph_box> glyph_boxes(const std::u32string_view& text) const;

    const font_face& face() const { return m_face; }
    float size() const { return m_size; }

    bool is_null() const { return m_size <= 0.f || m_face.is_null(); }

private:
    font_face m_face;
    float m_size = 0.f;
    float m_scale = 0.f;   // pixels per design unit
    float m_ascent = 0.f;
    float m_descent = 0.f;
    float m_line_gap = 0.f;
};

/**
* @brief Add a font face from a file to the cache.
* @param family The name of the font family. If an empty string is provided, the font will act as a fallback.
* @param bold Use `true` for bold, `false` otherwise.
* @param italic Use `true` for italic, `false` otherwise.
* @param filename The path to the font file.
* @return `true` if the font face was successfully added to the cache, `false` otherwise.
*/
bool add_font_face_from_file(const char* family, bool bold, bool italic, const char* filename);

/**
* @brief Add a font face from memory to the cache.
* @param family The name of the font family. If an empty string is provided, the font will act as a fallback.
* @param bold Use `true` for bold, `false` otherwise.
* @param italic Use `true` for italic, `false` otherwise.
* @param data A pointer to the memory buffer containing the font data; it is copied.
* @param length The size of the memory buffer in bytes.
* @return `true` if the font face was successfully added to the cache, `false` otherwise.
*/
bool add_font_face_from_data(const char* family, bool bold, bool italic, const void* data, size_t length_);

} // namespace nova::vg

#endif // NOVAVG_INTERNAL_FONT_H
