# connective-config.cmake: the target connective::connective, the C++ dispatch helpers (header-only):
#
#     #include <connective/dispatch.hpp>     # one Python name for a function on several kinds of data
#     #include <connective/nanobind.hpp>     # the nanobind backend of it
#
# The target only adds the include path. It finds no binding library and links none: nanobind (or whichever backend
# header is included) is the project's own business.
#
# One file, two places it can be:
#   - the installed package: the headers are in ../include (find_package, with `connective cmake-dir` as the path);
#   - a copy made by `connective vendor DIR`: the headers are next to this file (include() it, or find_package it).
#
#     execute_process(COMMAND "${Python_EXECUTABLE}" -m connective cmake-dir OUTPUT_VARIABLE _d OUTPUT_STRIP_TRAILING_WHITESPACE)
#     find_package(connective CONFIG REQUIRED PATHS "${_d}" NO_DEFAULT_PATH)
#     target_link_libraries(my_module PRIVATE connective::connective)
#
# Option CONNECTIVE_LINT (ON): the check of names and signatures that runs when the module is imported (a name that ends
# with _inplace must belong to a function that changes its argument, and the other way round). OFF defines
# CONNECTIVE_LINT=0 for what links the target. Set it per project (a cache variable), before this file is read.
if(TARGET connective::connective)
    return()
endif()

get_filename_component(_connective_here "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
if(EXISTS "${_connective_here}/../include/connective/dispatch.hpp")
    get_filename_component(_connective_include "${_connective_here}/../include" ABSOLUTE)
elseif(EXISTS "${_connective_here}/dispatch.hpp")
    get_filename_component(_connective_include "${_connective_here}/.." ABSOLUTE)
else()
    set(connective_FOUND FALSE)
    set(connective_NOT_FOUND_MESSAGE "connective-config.cmake: no connective/dispatch.hpp next to ${_connective_here} or in ../include")
    return()
endif()

option(CONNECTIVE_LINT "Check the names and signatures of the functions bound through connective when the module is imported" ON)

add_library(connective::connective INTERFACE IMPORTED GLOBAL)
set_target_properties(connective::connective PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${_connective_include}")
if(NOT CONNECTIVE_LINT)
    set_property(TARGET connective::connective APPEND PROPERTY INTERFACE_COMPILE_DEFINITIONS "CONNECTIVE_LINT=0")
endif()
unset(_connective_here)
unset(_connective_include)
set(connective_FOUND TRUE)
