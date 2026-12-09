// nanobind caster for stb::path: a str, bytes or os.PathLike comes in, a pathlib.Path goes out (what nanobind/stl/filesystem.h does
// for std::filesystem::path, which libstb no longer uses: ADR-0005). The text of an stb::path is UTF-8 with '/' separators.
// pathlib.Path is imported with module_::import_, as nanobind 2.x does: nb::detail::import_cache exists only from nanobind 3.0 on,
// and pyproject.toml accepts nanobind>=2.0.0 (the cp39 wheel gets a 2.x).
#pragma once

#include <nanobind/nanobind.h>

#include <string>

#include "stb/path.hpp"

NAMESPACE_BEGIN(NB_NAMESPACE)
NAMESPACE_BEGIN(detail)

template <>
struct type_caster<stb::path> {
    static handle from_cpp(const stb::path& path, rv_policy, cleanup_list*) noexcept {
        const std::string& s = path.str();
#ifdef _WIN32
        str py_str = steal<str>(PyUnicode_DecodeUTF8(s.c_str(), (Py_ssize_t)s.size(), "surrogatepass"));
#else
        str py_str = steal<str>(PyUnicode_DecodeFSDefaultAndSize(s.c_str(), (Py_ssize_t)s.size()));
#endif
        if (py_str.is_valid()) {
            try {
                return module_::import_("pathlib").attr("Path")(py_str).release();
            } catch (python_error& e) {
                e.restore();
            }
        }
        return handle();
    }

    bool from_python(handle src, uint32_t, cleanup_list*) noexcept {
        bool success = false;
        // PyOS_FSPath is called here and not left to the converters: they do not do it on PyPy (PyPy issue #3168).
        PyObject* buf = PyOS_FSPath(src.ptr());
        if (buf) {
#ifdef _WIN32
            Py_ssize_t size = 0;
            if (PyUnicode_Check(buf)) {
                if (const char* s = PyUnicode_AsUTF8AndSize(buf, &size)) {
                    value = stb::path(std::string(s, static_cast<std::size_t>(size)));
                    success = true;
                }
            }
#else
            PyObject* native = nullptr;
            if (PyUnicode_FSConverter(buf, &native)) {
                if (char* s = PyBytes_AsString(native)) {
                    value = stb::path(std::string(s));  // points to an internal buffer, nothing to free
                    success = true;
                }
            }
            Py_XDECREF(native);
#endif
            Py_DECREF(buf);
        }
        if (!success) PyErr_Clear();
        return success;
    }

    NB_TYPE_CASTER(stb::path, io_name("str | os.PathLike", "pathlib.Path"))
};

NAMESPACE_END(detail)
NAMESPACE_END(NB_NAMESPACE)
