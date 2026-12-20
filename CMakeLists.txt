cmake_minimum_required(VERSION 3.21)  # libstb needs 3.21

# novasvg_cli.cpp uses std::filesystem, which libc++ marks unavailable below
# macOS 10.15. cibuildwheel/scikit-build-core can otherwise pass an older
# target (e.g. 10.13, its universal2/x86_64 default) via the
# MACOSX_DEPLOYMENT_TARGET env var, so raise the floor here, before project(),
# without clobbering a caller-supplied target that's already >= 10.15.
if(APPLE)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET OR CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS "10.15")
        set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS deployment target" FORCE)
    endif()
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")
include(DynamicVersion)

extract_version_string(
    HEADER_FILE "${CMAKE_CURRENT_SOURCE_DIR}/include/nova/svg/svg.h"
    VERSION_PREFIX "NOVA_"
    OUTPUT_VAR PROJECT_VERSION
)

project(NovaSVG LANGUAGES CXX VERSION ${PROJECT_VERSION})
message(STATUS "Project: ${PROJECT_NAME}@v${PROJECT_VERSION}")
include(Startup)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Optimization flags (default build type, LTO, per-compiler -O flags).
# Must come after project(). The library is compiled (nova_vg, novasvg_core), each of them gets the flags with
# novasvg_optimize(); novasvg_optimize(novasvg) below also puts them on the INTERFACE target, so that the code of
# every consumer inherits them.
include(Optimize)

# Project options
option(NOVA_BUILD_EXAMPLES "Build examples" ${PROJECT_IS_TOP_LEVEL})
option(NOVA_EMBED_DEFAULT_FONT "Compile Latin subsets of DejaVu Sans, Sans Mono and Tinos in as the last-resort fallback fonts" ON)
option(NOVA_BUILD_TESTS "Build tests" ${PROJECT_IS_TOP_LEVEL})
option(NOVA_BUILD_PYTHON "Build Python" ${PROJECT_IS_TOP_LEVEL})
# Off unless a developer asks for it explicitly (-DNOVA_SANITIZE=ON), in every build type, so release
# builds and wheels never carry it. It must be set before libstb is fetched below: the flags are
# directory-scoped, and libstb (font and image parsers) is where untrusted input is decoded.
option(NOVA_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer (GCC/Clang only)" OFF)


set(NOVA_SOURCE_DIR ${PROJECT_SOURCE_DIR})

if(NOVA_SANITIZE)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "NOVA_SANITIZE needs GCC or Clang, not ${CMAKE_CXX_COMPILER_ID}")
    endif()
    message(STATUS "NovaSVG: AddressSanitizer + UndefinedBehaviorSanitizer enabled (libstb included)")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
    if(NOVA_BUILD_PYTHON)
        message(WARNING "NOVA_SANITIZE with NOVA_BUILD_PYTHON: `import novasvg` needs libasan preloaded "
                        "(LD_PRELOAD=$(gcc -print-file-name=libasan.so)); run the C++ tests instead.")
    endif()
endif()

# Where the SDK (headers, static libraries, CMake package) is installed. A normal install: the usual prefix layout. A wheel
# (scikit-build-core installs below the site-packages root): novasvg/sdk, like the libstb and httpp wheels, so that
# `novasvg py --cmake-dir` and novasvg.get_include_dir() / get_lib_dir() / get_cmake_dir() can point at it.
option(NOVA_WHEEL_SDK "Wheel only: ship the C++ SDK (headers, static libraries, CMake package) in novasvg/sdk, about 7 MB more" ON)
if(SKBUILD)
    set(NOVA_SDK_INCLUDEDIR "novasvg/sdk/include")
    set(NOVA_SDK_LIBDIR "novasvg/sdk/lib")     # not CMAKE_INSTALL_LIBDIR: lib64 on some distributions
    set(NOVA_SDK_CMAKEDIR "novasvg/sdk/lib/cmake/novasvg")
else()
    set(NOVA_SDK_INCLUDEDIR "include")
    set(NOVA_SDK_LIBDIR "")                    # filled in with GNUInstallDirs below
    set(NOVA_SDK_CMAKEDIR "")
endif()

# ---- libstb: image/zlib/font engine, linked DYNAMICALLY ---------------------------------------
# Declared in pyproject.toml ([tool.polybind.deps.libstb]) and resolved by polybind (`pip install polybind`; scikit-build-core
# installs it from [build-system].requires). Python is needed at configure time. Where libstb comes from:
#   python   the libstb wheel (the very one the novasvg wheel depends on at run time): headers, stb.so and the CMake package
#            from `python -m libstb --cmake-dir`. Default: `auto` tries it first.
#   fetch    git clone of the tag that fits the version range, built here as a shared library (options in the settings).
# -DPOLYBIND_DEPS_PROVIDER_LIBSTB=fetch|python|uv|pip|system forces one; -DFETCHCONTENT_SOURCE_DIR_LIBSTB=<checkout> makes
# `fetch` use a local libstb (a change tried together with novasvg); -DPOLYBIND_DEPS_OFFLINE=ON installs and fetches nothing.
# The tag that passed the tests is recorded in polybind.lock (target polybind_deps_record).
if(NOVA_SANITIZE AND NOT POLYBIND_DEPS_PROVIDER_LIBSTB)
    # A wheel's libstb is not sanitized, and the flags above are directory-scoped: libstb has to be built here.
    set(POLYBIND_DEPS_PROVIDER_LIBSTB fetch)
endif()
# The resolver and the settings are vendored (`polybind vendor --deps --root . cmake/vendor`, run it again after a change of
# [tool.polybind] or of polybind.lock: `polybind vendor --check --deps --root . cmake/vendor`), so a C++ build needs no Python:
# the fetch provider clones libstb from git, and `auto` uses the libstb wheel first only when an interpreter is found.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/vendor/polybind/PolybindDeps.cmake")
polybind_deps_load(ROOT "${CMAKE_CURRENT_SOURCE_DIR}" JSON "${CMAKE_CURRENT_SOURCE_DIR}/cmake/vendor/polybind/deps.json")
polybind_resolve_dep(libstb)
if(PROJECT_IS_TOP_LEVEL)
    polybind_deps_record_target()   # no `polybind_deps_record` target in the parent's build when embedded
endif()

get_target_property(_novasvg_libstb_type libstb::libstb TYPE)
if(NOT _novasvg_libstb_type STREQUAL "SHARED_LIBRARY")
    message(FATAL_ERROR "novasvg requires libstb as a shared library, got: ${_novasvg_libstb_type}")
endif()
message(STATUS "NovaSVG: libstb ${POLYBIND_DEP_LIBSTB_VERSION} (${POLYBIND_DEP_LIBSTB_PROVIDER})")

# ---- the compiled libraries --------------------------------------------------------------------
# Two libraries (ADR-0009):
#   nova_vg      (alias nova::vg)   the vector-graphics layer: canvas, raster and PDF backends, fonts, path/outline helpers.
#                                    It does not know SVG. Its private headers are found next to its sources (\"canvas.h\"),
#                                    and src/sources is NOT on its include path, so it cannot reach the svg headers; the
#                                    test `nova_vg_layering` also checks the public headers and the sources for svg includes.
#   novasvg_core                     the SVG layer (nova::svg): document, DOM, CSS, renderer. Links nova_vg.
file(GLOB NOVA_VG_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/sources/vg/*.cpp")
add_library(nova_vg STATIC ${NOVA_VG_SOURCES})
add_library(nova::vg ALIAS nova_vg)
set_target_properties(nova_vg PROPERTIES POSITION_INDEPENDENT_CODE ON EXPORT_NAME vg)
target_compile_definitions(nova_vg PRIVATE NOVA_BUILDING_LIBRARY)
get_target_property(_nova_vg_type nova_vg TYPE)
if(_nova_vg_type STREQUAL "STATIC_LIBRARY")
    target_compile_definitions(nova_vg PUBLIC NOVA_STATIC_DEFINE)   # NOVA_API empty for consumers
endif()
target_include_directories(nova_vg PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${NOVA_SDK_INCLUDEDIR}>")
# Everything that links novasvg links libstb too (dynamic).
target_link_libraries(nova_vg PUBLIC libstb::libstb)
if(NOT NOVA_EMBED_DEFAULT_FONT)
    target_compile_definitions(nova_vg PUBLIC NOVA_DISABLE_EMBEDDED_FONT)
else()
    # The last-resort fonts (zlib-compressed Latin subsets of DejaVu Sans, Sans Mono and Tinos (the serif), made by tools/gen_default_font.py and
    # committed) become a header of byte arrays in the build tree (see cmake/EmbedFile.cmake).
    include(EmbedFile)
    set(_nova_fonts "${CMAKE_CURRENT_SOURCE_DIR}/data/fonts/embedded")
    embed_files(
        OUTPUT    "${CMAKE_CURRENT_BINARY_DIR}/generated/nova_embedded_fonts.hpp"
        NAMESPACE nova::vg::detail
        FILES     embedded_font_regular     "${_nova_fonts}/DejaVuSans.ttf.z"
                  embedded_font_bold        "${_nova_fonts}/DejaVuSans-Bold.ttf.z"
                  embedded_font_italic      "${_nova_fonts}/DejaVuSans-Oblique.ttf.z"
                  embedded_font_bold_italic "${_nova_fonts}/DejaVuSans-BoldOblique.ttf.z"
                  embedded_font_mono        "${_nova_fonts}/DejaVuSansMono.ttf.z"
                  embedded_font_mono_bold   "${_nova_fonts}/DejaVuSansMono-Bold.ttf.z"
                  embedded_font_serif       "${_nova_fonts}/Tinos-Regular.ttf.z"
                  embedded_font_serif_bold  "${_nova_fonts}/Tinos-Bold.ttf.z"
                  embedded_font_serif_italic      "${_nova_fonts}/Tinos-Italic.ttf.z"
                  embedded_font_serif_bold_italic "${_nova_fonts}/Tinos-BoldItalic.ttf.z")
    target_include_directories(nova_vg PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
endif()
novasvg_optimize(nova_vg)

# The HTML renderer for <foreignObject> (ADR-0010). OFF: the core has no HTML code at all, a document starts
# without a foreignObject renderer and skips those elements unless set_foreign_object_renderer() gives it one.
option(NOVA_FOREIGN_OBJECT_SIMPLE "Build the built-in simple HTML renderer for <foreignObject>" ON)
file(GLOB NOVA_SVG_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/sources/svg/*.cpp")
if(NOVA_FOREIGN_OBJECT_SIMPLE)
    file(GLOB NOVA_FOREIGN_OBJECT_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/sources/svg/foreign_object/html_style.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/sources/svg/foreign_object/simple.cpp")
else()
    set(NOVA_FOREIGN_OBJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/sources/svg/foreign_object/none.cpp")
endif()
list(APPEND NOVA_SVG_SOURCES ${NOVA_FOREIGN_OBJECT_SOURCES})
add_library(novasvg_core STATIC ${NOVA_SVG_SOURCES})
set_target_properties(novasvg_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(novasvg_core PRIVATE NOVA_BUILDING_LIBRARY)
# pixmap members of the header: the library and the build tree's tests see them, installed consumers do not
target_compile_definitions(novasvg_core PUBLIC "$<BUILD_INTERFACE:NOVA_INTERNAL_API>")
# The svg sources reach the vg private headers (canvas.h, font.h, ...) as "vg/x.h".
target_include_directories(novasvg_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/sources")
target_link_libraries(novasvg_core PUBLIC nova_vg)
novasvg_optimize(novasvg_core)

# Two consumer-facing targets:
#   novasvg::noflag   the core, no optimisation flags on the consumer
#   novasvg::novasvg  noflag + optimisation flags (-O3 / /O2 ...): what nearly everybody wants.
#                     Link novasvg::noflag instead to opt out of the flags.
add_library(novasvg_noflag INTERFACE)
add_library(novasvg::noflag ALIAS novasvg_noflag)
set_target_properties(novasvg_noflag PROPERTIES EXPORT_NAME noflag)
target_link_libraries(novasvg_noflag INTERFACE novasvg_core)

add_library(novasvg INTERFACE)
add_library(novasvg::novasvg ALIAS novasvg)
target_link_libraries(novasvg INTERFACE novasvg_noflag)
novasvg_optimize(novasvg)   # flags travel to every consumer of novasvg::novasvg

# Add CLI executable
add_executable(novasvg_cli src/cli/novasvg_cli.cpp)
target_link_libraries(novasvg_cli PRIVATE novasvg::novasvg)
set_target_properties(novasvg_cli PROPERTIES OUTPUT_NAME novasvg)
# The installed CLI finds the libstb it was installed with (bin/ and lib/ are siblings); the build tree
# already has the right RUNPATH. On Windows stb.dll is installed next to novasvg.exe.
if(APPLE)
    set_target_properties(novasvg_cli PROPERTIES INSTALL_RPATH "@loader_path/../lib")
elseif(UNIX)
    set_target_properties(novasvg_cli PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
endif()
novasvg_optimize(novasvg_cli)


# Installation
if(NOT SKBUILD OR NOVA_WHEEL_SDK)
    install(DIRECTORY include/ DESTINATION ${NOVA_SDK_INCLUDEDIR})
endif()

# CMake package: find_package(novasvg) -> novasvg::novasvg (optimised) / novasvg::noflag.
# Only the top-level project installs it by default, so that embedding novasvg through
# FetchContent/add_subdirectory doesn't change the parent project's install tree.
set(_nova_install_default ${PROJECT_IS_TOP_LEVEL})
if(SKBUILD AND NOT NOVA_WHEEL_SDK)
    set(_nova_install_default OFF)
endif()
option(NOVA_INSTALL "Install the CMake package (novasvgConfig.cmake, novasvg::novasvg, novasvg::noflag)" ${_nova_install_default})
if(NOVA_INSTALL)
    include(CMakePackageConfigHelpers)
    include(GNUInstallDirs)
    if(NOT SKBUILD)
        set(NOVA_SDK_LIBDIR "${CMAKE_INSTALL_LIBDIR}")
        set(NOVA_SDK_CMAKEDIR "${CMAKE_INSTALL_DATADIR}/cmake/novasvg")
    endif()
    # The installation holds libstb too, so that find_package(novasvg) from the prefix finds both. `fetch`: libstb is built in this
    # tree and its own install() rules join ours. python/uv/pip: libstb is the SDK of its wheel (site-packages/libstb/sdk), copied
    # below the prefix in the layout it has there, so the installed binaries do not point into the environment of the build.
    # system: libstb stays where it is installed. A wheel (SKBUILD) does not take libstb along: it depends on the libstb wheel.
    if(NOT SKBUILD)
        polybind_install_dep(libstb SDK)
    endif()
    set(NOVA_INSTALL_CMAKEDIR "${NOVA_SDK_CMAKEDIR}" CACHE STRING
        "Where novasvgConfig.cmake is installed (relative to the install prefix)")
    set(NOVA_IN_WHEEL OFF)
    if(SKBUILD)
        set(NOVA_IN_WHEEL ON)   # novasvgConfig.cmake then looks for libstb in the libstb wheel beside this package
    endif()

    install(TARGETS nova_vg novasvg_core novasvg_noflag novasvg EXPORT novasvgTargets
        ARCHIVE DESTINATION ${NOVA_SDK_LIBDIR})
    install(EXPORT novasvgTargets
        FILE novasvgTargets.cmake
        NAMESPACE novasvg::
        DESTINATION "${NOVA_INSTALL_CMAKEDIR}")

    configure_package_config_file(
        "${PROJECT_SOURCE_DIR}/cmake/novasvgConfig.cmake.in"
        "${PROJECT_BINARY_DIR}/novasvgConfig.cmake"
        INSTALL_DESTINATION "${NOVA_INSTALL_CMAKEDIR}")
    # 0.x: the API is not frozen yet, so only the same minor version is considered compatible.
    write_basic_package_version_file(
        "${PROJECT_BINARY_DIR}/novasvgConfigVersion.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMinorVersion
        ARCH_INDEPENDENT)
    install(FILES
        "${PROJECT_BINARY_DIR}/novasvgConfig.cmake"
        "${PROJECT_BINARY_DIR}/novasvgConfigVersion.cmake"
        DESTINATION "${NOVA_INSTALL_CMAKEDIR}")
endif()

if(NOVA_BUILD_PYTHON OR DEFINED SKBUILD)
    add_subdirectory(${PROJECT_SOURCE_DIR}/src/bindings/python)
    if(DEFINED SKBUILD)
        return()
    endif()
endif()

# Installation
install(TARGETS novasvg_cli
    RUNTIME DESTINATION bin
)

# Tests
if(NOVA_BUILD_TESTS)
    enable_testing()
    set(CMAKE_CTEST_ARGUMENTS "--output-on-failure" "-V")
    add_subdirectory(${PROJECT_SOURCE_DIR}/tests)
endif()


# Examples
if(NOVA_BUILD_EXAMPLES)
    add_custom_target(novasvg_build_examples
        COMMAND ${CMAKE_COMMAND} -E echo "Building examples..."
    )

    file(GLOB EXAMPLE_SOURCES CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/examples/cpp/sample*.cpp
    )

    foreach(SOURCE_FILE IN LISTS EXAMPLE_SOURCES)
        get_filename_component(TARGET_NAME ${SOURCE_FILE} NAME_WE)
        add_executable(${TARGET_NAME} ${SOURCE_FILE})
        target_link_libraries(${TARGET_NAME} PRIVATE novasvg)
        novasvg_optimize(${TARGET_NAME})
        message(STATUS "Added example target: ${TARGET_NAME}")
        add_dependencies(novasvg_build_examples ${TARGET_NAME})
    endforeach()
endif()
