#include "doctest.h"

#include <filesystem>
#include <atomic>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "vg/render.h"
#include "vg/font.h"

namespace {
std::string fonts_dir()
{
    return (std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / "data" / "fonts").string();
}
} // namespace

TEST_CASE("Font face cache: directory scan finds the family and picks the face by style")
{
    using namespace nova::vg;
    font_face_cache cache;

    // data/fonts holds the four DejaVu Sans faces.
    CHECK(cache.load_dir(fonts_dir().c_str()) == 4);
    CHECK(cache.load_dir("/nonexistent/fonts/dir") == 0);

    const stb::font* regular = cache.get_font_face_local("DejaVu Sans", false, false).get();
    const stb::font* bold = cache.get_font_face_local("DejaVu Sans", true, false).get();
    const stb::font* italic = cache.get_font_face_local("DejaVu Sans", false, true).get();
    const stb::font* bold_italic = cache.get_font_face_local("DejaVu Sans", true, true).get();
    REQUIRE(regular);
    REQUIRE(bold);
    REQUIRE(italic);
    REQUIRE(bold_italic);
    CHECK(std::set<const stb::font*>{regular, bold, italic, bold_italic}.size() == 4);

    // A face is loaded once and then served from the cache.
    CHECK(cache.get_font_face_local("DejaVu Sans", true, false).get() == bold);

    CHECK(cache.get_font_face_local("No Such Family", false, false).get() == nullptr);

    cache.reset();
    CHECK(cache.get_font_face_local("DejaVu Sans", false, false).get() == nullptr);
}

TEST_CASE("Font face cache: faces added by hand, the newest face wins a tie")
{
    using namespace nova::vg;
    font_face_cache cache;

    const std::string regular_file = fonts_dir() + "/DejaVuSans.ttf";
    const std::string bold_file = fonts_dir() + "/DejaVuSans-Bold.ttf";
    CHECK_FALSE(cache.add_file("Mine", false, false, "/nonexistent/none.ttf", 0));
    REQUIRE(cache.add_file("Mine", false, false, regular_file.c_str(), 0));
    const stb::font* first = cache.get_font_face_local("Mine", false, false).get();
    REQUIRE(first);

    REQUIRE(cache.add_file("Mine", true, false, bold_file.c_str(), 0));
    const stb::font* second = cache.get_font_face_local("Mine", true, false).get();
    REQUIRE(second);
    CHECK(second != first);
    CHECK(cache.get_font_face_local("Mine", false, false).get() == first);

    // Italic requested, neither face is italic: the regular face matches the bold flag, the bold one matches nothing.
    CHECK(cache.get_font_face_local("Mine", false, true).get() == first);

    // Two faces that score the same: the one added last wins.
    REQUIRE(cache.add_file("Tie", false, false, regular_file.c_str(), 0));
    const stb::font* tie_first = cache.get_font_face_local("Tie", false, false).get();
    REQUIRE(cache.add_file("Tie", false, false, regular_file.c_str(), 0));
    const stb::font* tie_second = cache.get_font_face_local("Tie", false, false).get();
    REQUIRE(tie_first);
    REQUIRE(tie_second);
    CHECK(tie_second != tie_first);
}

TEST_CASE("Font face cache: a face is known by its family and its legacy family name, loaded once")
{
    using namespace nova::vg;
    // tests/data/libstb-info.ttc (made by libstb's make_info_test_fonts.py): four faces. Face 2 is family "Info Sans",
    // italic, weight 300, and its name id 1 (the legacy family) is "Info Sans Light".
    const std::string file = (std::filesystem::path(__FILE__).parent_path().parent_path() / "data" / "libstb-info.ttc").string();
    font_face_cache cache;
    CHECK(cache.load_file(file.c_str()) == 4);
    CHECK(cache.load_file("/nonexistent/none.ttf") == 0);
    CHECK(cache.load_file(file.c_str()) == 4); // the same file again: the newer entries win ties

    const stb::font* regular = cache.get_font_face_local("Info Sans", false, false).get();
    const stb::font* italic = cache.get_font_face_local("Info Sans", false, true).get();
    REQUIRE(regular);
    REQUIRE(italic);
    CHECK(regular != italic);

    // font-family="Info Sans Light" names the same face as family "Info Sans" with the italic style: one face, loaded once
    CHECK(cache.get_font_face_local("Info Sans Light", false, true).get() == italic);
    CHECK(cache.get_font_face_local("Info Sans Light", false, false).get() == italic);
}

TEST_CASE("Font face cache: of one family the face nearest the normal width and the requested weight is chosen")
{
    using namespace nova::vg;
    const std::filesystem::path dir = "/usr/share/fonts/truetype/dejavu";
    if(!std::filesystem::exists(dir / "DejaVuSansCondensed.ttf") || !std::filesystem::exists(dir / "DejaVuSans-ExtraLight.ttf"))
        return; // the system fonts of this machine are not the ones this test is about

    // DejaVu Sans, ExtraLight (weight 200) and Condensed (width 4) all say family "DejaVu Sans" (name id 16). The
    // regular face is added first and the others after it, so a tie would go to a newer one: the choice is by style.
    font_face_cache cache;
    CHECK(cache.load_file((dir / "DejaVuSans.ttf").string().c_str()) == 1);
    const stb::font* regular = cache.get_font_face_local("DejaVu Sans", false, false).get();
    CHECK(cache.load_file((dir / "DejaVuSans-ExtraLight.ttf").string().c_str()) == 1);
    CHECK(cache.load_file((dir / "DejaVuSansCondensed.ttf").string().c_str()) == 1);
    CHECK(cache.load_file((dir / "DejaVuSansCondensed-Bold.ttf").string().c_str()) == 1);
    CHECK(cache.load_file((dir / "DejaVuSans-Bold.ttf").string().c_str()) == 1);
    const stb::font* bold = cache.get_font_face_local("DejaVu Sans", true, false).get();
    REQUIRE(regular);
    REQUIRE(bold);
    CHECK(regular != bold);
    CHECK(cache.get_font_face_local("DejaVu Sans", false, false).get() == regular); // not the Light, not the Condensed
    CHECK(cache.get_font_face_local("DejaVu Sans", true, false).get() == bold);      // not the Condensed Bold

    // the legacy names reach their own faces
    const stb::font* light = cache.get_font_face_local("DejaVu Sans Light", false, false).get();
    const stb::font* condensed = cache.get_font_face_local("DejaVu Sans Condensed", false, false).get();
    REQUIRE(light);
    REQUIRE(condensed);
    CHECK(light != regular);
    CHECK(condensed != regular);
    CHECK(light != condensed);
}

TEST_CASE("Font face cache: a variable font is one face that is set to the weight asked for")
{
    using namespace nova::vg;
    font_face_cache cache;

    // tests/data/libstb-variable-test.ttf: a subset of Open Sans with a weight axis 300..800 (SIL OFL, OFL-OpenSans.txt).
    const std::string file = (std::filesystem::path(__FILE__).parent_path().parent_path() / "data" / "libstb-variable-test.ttf").string();
    REQUIRE(cache.load_file(file.c_str()) == 1);

    const font_face regular = cache.get_font_face_local("Open Sans", false, false);
    const font_face bold = cache.get_font_face_local("Open Sans", true, false);
    REQUIRE_FALSE(regular.is_null());
    REQUIRE_FALSE(bold.is_null());
    CHECK(regular.get()->weight() == 400);
    CHECK(bold.get()->weight() == 700);                                       // not the default instance
    CHECK(bold.get() != regular.get());

    // the same weight is made once and then served from the cache
    CHECK(cache.get_font_face_local("Open Sans", true, false).get() == bold.get());
    CHECK(cache.get_font_face_local("Open Sans", false, false).get() == regular.get());

    // and it is a heavier shape: a wider H
    const std::uint32_t h = regular.get()->glyph_index(U'H');
    CHECK(bold.get()->glyph_info(h).advance > regular.get()->glyph_info(h).advance);
}

TEST_CASE("Font face cache: any weight of a variable font, and the range of one added by hand")
{
    using namespace nova::vg;
    const std::string file = (std::filesystem::path(__FILE__).parent_path().parent_path() / "data" / "libstb-variable-test.ttf").string();

    // found by a scan
    font_face_cache scanned;
    REQUIRE(scanned.load_file(file.c_str()) == 1);
    CHECK(scanned.get_font_face_local("Open Sans", 300, false).get()->weight() == 300);
    CHECK(scanned.get_font_face_local("Open Sans", 550, false).get()->weight() == 550);
    CHECK(scanned.get_font_face_local("Open Sans", 800, false).get()->weight() == 800);
    CHECK(scanned.get_font_face_local("Open Sans", 100, false).get()->weight() == 300);   // clamped to the axis, 300 is the nearest it has
    CHECK(scanned.get_font_face_local("Open Sans", 900, false).get()->weight() == 800);
    CHECK(scanned.get_font_face_local("Open Sans", 550, false).get() == scanned.get_font_face_local("Open Sans", 550, false).get());  // made once

    // added by hand under a name of our own, as @font-face does: the range comes from the font itself
    font_face_cache added;
    REQUIRE(added.add_file("Mine", false, false, file.c_str()));
    CHECK(added.get_font_face_local("Mine", false, false).get()->weight() == 400);
    CHECK(added.get_font_face_local("Mine", true, false).get()->weight() == 700);
    CHECK(added.get_font_face_local("Mine", 300, false).get()->weight() == 300);
}

TEST_CASE("Font face cache: the installed fonts can be switched off, the added ones stay")
{
    using namespace nova::vg;
    // data/fonts stands for the fonts of the machine: the cache is told to look for the installed fonts there.
    font_face_cache cache({std::filesystem::path(fonts_dir())});
    REQUIRE(cache.load_system() == 4);
    const std::string bold_file = fonts_dir() + "/DejaVuSans-Bold.ttf";
    REQUIRE(cache.add_file("Mine", false, false, bold_file.c_str(), 0));

    CHECK(cache.uses_system_fonts());
    CHECK_FALSE(cache.get_font_face_local("DejaVu Sans", false, false).is_null());
    CHECK_FALSE(cache.get_font_face_local("Mine", false, false).is_null());

    cache.use_system_fonts(false);
    CHECK_FALSE(cache.uses_system_fonts());
    CHECK(cache.get_font_face_local("DejaVu Sans", false, false).is_null());      // installed: left out
    CHECK(cache.get_font_face_local("DejaVu Sans", true, true).is_null());
    CHECK_FALSE(cache.get_font_face_local("Mine", false, false).is_null());       // added: still there

    cache.use_system_fonts(true);                                                  // nothing was forgotten
    CHECK_FALSE(cache.get_font_face_local("DejaVu Sans", false, false).is_null());
}

TEST_CASE("Font face cache: a family with added and installed faces answers from the added ones when the installed are off")
{
    using namespace nova::vg;
    font_face_cache cache({std::filesystem::path(fonts_dir())});
    REQUIRE(cache.load_system() == 4);                                              // DejaVu Sans: regular, bold, oblique, bold oblique
    const std::string extra = fonts_dir() + "/DejaVuSans-Oblique.ttf";
    REQUIRE(cache.add_file("DejaVu Sans", false, true, extra.c_str(), 0));          // one added face of the same family

    const stb::font* added = cache.get_font_face_local("DejaVu Sans", false, true).get();
    cache.use_system_fonts(false);
    // The regular face is installed only: the family now has the one added face, which answers every request.
    CHECK(cache.get_font_face_local("DejaVu Sans", false, false).get() == added);
    CHECK(cache.get_font_face_local("DejaVu Sans", true, true).get() == added);
}

TEST_CASE("Font face cache: the installed fonts are loaded on demand, once, and not while they are off")
{
    using namespace nova::vg;
    font_face_cache cache({std::filesystem::path(fonts_dir())});

    CHECK(cache.get_font_face_local("DejaVu Sans", false, false).is_null());        // a lookup never loads them itself

    cache.use_system_fonts(false);
    cache.ensure_system_fonts();                                                     // off: nothing is read
    cache.use_system_fonts(true);
    CHECK(cache.get_font_face_local("DejaVu Sans", false, false).is_null());

    cache.ensure_system_fonts();                                                     // on: loaded
    const stb::font* first = cache.get_font_face_local("DejaVu Sans", false, false).get();
    REQUIRE(first);
    cache.ensure_system_fonts();                                                     // once: a second load would add faces,
    CHECK(cache.get_font_face_local("DejaVu Sans", false, false).get() == first);    // and the newest would answer instead

    cache.reset();                                                                   // forgotten, and loaded again on demand
    CHECK(cache.get_font_face_local("DejaVu Sans", false, false).is_null());
    cache.ensure_system_fonts();
    CHECK_FALSE(cache.get_font_face_local("DejaVu Sans", false, false).is_null());
}

TEST_CASE("Font face cache: reset leaves the setting alone")
{
    using namespace nova::vg;
    font_face_cache cache;
    cache.use_system_fonts(false);
    cache.reset();
    CHECK_FALSE(cache.uses_system_fonts());
}

TEST_CASE("Font face cache: threads that ask first at the same moment all find the installed fonts")
{
    using namespace nova::vg;
    for(int round = 0; round < 20; ++round) {
        font_face_cache cache({std::filesystem::path(fonts_dir())});
        std::atomic<int> found{0};
        std::vector<std::thread> threads;
        for(int i = 0; i < 8; ++i)
            threads.emplace_back([&] {
                cache.ensure_system_fonts();          // one thread loads, the others wait for it
                if(!cache.get_font_face_local("DejaVu Sans", false, false).is_null())
                    ++found;
            });
        for(auto& t : threads)
            t.join();
        CHECK(found == 8);
    }
}
