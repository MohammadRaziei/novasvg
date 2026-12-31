# DO NOT EDIT: this file belongs to connective, and a copy in your project is replaced by it.
# To update it: `pip install -U connective && cnv upgrade`. To undo local edits: `cnv sync --force`.
#
# Native dependencies of a hybrid C++/Python project: where they come from and which tag was tested (spec.md, sections 5 and 9).
#
#   include("<output of `python -m connective cmake-dir`>/ConnectiveDeps.cmake")
#   connective_deps_load()                      # reads connective.toml / [tool.connective] and connective.lock through Python
#   connective_resolve_dep(liburlparser)        # afterwards the targets named in the settings exist
#   connective_deps_record_target()             # adds the `connective_deps_record` target
#
# The settings are TOML, which CMake cannot read: connective_deps_load() runs `python -m connective deps export` and keeps
# the JSON. A dependency with `optional = true` may be missing: nothing fails, CONNECTIVE_DEP_<N>_FOUND is FALSE and the caller
# leaves the feature out. -DCONNECTIVE_DEPS_SKIP_<N>=ON does not even try. After a successful resolve:
#   CONNECTIVE_DEP_<N>_FOUND      TRUE
#   CONNECTIVE_DEP_<N>_PROVIDER   fetch, uv, pip or system   (what really delivered it)
#   CONNECTIVE_DEP_<N>_VERSION    the version that was found
# <N> is the dependency name in upper case, every character that is not a letter or a digit turned into _.
#
# connective.toml is edited by hand. connective.lock is written only by `connective deps record` (the connective_deps_record target):
# the tag that passed the tests, the provider that delivered it and, for a git source, the commit.
#
# Providers [python, uv, pip, fetch, system]:
#   uv, pip  a Python package that prints its CMake directory when `python.commands.cmake-dir` runs (default
#            `<PYTHON> -m <module> --cmake-dir`), installed into the build tree by that tool, or already importable.
#   python   uv when it is found, else pip.
#   fetch    `git clone --depth 1` of one tag with FetchContent: no Python, no submodule, no history.
#   system   find_package() on the normal CMake search path. Never part of `auto`.
# A provider whose table is missing in the settings (python.*, fetch.url) is off.

include_guard(GLOBAL)

set(CONNECTIVE_DEPS_PROVIDER "auto" CACHE STRING "Where the native dependencies come from: auto, lock, python, uv, pip, fetch or system")
set_property(CACHE CONNECTIVE_DEPS_PROVIDER PROPERTY STRINGS auto lock python uv pip fetch system)
set(CONNECTIVE_DEPS_PYTHON "" CACHE FILEPATH "Python interpreter of the python providers (default: the one CMake finds)")
set(CONNECTIVE_DEPS_PREFER_PROVIDER "" CACHE STRING "With CONNECTIVE_DEPS_PROVIDER=auto: try this provider first (python, uv, pip, fetch or system), the others after it")
set_property(CACHE CONNECTIVE_DEPS_PREFER_PROVIDER PROPERTY STRINGS "" python uv pip fetch system)
option(CONNECTIVE_DEPS_PIN "Use exactly the tag recorded in connective.lock and never update it" ON)
option(CONNECTIVE_DEPS_STRICT "Fail instead of warning when the version found is not the recorded one" OFF)
option(CONNECTIVE_DEPS_OFFLINE "Install and fetch nothing: only use what is already there" OFF)
# CONNECTIVE_DEPS_PROVIDER_<N> (for example CONNECTIVE_DEPS_PROVIDER_LIBURLPARSER=fetch) forces the provider of one dependency: only that one
# is tried and failing is an error. To only change the order of `auto` (the others stay as a fallback): `prefer-provider` of the
# dependency, CONNECTIVE_DEPS_PREFER_PROVIDER for all, CONNECTIVE_DEPS_PREFER_PROVIDER_<N> for one; the more specific one wins, in that
# order: <N> variable, global variable, settings. Below all of them comes the provider recorded in connective.lock.

# --- small helpers -------------------------------------------------------------------------------------------------

# _connective_json_get(<out> <json> <member>...): the value at that path, or the empty string when it is absent or null.
function(_connective_json_get out json)
    string(JSON _v ERROR_VARIABLE _err GET "${json}" ${ARGN})
    if(_err)
        set(${out} "" PARENT_SCOPE)
    else()
        set(${out} "${_v}" PARENT_SCOPE)
    endif()
endfunction()

# _connective_json_get_default(<out> <default> <json> <member>...): like _connective_json_get, but <default> when the member is not there.
function(_connective_json_get_default out default json)
    string(JSON _v ERROR_VARIABLE _err GET "${json}" ${ARGN})
    if(_err)
        set(${out} "${default}" PARENT_SCOPE)
    else()
        set(${out} "${_v}" PARENT_SCOPE)
    endif()
endfunction()

# _connective_json_list(<out> <json> <member>...): the strings of a JSON array as a CMake list (empty when absent).
function(_connective_json_list out json)
    set(_items "")
    string(JSON _n ERROR_VARIABLE _err LENGTH "${json}" ${ARGN})
    if(NOT _err AND _n GREATER 0)
        math(EXPR _last "${_n} - 1")
        foreach(_i RANGE ${_last})
            string(JSON _v GET "${json}" ${ARGN} ${_i})
            list(APPEND _items "${_v}")
        endforeach()
    endif()
    set(${out} "${_items}" PARENT_SCOPE)
endfunction()

function(_connective_deps_uname out name)
    string(TOUPPER "${name}" _u)
    string(MAKE_C_IDENTIFIER "${_u}" _u)
    set(${out} "${_u}" PARENT_SCOPE)
endfunction()

# connective_version_satisfies(<version> <spec> <out>): spec is comma separated clauses of ~=, >=, >, <=, <, == or != and a
# plain number, like ">=2.2.0,<3". "~=2.2.1" means ">=2.2.1,<2.3". An empty spec accepts everything.
function(connective_version_satisfies version spec out)
    set(_ok TRUE)
    string(REPLACE " " "" _spec "${spec}")
    string(REPLACE "," ";" _clauses "${_spec}")
    foreach(_clause IN LISTS _clauses)
        if(_clause STREQUAL "")
            continue()
        endif()
        if(NOT _clause MATCHES "^(~=|>=|<=|==|!=|>|<)([0-9]+(\\.[0-9]+)*)$")
            message(FATAL_ERROR "deps: unsupported version clause '${_clause}' in '${spec}' (use ~=, >=, >, <=, <, == or != and a plain number)")
        endif()
        set(_op "${CMAKE_MATCH_1}")
        set(_want "${CMAKE_MATCH_2}")
        if(NOT version MATCHES "^[0-9][0-9.]*$")
            set(_ok FALSE)  # "0.0.0+unknown" and the like never satisfy a range
        elseif(_op STREQUAL "~=")
            string(REPLACE "." ";" _parts "${_want}")
            list(LENGTH _parts _n)
            if(_n LESS 2)
                message(FATAL_ERROR "deps: '~=${_want}' needs at least two numbers (~=2.2 or ~=2.2.1)")
            endif()
            math(EXPR _keep "${_n} - 1")
            list(SUBLIST _parts 0 ${_keep} _prefix)
            math(EXPR _at "${_keep} - 1")
            list(GET _prefix ${_at} _top)
            math(EXPR _top "${_top} + 1")
            list(REMOVE_AT _prefix ${_at})
            list(APPEND _prefix ${_top})
            list(JOIN _prefix "." _upper)
            if(version VERSION_LESS _want OR NOT version VERSION_LESS _upper)
                set(_ok FALSE)
            endif()
        elseif(_op STREQUAL ">=" AND version VERSION_LESS _want)
            set(_ok FALSE)
        elseif(_op STREQUAL ">" AND NOT version VERSION_GREATER _want)
            set(_ok FALSE)
        elseif(_op STREQUAL "<=" AND version VERSION_GREATER _want)
            set(_ok FALSE)
        elseif(_op STREQUAL "<" AND NOT version VERSION_LESS _want)
            set(_ok FALSE)
        elseif(_op STREQUAL "==" AND NOT version VERSION_EQUAL _want)
            set(_ok FALSE)
        elseif(_op STREQUAL "!=" AND version VERSION_EQUAL _want)
            set(_ok FALSE)
        endif()
    endforeach()
    set(${out} ${_ok} PARENT_SCOPE)
endfunction()

# --- loading -------------------------------------------------------------------------------------------------------

# _connective_deps_interpreter(<out>): CONNECTIVE_DEPS_PYTHON, else the interpreter CMake found or was given (the legacy
# PYTHON_EXECUTABLE included), else look for one.
function(_connective_deps_interpreter out)
    set(_py "${CONNECTIVE_DEPS_PYTHON}")
    if(_py STREQUAL "")
        if(Python3_EXECUTABLE)
            set(_py "${Python3_EXECUTABLE}")
        elseif(Python_EXECUTABLE)
            set(_py "${Python_EXECUTABLE}")
        elseif(PYTHON_EXECUTABLE)
            set(_py "${PYTHON_EXECUTABLE}")
        else()
            find_package(Python3 COMPONENTS Interpreter QUIET)
            set(_py "${Python3_EXECUTABLE}")
        endif()
    endif()
    set(${out} "${_py}" PARENT_SCOPE)
endfunction()

# The same JSON that `deps export` prints, built from the settings recorded in connective.lock. It reads only what
# connective writes: [deps.<name>(.settings...)] headers and `key = <value>` lines. Anything else is an error.
function(_connective_deps_lock_json lock out)
    file(READ "${lock}" _rest)
    set(_json "{\"schema\": 1, \"dependencies\": {}}")
    set(_names "")
    set(_path "")
    while(NOT _rest STREQUAL "")
        string(FIND "${_rest}" "\n" _nl)
        if(_nl EQUAL -1)
            set(_line "${_rest}")
            set(_rest "")
        else()
            string(SUBSTRING "${_rest}" 0 ${_nl} _line)
            math(EXPR _nl "${_nl} + 1")
            string(SUBSTRING "${_rest}" ${_nl} -1 _rest)
        endif()
        string(STRIP "${_line}" _line)
        if(_line STREQUAL "" OR _line MATCHES "^#" OR _line MATCHES "^schema[ \t]*=")
            continue()
        elseif(_line MATCHES "^\\[(connective|vendor\\.files)\\]$")
            set(_section other) # what `connective sync` records; nothing for the build
        elseif(_line MATCHES "^\\[deps\\.(.+)\\]$")
            # a header: bare or "quoted" keys joined by dots
            string(REGEX MATCHALL "\"[^\"]*\"|[A-Za-z0-9_-]+" _path "${CMAKE_MATCH_1}")
            string(REPLACE "\"" "" _path "${_path}")
            list(POP_FRONT _path _name)
            if(_path STREQUAL "")
                set(_section entry)
            else()
                list(POP_FRONT _path) # "settings"
                set(_section settings)
                if(_path STREQUAL "")
                    list(APPEND _names "${_name}")
                endif()
                string(JSON _json SET "${_json}" dependencies ${_name} ${_path} "{}")
            endif()
        elseif(_line MATCHES "^(\"[^\"]*\"|[A-Za-z0-9_-]+)[ \t]*=[ \t]*(.+)$")
            set(_key "${CMAKE_MATCH_1}")
            set(_value "${CMAKE_MATCH_2}")
            string(REPLACE "\"" "" _key "${_key}")
            if(_section STREQUAL "other")
                continue()
            elseif(_section STREQUAL "entry")
                string(JSON _lock_${_name}_${_key} GET "[${_value}]" 0)
            elseif(_key STREQUAL "null_keys")
                string(JSON _n LENGTH "${_value}")
                math(EXPR _n "${_n} - 1")
                foreach(_i RANGE ${_n})
                    string(JSON _k GET "${_value}" ${_i})
                    string(JSON _json SET "${_json}" dependencies ${_name} ${_path} ${_k} null)
                endforeach()
            else()
                string(JSON _json SET "${_json}" dependencies ${_name} ${_path} ${_key} "${_value}")
            endif()
        else()
            message(FATAL_ERROR "deps: ${lock}: cannot read the line: ${_line}")
        endif()
    endwhile()
    if(_names STREQUAL "")
        message(FATAL_ERROR "deps: ${lock} has no recorded settings; run `connective deps record` with a newer connective")
    endif()
    foreach(_name IN LISTS _names)
        set(_entry null)
        if(DEFINED _lock_${_name}_tag)
            string(JSON _format ERROR_VARIABLE _err GET "${_json}" dependencies ${_name} fetch tag_format)
            if(_err)
                set(_format "v%s")
            endif()
            string(FIND "${_format}" "%s" _at)
            string(SUBSTRING "${_format}" 0 ${_at} _pre)
            math(EXPR _at "${_at} + 2")
            string(SUBSTRING "${_format}" ${_at} -1 _post)
            set(_version "")
            string(LENGTH "${_lock_${_name}_tag}" _len)
            string(LENGTH "${_pre}" _a)
            string(LENGTH "${_post}" _b)
            math(EXPR _len "${_len} - ${_a} - ${_b}")
            if(_len GREATER 0)
                string(SUBSTRING "${_lock_${_name}_tag}" ${_a} ${_len} _body)
                if("${_pre}${_body}${_post}" STREQUAL "${_lock_${_name}_tag}" AND _body MATCHES "^[0-9]+(\\.[0-9A-Za-z]+)*$")
                    set(_version "${_body}")
                endif()
            endif()
            set(_entry "{}")
            foreach(_k tag provider commit)
                string(JSON _entry SET "${_entry}" ${_k} "\"${_lock_${_name}_${_k}}\"")
            endforeach()
            string(JSON _entry SET "${_entry}" version "\"${_version}\"")
        endif()
        string(JSON _json SET "${_json}" dependencies ${_name} lock "${_entry}")
    endforeach()
    set(${out} "${_json}" PARENT_SCOPE)
endfunction()

# connective_deps_load([ROOT <dir>] [JSON <file>]): the settings and the lock of the project in <dir> (default: CMAKE_SOURCE_DIR).
# With no Python, or no connective that knows the recorded settings, they are read from connective.lock, so a build with a
# vendored ConnectiveDeps.cmake needs neither (the fetch and system providers never did). JSON <file>: read the output of
# `connective deps export` from a file instead. In both cases `connective_deps_record_target()` adds nothing.
# Warn when the dependency tables of the settings changed after connective.lock recorded them. A build from the lock
# cannot read TOML, so it compares the text the same way connective.lock.declared_fingerprint() hashed it.
function(_connective_deps_check_fresh root)
    file(READ "${root}/connective.lock" _lock)
    if(NOT _lock MATCHES "\ndeclared = \"([0-9a-f]+)\"")
        return()
    endif()
    set(_recorded "${CMAKE_MATCH_1}")
    set(_owner "pyproject.toml")
    if(_lock MATCHES "\nsettings = \"([a-z.]+)\"")
        set(_owner "${CMAKE_MATCH_1}")
    endif()
    if(NOT EXISTS "${root}/${_owner}")
        return()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${root}/${_owner}")
    file(READ "${root}/${_owner}" _text)
    string(ASCII 1 _semi)
    string(ASCII 2 _open)
    string(ASCII 3 _close)
    string(REGEX REPLACE "[ \t\r]" "" _text "${_text}")
    string(REPLACE ";" "${_semi}" _text "${_text}")
    string(REPLACE "[" "${_open}" _text "${_text}")
    string(REPLACE "]" "${_close}" _text "${_text}")
    string(REPLACE "\\" "/" _lines "${_text}")  # a trailing backslash would join list items
    string(REPLACE "\n" ";" _lines "${_lines}")
    string(REPLACE "\\" "/" _text "${_text}")
    set(_kept "")
    set(_inside FALSE)
    foreach(_line IN LISTS _lines)
        if(_line MATCHES "^${_open}")
            set(_inside FALSE)
            if(_line MATCHES "^${_open}(tool\\.connective\\.)?deps(\\.|${_close})")
                set(_inside TRUE)
            endif()
        endif()
        if(_inside AND NOT _line STREQUAL "" AND NOT _line MATCHES "^#")
            string(APPEND _kept "${_line}\n")
        endif()
    endforeach()
    string(REPLACE "${_semi}" ";" _kept "${_kept}")
    string(REPLACE "${_open}" "[" _kept "${_kept}")
    string(REPLACE "${_close}" "]" _kept "${_kept}")
    string(SHA256 _now "${_kept}")
    if(NOT _now STREQUAL _recorded)
        message(WARNING "deps: the dependencies in ${_owner} changed after connective.lock was written; "
                        "this build uses the lock. Run `connective sync`.")
    endif()
endfunction()

function(connective_deps_load)
    cmake_parse_arguments(PARSE_ARGV 0 _a "" "ROOT;JSON" "")
    if(NOT _a_ROOT)
        set(_a_ROOT "${CMAKE_SOURCE_DIR}")
    endif()
    if(_a_JSON)
        file(READ "${_a_JSON}" _json)
        set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_JSON "${_json}")
        set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_ROOT "${_a_ROOT}")
        set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_FROM_SNAPSHOT TRUE)
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/connective-deps")
        file(WRITE "${CMAKE_BINARY_DIR}/connective-deps/pin.txt" "${CONNECTIVE_DEPS_PIN}\n")
        if(NOT CMAKE_SCRIPT_MODE_FILE)
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_a_JSON}")
        endif()
        return()
    endif()
    _connective_deps_interpreter(_py)
    set(_has_connective 1)
    if(NOT _py STREQUAL "")
        # Too old: it cannot read the lock, or it is older than the connective that wrote it (and may not know the settings).
        set(_wrote 0)
        if(EXISTS "${_a_ROOT}/connective.lock")
            file(READ "${_a_ROOT}/connective.lock" _lock_text)
            if(_lock_text MATCHES "\\[connective\\][ \t\r\n]+version = \"([0-9]+\\.[0-9]+\\.[0-9]+)")
                set(_wrote "${CMAKE_MATCH_1}")
            endif()
        endif()
        # On failure the script says why (stderr), so that the message below can name the cause.
        execute_process(COMMAND "${_py}" -c "import re, sys\ntry:\n    import connective.lock as l, connective.vendor as v\nexcept Exception as e:\n    sys.exit('cannot import connective (%s)' % e)\nn = lambda s: [int(x) for x in re.findall('[0-9]+', s)[:3]]\nif not hasattr(l.Lock(), 'settings') or n(v._own_version()) < n(sys.argv[1]):\n    sys.exit('connective %s is older than the one that wrote connective.lock (%s)' % (v._own_version(), sys.argv[1]))" "${_wrote}"
            RESULT_VARIABLE _has_connective OUTPUT_QUIET ERROR_VARIABLE _why ERROR_STRIP_TRAILING_WHITESPACE)
    endif()
    # No Python or no connective: use the settings recorded in connective.lock.
    if(NOT _has_connective EQUAL 0)
        if(NOT EXISTS "${_a_ROOT}/connective.lock")
            message(FATAL_ERROR "deps: connective is not available and ${_a_ROOT}/connective.lock does not exist")
        endif()
        _connective_deps_lock_json("${_a_ROOT}/connective.lock" _json)
        _connective_deps_check_fresh("${_a_ROOT}")
        if(_py STREQUAL "")
            message(STATUS "deps: no Python interpreter found, using connective.lock")
        else()
            if(_why STREQUAL "")
                set(_why "it could not be run: ${_has_connective}")
            endif()
            message(STATUS "deps: ${_py}: ${_why}; using connective.lock (to use another Python: -DCONNECTIVE_DEPS_PYTHON=<path>)")
        endif()
        set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_JSON "${_json}")
        set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_ROOT "${_a_ROOT}")
        set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_PYTHON_EXE "${_py}")
        set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_FROM_SNAPSHOT TRUE)
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/connective-deps")
        file(WRITE "${CMAKE_BINARY_DIR}/connective-deps/pin.txt" "${CONNECTIVE_DEPS_PIN}\n")
        if(NOT CMAKE_SCRIPT_MODE_FILE)
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_a_ROOT}/connective.lock")
        endif()
        return()
    endif()
    execute_process(
        COMMAND "${_py}" -m connective deps export --root "${_a_ROOT}"
        OUTPUT_VARIABLE _json ERROR_VARIABLE _err RESULT_VARIABLE _rc)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "deps: `${_py} -m connective deps export` failed (is connective installed for that interpreter?):\n${_err}")
    endif()
    if(NOT _err STREQUAL "")
        message(WARNING "deps: ${_err}")
    endif()
    set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_JSON "${_json}")
    set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_ROOT "${_a_ROOT}")
    set_property(GLOBAL PROPERTY CONNECTIVE_DEPS_PYTHON_EXE "${_py}")
    # `connective deps record` refuses when this configure used the recorded tags.
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/connective-deps")
    file(WRITE "${CMAKE_BINARY_DIR}/connective-deps/pin.txt" "${CONNECTIVE_DEPS_PIN}\n")
    if(NOT CMAKE_SCRIPT_MODE_FILE)
        foreach(_f connective.toml pyproject.toml connective.lock)
            if(EXISTS "${_a_ROOT}/${_f}")
                set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_a_ROOT}/${_f}")
            endif()
        endforeach()
    endif()
endfunction()

# connective_deps_names(<out>): the dependency names, in file order.
function(connective_deps_names out)
    get_property(_json GLOBAL PROPERTY CONNECTIVE_DEPS_JSON)
    string(JSON _members ERROR_VARIABLE _err LENGTH "${_json}" dependencies)
    set(_names "")
    if(NOT _err AND _members GREATER 0)
        math(EXPR _last "${_members} - 1")
        foreach(_i RANGE ${_last})
            string(JSON _n MEMBER "${_json}" dependencies ${_i})
            list(APPEND _names "${_n}")
        endforeach()
    endif()
    set(${out} "${_names}" PARENT_SCOPE)
endfunction()

# --- python providers (python, uv, pip) ----------------------------------------------------------------------------

function(_connective_deps_python_env_path target_dir out)
    if(WIN32)
        set(_sep ";")
    else()
        set(_sep ":")
    endif()
    set(_path "${target_dir}")
    if(DEFINED ENV{PYTHONPATH} AND NOT "$ENV{PYTHONPATH}" STREQUAL "")
        set(_path "${target_dir}${_sep}$ENV{PYTHONPATH}")
    endif()
    set(${out} "${_path}" PARENT_SCOPE)
endfunction()

# Runs `<command>` with <target_dir> in front of PYTHONPATH; <out> is the trimmed stdout, empty on failure.
function(_connective_deps_run out target_dir)
    _connective_deps_python_env_path("${target_dir}" _pp)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env "PYTHONPATH=${_pp}" ${ARGN}
        OUTPUT_VARIABLE _out ERROR_VARIABLE _errout RESULT_VARIABLE _rc
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT _rc EQUAL 0)
        set(_out "")
    endif()
    set(${out} "${_out}" PARENT_SCOPE)
endfunction()

# Runs `<python> <args>` with <target_dir> in front of PYTHONPATH; <out> is the trimmed stdout, empty on failure.
function(_connective_deps_python_run out py target_dir)
    _connective_deps_run(_out "${target_dir}" "${py}" ${ARGN})
    set(${out} "${_out}" PARENT_SCOPE)
endfunction()

# Runs a `python.commands.*` command: every <PYTHON> in it is the interpreter <py>. A command whose first word is not <PYTHON>
# starts a console script, which is looked for in the scripts directory of <target_dir> first (bin, or Scripts on Windows) and
# then on PATH. The words have no semicolon in them: it would split the argument (CMake list).
function(_connective_deps_command_run out py target_dir)
    list(GET ARGN 0 _first)
    set(_words)
    foreach(_w IN LISTS ARGN)
        string(REPLACE "<PYTHON>" "${py}" _w "${_w}")
        list(APPEND _words "${_w}")
    endforeach()
    if(_first MATCHES "<PYTHON>")
        _connective_deps_run(_out "${target_dir}" ${_words})
    else()
        list(POP_FRONT _words _first)
        set(_exe "${_first}")
        foreach(_dir "${target_dir}/bin" "${target_dir}/Scripts")
            foreach(_name "${_first}" "${_first}.exe")
                if(_exe STREQUAL _first AND EXISTS "${_dir}/${_name}" AND NOT IS_DIRECTORY "${_dir}/${_name}")
                    set(_exe "${_dir}/${_name}")
                endif()
            endforeach()
        endforeach()
        _connective_deps_run(_out "${target_dir}" "${_exe}" ${_words})
    endif()
    set(${out} "${_out}" PARENT_SCOPE)
endfunction()

# The version in what a `python.commands.version` command printed: the first line, and in it the first word that is a plain number (a leading v
# is dropped), so "0.8.1", "httpp 0.8.1" (what argparse's `version=` prints) and "httpp 0.8.1 (build 7)" all give 0.8.1. When no
# word is a plain number the last word stays as it is ("0.0.0+unknown" then satisfies only an empty spec, section 5.6). Empty
# output stays empty.
function(_connective_deps_version_from_output out raw)
    # REGEX MATCH with a pattern that can match nothing is an error in CMake 3.21 to 3.31, so the first line is cut with REPLACE
    string(STRIP "${raw}" _line)
    string(REGEX REPLACE "[\r\n].*$" "" _line "${_line}")
    string(STRIP "${_line}" _line)
    string(REGEX REPLACE "[ \t]+" ";" _words "${_line}")
    set(_version "")
    set(_last "")
    foreach(_w IN LISTS _words)
        set(_last "${_w}")
        if(_w MATCHES "^v?([0-9]+(\\.[0-9]+)*)$")
            set(_version "${CMAKE_MATCH_1}")
            break()
        endif()
    endforeach()
    if(_version STREQUAL "")
        set(_version "${_last}")
    endif()
    set(${out} "${_version}" PARENT_SCOPE)
endfunction()

# Asks the package for its CMake directory and version. Sets _py_cmake_dir and _py_version in the caller, empty when the
# package is not importable. The CMake dir is what <cmake_dir_command> prints. The version comes from <version_command> when
# it is not empty (and prints something) and from the package metadata otherwise.
function(_connective_deps_python_query py target_dir package cmake_dir_command version_command)
    _connective_deps_command_run(_cmake_dir "${py}" "${target_dir}" ${cmake_dir_command})
    set(_version "")
    if(_cmake_dir AND NOT version_command STREQUAL "")
        _connective_deps_command_run(_version "${py}" "${target_dir}" ${version_command})
        _connective_deps_version_from_output(_version "${_version}")
    endif()
    if(_cmake_dir AND _version STREQUAL "")
        _connective_deps_python_run(_version "${py}" "${target_dir}" -c
            "import sys, importlib.metadata as m\nprint(m.version(sys.argv[1]))" ${package})
    endif()
    set(_py_cmake_dir "${_cmake_dir}" PARENT_SCOPE)
    set(_py_version "${_version}" PARENT_SCOPE)
endfunction()

# Installs <requirement> into <target_dir> with <installer> (uv or pip). Returns without a result: the caller asks again.
function(_connective_deps_python_install installer py target_dir requirement)
    if(installer STREQUAL "uv")
        find_program(_connective_uv uv)
        if(NOT _connective_uv)
            message(STATUS "deps: uv was not found")
            return()
        endif()
        set(_cmd "${_connective_uv}" pip install --python "${py}" --quiet --no-deps --target "${target_dir}" "${requirement}")
    else()
        set(_cmd "${py}" -m pip install --disable-pip-version-check --quiet --upgrade --no-deps --target "${target_dir}" "${requirement}")
    endif()
    message(STATUS "deps: ${installer} install ${requirement}")
    execute_process(COMMAND ${_cmd} RESULT_VARIABLE _rc OUTPUT_VARIABLE _o ERROR_VARIABLE _e)
    if(NOT _rc EQUAL 0)
        message(STATUS "deps: ${installer} install ${requirement} failed:\n${_o}${_e}")
    endif()
endfunction()

# The caller sets _CONNECTIVE_INSTALLER (auto, uv or pip). Sets _connective_dep_ok, _connective_dep_version, _connective_dep_cmake_dir,
# _connective_dep_installer in the caller.
function(_connective_deps_provider_python name json)
    set(_connective_dep_ok FALSE PARENT_SCOPE)
    string(JSON _type ERROR_VARIABLE _err TYPE "${json}" dependencies ${name} python)
    if(_err OR NOT _type STREQUAL "OBJECT")
        message(STATUS "deps: ${name}: no python.* settings, so the python provider is off")
        return()
    endif()
    _connective_json_get(_package "${json}" dependencies ${name} python package)
    _connective_json_list(_cmake_dir_command "${json}" dependencies ${name} python cmake_dir_command)
    _connective_json_list(_version_command "${json}" dependencies ${name} python version_command)
    _connective_json_get(_spec "${json}" dependencies ${name} version_spec)
    _connective_json_get(_locked "${json}" dependencies ${name} lock version)

    set(_installer "${_CONNECTIVE_INSTALLER}")
    if(_installer STREQUAL "auto")
        find_program(_connective_uv uv)
        if(_connective_uv)
            set(_installer uv)
        else()
            set(_installer pip)
        endif()
    endif()

    _connective_deps_interpreter(_py)
    if(_py STREQUAL "")
        message(STATUS "deps: ${name}: no Python interpreter found (set CONNECTIVE_DEPS_PYTHON)")
        return()
    endif()

    string(TOLOWER "${name}" _lname)
    set(_target_dir "${CMAKE_BINARY_DIR}/connective-deps/python/${_lname}")

    _connective_deps_python_query("${_py}" "${_target_dir}" "${_package}" "${_cmake_dir_command}" "${_version_command}")
    set(_found_cmake_dir "${_py_cmake_dir}")
    set(_found_version "${_py_version}")

    set(_good FALSE)
    if(_found_cmake_dir)
        connective_version_satisfies("${_found_version}" "${_spec}" _good)
    endif()
    # Install when nothing usable is there, or when pinned and what is there is not the recorded version. When installing
    # is not allowed, whatever is in range is used (and warned about by connective_resolve_dep if it is not the recorded one).
    set(_want_install FALSE)
    if(NOT _good)
        set(_want_install TRUE)
    elseif(CONNECTIVE_DEPS_PIN AND _locked AND NOT _found_version VERSION_EQUAL _locked)
        set(_want_install TRUE)
    endif()
    if(_want_install AND NOT CONNECTIVE_DEPS_OFFLINE)
        if(CONNECTIVE_DEPS_PIN AND _locked)
            set(_requirement "${_package}==${_locked}")
        else()
            string(REPLACE " " "" _requirement "${_package}${_spec}")
        endif()
        _connective_deps_python_install("${_installer}" "${_py}" "${_target_dir}" "${_requirement}")
        _connective_deps_python_query("${_py}" "${_target_dir}" "${_package}" "${_cmake_dir_command}" "${_version_command}")
        set(_found_cmake_dir "${_py_cmake_dir}")
        set(_found_version "${_py_version}")
        set(_good FALSE)
        if(_found_cmake_dir)
            connective_version_satisfies("${_found_version}" "${_spec}" _good)
        endif()
    endif()

    if(NOT _found_cmake_dir OR NOT _good)
        message(STATUS "deps: ${name}: python package '${_package}' ${_spec} not usable (found: '${_found_version}')")
        return()
    endif()

    _connective_json_get(_find_package "${json}" dependencies ${name} find_package)
    set(${_find_package}_DIR "${_found_cmake_dir}" CACHE PATH "${name}: CMake directory of the Python package" FORCE)
    find_package(${_find_package} CONFIG QUIET)
    if(NOT ${_find_package}_FOUND)
        message(STATUS "deps: ${name}: find_package(${_find_package}) found nothing in ${_found_cmake_dir}")
        return()
    endif()
    set(_connective_dep_ok TRUE PARENT_SCOPE)
    set(_connective_dep_version "${_found_version}" PARENT_SCOPE)
    set(_connective_dep_cmake_dir "${_found_cmake_dir}" PARENT_SCOPE)
    set(_connective_dep_installer "${_installer}" PARENT_SCOPE)
endfunction()

# --- fetch provider ------------------------------------------------------------------------------------------------

# tag-format: how a version becomes a tag name, with %s for the version: "v%s" (v2.2.0, the default), "%s" (2.2.0),
# "release-%s". It must contain %s exactly once.
function(_connective_deps_check_tag_format format)
    string(REGEX MATCHALL "%s" _m "${format}")
    list(LENGTH _m _n)
    if(NOT _n EQUAL 1)
        message(FATAL_ERROR "deps: tag-format '${format}' must contain %s exactly once (for the version)")
    endif()
endfunction()

function(_connective_deps_tag_name out format version)
    _connective_deps_check_tag_format("${format}")
    string(REPLACE "%s" "${version}" _tag "${format}")
    set(${out} "${_tag}" PARENT_SCOPE)
endfunction()

# The regex that matches a tag made by <format> and captures the version in group 1 (CMake regex, special characters of the
# text around %s escaped).
function(_connective_deps_tag_regex out format)
    _connective_deps_check_tag_format("${format}")
    string(FIND "${format}" "%s" _at)
    string(SUBSTRING "${format}" 0 ${_at} _before)
    math(EXPR _after_at "${_at} + 2")
    string(SUBSTRING "${format}" ${_after_at} -1 _after)
    foreach(_part _before _after)
        string(REGEX REPLACE "([][^$.*+?()|\\\\-])" "\\\\\\1" ${_part} "${${_part}}")
    endforeach()
    set(${out} "^${_before}([0-9][0-9.]*)${_after}$" PARENT_SCOPE)
endfunction()

# The highest tag of <git_url> made by <tag_format> whose version satisfies <spec>; sets <out> to that version.
function(_connective_deps_latest_tag out git_url tag_format spec)
    set(${out} "" PARENT_SCOPE)
    execute_process(COMMAND git ls-remote --tags --refs "${git_url}"
        OUTPUT_VARIABLE _refs RESULT_VARIABLE _rc ERROR_QUIET)
    if(NOT _rc EQUAL 0)
        return()
    endif()
    _connective_deps_tag_regex(_regex "${tag_format}")
    string(REPLACE "\n" ";" _lines "${_refs}")
    set(_versions "")
    foreach(_line IN LISTS _lines)
        string(REGEX REPLACE "^[0-9a-f]+[ \t]+refs/tags/" "" _name "${_line}")
        if(_name MATCHES "${_regex}")
            connective_version_satisfies("${CMAKE_MATCH_1}" "${spec}" _ok)
            if(_ok)
                list(APPEND _versions "${CMAKE_MATCH_1}")
            endif()
        endif()
    endforeach()
    if(_versions)
        list(SORT _versions COMPARE NATURAL ORDER DESCENDING)
        list(GET _versions 0 _best)
        set(${out} "${_best}" PARENT_SCOPE)
    endif()
endfunction()

# Sets _connective_dep_ok, _connective_dep_version, _connective_dep_tag, _connective_dep_commit in the caller.
function(_connective_deps_provider_fetch name json)
    set(_connective_dep_ok FALSE PARENT_SCOPE)
    _connective_json_get(_url "${json}" dependencies ${name} fetch url)
    if(_url STREQUAL "")
        message(STATUS "deps: ${name}: no fetch.url in the settings, so the fetch provider is off")
        return()
    endif()
    _connective_json_get_default(_tag_format "v%s" "${json}" dependencies ${name} fetch tag_format)  # v2.2.0; "%s" for 2.2.0
    _connective_json_get(_spec "${json}" dependencies ${name} version_spec)
    _connective_json_get(_locked_tag "${json}" dependencies ${name} lock tag)
    _connective_json_get(_locked_version "${json}" dependencies ${name} lock version)
    _connective_json_get(_locked_commit "${json}" dependencies ${name} lock commit)

    if(CONNECTIVE_DEPS_PIN)
        if(_locked_tag STREQUAL "")
            message(STATUS "deps: ${name}: CONNECTIVE_DEPS_PIN is ON but connective.lock has no tag for it "
                           "(first build: -DCONNECTIVE_DEPS_PIN=OFF, then build the connective_deps_record target)")
            return()
        endif()
        set(_tag "${_locked_tag}")  # a tag or a commit id, used as it is
        set(_version "${_locked_version}")
    else()
        _connective_deps_latest_tag(_version "${_url}" "${_tag_format}" "${_spec}")
        if(_version STREQUAL "")
            message(STATUS "deps: ${name}: no tag of ${_url} satisfies '${_spec}'")
            return()
        endif()
        _connective_deps_tag_name(_tag "${_tag_format}" "${_version}")
    endif()

    # Options of the dependency's own CMake (BUILD_PYTHON=OFF and the like).
    string(JSON _opts ERROR_VARIABLE _e GET "${json}" dependencies ${name} fetch build_options)
    if(NOT _e)
        string(JSON _n LENGTH "${_opts}")
        if(_n GREATER 0)
            math(EXPR _last "${_n} - 1")
            foreach(_i RANGE ${_last})
                string(JSON _key MEMBER "${_opts}" ${_i})
                string(JSON _val GET "${_opts}" "${_key}")
                if(_val MATCHES "^(ON|OFF)$")
                    set(${_key} ${_val} CACHE BOOL "" FORCE)
                else()
                    set(${_key} "${_val}" CACHE STRING "" FORCE)
                endif()
            endforeach()
        endif()
    endif()

    if(_CONNECTIVE_DEP_OPTIONAL AND NOT CONNECTIVE_DEPS_OFFLINE)
        # FetchContent aborts the whole configure when a clone fails, so an optional dependency checks first.
        execute_process(COMMAND git ls-remote --exit-code "${_url}" "${_tag}"
            RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_QUIET)
        if(NOT _rc EQUAL 0)
            message(STATUS "deps: ${name}: ${_tag} of ${_url} cannot be reached")
            return()
        endif()
    endif()
    include(FetchContent)
    if(CONNECTIVE_DEPS_OFFLINE)
        set(FETCHCONTENT_FULLY_DISCONNECTED ON)
    endif()
    # One tag, depth 1: no history is downloaded. A commit id cannot be fetched shallow.
    _connective_deps_tag_regex(_tag_regex "${_tag_format}")
    if(_tag MATCHES "${_tag_regex}")
        set(_shallow TRUE)
    else()
        set(_shallow FALSE)
    endif()
    # The recorded commit is checked right after the clone and before add_subdirectory: a moved tag must not get to
    # run any CMake code.
    set(_verify "")
    if(CONNECTIVE_DEPS_PIN AND _locked_commit)
        set(_script "${CMAKE_BINARY_DIR}/connective-deps/verify-${name}.cmake")
        file(WRITE "${_script}"
            "execute_process(COMMAND git rev-parse HEAD OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE)\n"
            "if(NOT head STREQUAL \"${_locked_commit}\")\n"
            "    message(FATAL_ERROR \"deps: ${name}: ${_tag} is at \${head} but connective.lock recorded ${_locked_commit}.\\n\"\n"
            "                        \"The tag was moved. Fix the tag, or record the new commit on purpose.\")\n"
            "endif()\n")
        set(_verify PATCH_COMMAND "${CMAKE_COMMAND}" -P "${_script}")
    endif()
    # Submodules only on request (fetch.submodules). The empty GIT_SUBMODULES that turns them off cannot be passed through a
    # variable (CMake drops an empty argument), hence two calls.
    _connective_json_get_default(_submodules OFF "${json}" dependencies ${name} fetch submodules)
    if(_submodules)
        FetchContent_Declare(${name}
            ${_verify}
            GIT_REPOSITORY "${_url}"
            GIT_TAG "${_tag}"
            GIT_SHALLOW ${_shallow}
            GIT_PROGRESS FALSE)
    else()
        FetchContent_Declare(${name}
            ${_verify}
            GIT_REPOSITORY "${_url}"
            GIT_TAG "${_tag}"
            GIT_SHALLOW ${_shallow}
            GIT_SUBMODULES ""
            GIT_PROGRESS FALSE)
    endif()
    message(STATUS "deps: fetching ${name} ${_tag} (git)")
    # A fetched project often has modules of the same name as ours (Startup, Optimize, ...) and adds its own cmake/ AFTER
    # ours, so `include(Optimize)` in it would silently find OUR file. The entries of CMAKE_MODULE_PATH inside this project's
    # source or build tree are hidden while it configures; the others (a package manager's, a toolchain's) stay. This is a
    # function: the value is local to it and the caller's CMAKE_MODULE_PATH is untouched.
    set(_connective_module_path "")
    foreach(_dir IN LISTS CMAKE_MODULE_PATH)
        set(_ours FALSE)
        foreach(_root IN ITEMS "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}")
            cmake_path(IS_PREFIX _root "${_dir}" NORMALIZE _inside)
            if(_inside)
                set(_ours TRUE)
            endif()
        endforeach()
        if(NOT _ours)
            list(APPEND _connective_module_path "${_dir}")
        endif()
    endforeach()
    set(CMAKE_MODULE_PATH "${_connective_module_path}")
    FetchContent_MakeAvailable(${name})
    string(TOLOWER "${name}" _lname)
    FetchContent_GetProperties(${name})
    set(_src "${${_lname}_SOURCE_DIR}")

    execute_process(COMMAND git -C "${_src}" rev-parse HEAD
        OUTPUT_VARIABLE _commit OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _rc ERROR_QUIET)
    if(NOT _rc EQUAL 0)
        set(_commit "")
    endif()
    if(CONNECTIVE_DEPS_PIN AND _locked_commit AND _commit AND NOT _commit STREQUAL _locked_commit)
        message(FATAL_ERROR "deps: ${name}: ${_tag} is at ${_commit} but connective.lock recorded ${_locked_commit}.\n"
                            "The tag was moved. Fix the tag, or record the new commit on purpose.")
    endif()
    set(_connective_dep_ok TRUE PARENT_SCOPE)
    set(_connective_dep_version "${_version}" PARENT_SCOPE)
    set(_connective_dep_tag "${_tag}" PARENT_SCOPE)
    set(_connective_dep_commit "${_commit}" PARENT_SCOPE)
    set(_connective_dep_source "${_src}" PARENT_SCOPE)
endfunction()

# --- system provider -----------------------------------------------------------------------------------------------

function(_connective_deps_provider_system name json)
    set(_connective_dep_ok FALSE PARENT_SCOPE)
    _connective_json_get(_find_package "${json}" dependencies ${name} find_package)
    _connective_json_get(_spec "${json}" dependencies ${name} version_spec)
    find_package(${_find_package} CONFIG QUIET)
    if(NOT ${_find_package}_FOUND)
        message(STATUS "deps: ${name}: find_package(${_find_package}) found nothing on the system")
        return()
    endif()
    connective_version_satisfies("${${_find_package}_VERSION}" "${_spec}" _ok)
    if(NOT _ok)
        message(STATUS "deps: ${name}: the system has ${${_find_package}_VERSION}, which does not satisfy '${_spec}'")
        return()
    endif()
    set(_connective_dep_ok TRUE PARENT_SCOPE)
    set(_connective_dep_version "${${_find_package}_VERSION}" PARENT_SCOPE)
    set(_connective_dep_cmake_dir "${${_find_package}_DIR}" PARENT_SCOPE)
endfunction()

# --- resolving -----------------------------------------------------------------------------------------------------

# The providers to try for one dependency, in order. A forced provider (CONNECTIVE_DEPS_PROVIDER[_<N>] other than auto) is the
# only one. With auto the default order is python, fetch (system never); the provider recorded in the lock goes first (uv and
# pip count as python); a preferred provider goes before that and keeps the others after it. Preferring uv or pip tries that one
# instead of python.
function(_connective_deps_provider_order name json out)
    _connective_deps_uname(_uname "${name}")
    set(_valid "python|uv|pip|fetch|system")
    set(_choice "${CONNECTIVE_DEPS_PROVIDER}")
    if(DEFINED CONNECTIVE_DEPS_PROVIDER_${_uname} AND NOT "${CONNECTIVE_DEPS_PROVIDER_${_uname}}" STREQUAL "")
        set(_choice "${CONNECTIVE_DEPS_PROVIDER_${_uname}}")
    endif()
    if(_choice MATCHES "^(${_valid})$")
        set(${out} ${_choice} PARENT_SCOPE)
        return()
    elseif(_choice STREQUAL "lock") # what connective.lock records and nothing else
        _connective_json_get(_locked "${json}" dependencies ${name} lock provider)
        if(_locked STREQUAL "fetch")
            set(${out} fetch PARENT_SCOPE)
        elseif(_locked MATCHES "^(uv|pip)$") # one kind in the lock
            set(${out} python PARENT_SCOPE)
        else()
            message(FATAL_ERROR "deps: ${name}: the provider is 'lock' but connective.lock records none for it; "
                                "record it, or use -DCONNECTIVE_DEPS_PROVIDER_${_uname}=auto")
        endif()
        return()
    elseif(NOT _choice STREQUAL "auto")
        message(FATAL_ERROR "deps: CONNECTIVE_DEPS_PROVIDER must be auto, lock, python, uv, pip, fetch or system, not '${_choice}'")
    endif()
    set(_order python fetch)
    _connective_json_get(_locked "${json}" dependencies ${name} lock provider)
    if(_locked STREQUAL "fetch")
        set(_order fetch python)
    endif()
    _connective_json_get(_prefer "${json}" dependencies ${name} prefer_provider)
    if(NOT "${CONNECTIVE_DEPS_PREFER_PROVIDER}" STREQUAL "")
        set(_prefer "${CONNECTIVE_DEPS_PREFER_PROVIDER}")
    endif()
    if(DEFINED CONNECTIVE_DEPS_PREFER_PROVIDER_${_uname} AND NOT "${CONNECTIVE_DEPS_PREFER_PROVIDER_${_uname}}" STREQUAL "")
        set(_prefer "${CONNECTIVE_DEPS_PREFER_PROVIDER_${_uname}}")
    endif()
    if(NOT "${_prefer}" STREQUAL "")
        if(NOT _prefer MATCHES "^(${_valid})$")
            message(FATAL_ERROR "deps: the preferred provider of ${name} must be python, uv, pip, fetch or system, not '${_prefer}'")
        endif()
        if(_prefer STREQUAL "uv" OR _prefer STREQUAL "pip")
            list(REMOVE_ITEM _order python)
        else()
            list(REMOVE_ITEM _order ${_prefer})
        endif()
        set(_order ${_prefer} ${_order})
    endif()
    set(${out} "${_order}" PARENT_SCOPE)
endfunction()

function(connective_resolve_dep name)
    get_property(_json GLOBAL PROPERTY CONNECTIVE_DEPS_JSON)
    if(NOT _json)
        message(FATAL_ERROR "deps: call connective_deps_load() before connective_resolve_dep()")
    endif()
    string(JSON _entry ERROR_VARIABLE _err GET "${_json}" dependencies ${name})
    if(_err)
        message(FATAL_ERROR "deps: '${name}' is not declared in the settings ([deps.${name}] of connective.toml)")
    endif()

    _connective_deps_uname(_uname "${name}")
    string(TOLOWER "${name}" _lname)
    _connective_json_get(_optional "${_json}" dependencies ${name} optional)
    set(_CONNECTIVE_DEP_OPTIONAL ${_optional})  # read by the providers
    set(_dir "${CMAKE_BINARY_DIR}/connective-deps")
    file(MAKE_DIRECTORY "${_dir}")
    # No leftovers of an earlier configure: `connective deps record` trusts these files.
    file(REMOVE "${_dir}/${_lname}.provider.txt" "${_dir}/${_lname}.version.txt" "${_dir}/${_lname}.tag.txt"
                "${_dir}/${_lname}.commit.txt")
    set(CONNECTIVE_DEP_${_uname}_FOUND FALSE PARENT_SCOPE)
    if(_optional AND CONNECTIVE_DEPS_SKIP_${_uname})
        message(STATUS "deps: ${name}: skipped (CONNECTIVE_DEPS_SKIP_${_uname}), optional")
        file(WRITE "${_dir}/${_lname}.provider.txt" "none\n")
        return()
    endif()
    _connective_deps_provider_order(${name} "${_json}" _order)

    set(_used "")
    foreach(_provider IN LISTS _order)
        set(_connective_dep_ok FALSE)
        set(_connective_dep_version "")
        set(_connective_dep_tag "")
        set(_connective_dep_commit "")
        set(_connective_dep_cmake_dir "")
        set(_connective_dep_source "")
        set(_connective_dep_installer "")
        set(_CONNECTIVE_INSTALLER auto)
        set(_family ${_provider})
        if(_provider STREQUAL "uv" OR _provider STREQUAL "pip")
            set(_CONNECTIVE_INSTALLER ${_provider})
            set(_family python)
        endif()
        cmake_language(CALL _connective_deps_provider_${_family} ${name} "${_json}")
        if(_connective_dep_ok)
            set(_used ${_provider})
            break()
        endif()
    endforeach()
    if(NOT _used AND _optional)
        message(STATUS "deps: ${name}: not found (tried: ${_order}), optional, so it is left out")
        file(WRITE "${_dir}/${_lname}.provider.txt" "none\n")
        return()
    endif()
    if(NOT _used)
        message(FATAL_ERROR "deps: could not get '${name}' (tried: ${_order}). See the lines starting with 'deps:' above.\n"
                            "Options: -DCONNECTIVE_DEPS_PROVIDER=python|uv|pip|fetch|system, -D${name}_DIR=<dir with ${name}Config.cmake>.")
    endif()
    # What delivered it: the installer for the python providers, never the word python.
    if(_connective_dep_installer)
        set(_used "${_connective_dep_installer}")
    endif()

    # Every target the rest of the build links must exist, whatever provider made it.
    string(JSON _nt ERROR_VARIABLE _e LENGTH "${_entry}" targets)
    if(NOT _e AND _nt GREATER 0)
        math(EXPR _last "${_nt} - 1")
        foreach(_i RANGE ${_last})
            string(JSON _t GET "${_entry}" targets ${_i})
            if(NOT TARGET ${_t})
                message(FATAL_ERROR "deps: ${name} came from the ${_used} provider but target ${_t} does not exist")
            endif()
        endforeach()
    endif()

    # Warn when this is not the version that was tested.
    _connective_json_get(_locked "${_json}" dependencies ${name} lock version)
    if(_locked AND NOT "${_connective_dep_version}" VERSION_EQUAL "${_locked}")
        set(_msg "deps: ${name} ${_connective_dep_version} is not the tested version (${_locked}, connective.lock)")
        if(CONNECTIVE_DEPS_STRICT)
            message(FATAL_ERROR "${_msg}")
        endif()
        message(WARNING "${_msg}")
    endif()

    # What was really used, for `connective deps record` and for people reading the build log. A python provider has no tag
    # of its own: it is the version written the way the fetch provider would name it.
    if(NOT _connective_dep_tag AND _connective_dep_version)
        _connective_json_get_default(_tag_format "v%s" "${_json}" dependencies ${name} fetch tag_format)
        _connective_deps_tag_name(_connective_dep_tag "${_tag_format}" "${_connective_dep_version}")
    endif()
    file(WRITE "${_dir}/${_lname}.provider.txt" "${_used}\n")
    file(WRITE "${_dir}/${_lname}.version.txt" "${_connective_dep_version}\n")
    file(WRITE "${_dir}/${_lname}.tag.txt" "${_connective_dep_tag}\n")
    file(WRITE "${_dir}/${_lname}.commit.txt" "${_connective_dep_commit}\n")
    set(CONNECTIVE_DEP_${_uname}_FOUND TRUE PARENT_SCOPE)
    set(CONNECTIVE_DEP_${_uname}_PROVIDER "${_used}" PARENT_SCOPE)
    set(CONNECTIVE_DEP_${_uname}_VERSION "${_connective_dep_version}" PARENT_SCOPE)
    # What connective_install_dep() and connective_package() need later, from any directory.
    set_property(GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_RESOLVED TRUE)
    set_property(GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_VERSION "${_connective_dep_version}")
    set_property(GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_PROVIDER "${_used}")
    set_property(GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_SOURCE_DIR "${_connective_dep_source}")
    set_property(GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_CMAKE_DIR "${_connective_dep_cmake_dir}")
    message(STATUS "deps: ${name} ${_connective_dep_version} (${_used})")
endfunction()

# --- recording the tested tag --------------------------------------------------------------------------------------

# connective_deps_record_target(): adds the target `connective_deps_record`: after the tests passed, `cmake --build . --target
# connective_deps_record` writes what this build resolved into connective.lock. It refuses when CONNECTIVE_DEPS_PIN was ON.
function(connective_deps_record_target)
    get_property(_root GLOBAL PROPERTY CONNECTIVE_DEPS_ROOT)
    get_property(_py GLOBAL PROPERTY CONNECTIVE_DEPS_PYTHON_EXE)
    if(NOT _root)
        message(FATAL_ERROR "deps: call connective_deps_load() before connective_deps_record_target()")
    endif()
    get_property(_snapshot GLOBAL PROPERTY CONNECTIVE_DEPS_FROM_SNAPSHOT)
    if(_snapshot)
        message(VERBOSE "deps: no connective_deps_record target (connective not used)")
        return()
    endif()
    add_custom_target(connective_deps_record
        COMMAND "${_py}" -m connective deps record --root "${_root}" --build-dir "${CMAKE_BINARY_DIR}"
        COMMENT "Recording the resolved dependencies in connective.lock"
        VERBATIM USES_TERMINAL)
endfunction()

# --- bundling: what goes into install() next to the rest -----------------------------------------------------------
#
#   connective_package(<package-dir> [TARGET <module-target>...] [RUNTIME_DIR <name>])
#   connective_install_dep(<name> [RUNTIME [DESTINATION <dir>]] [HEADERS [DESTINATION <dir>]] [LICENSE [DESTINATION <dir>]]
#                              [SDK [DESTINATION <dir>]])
#
# Calling connective_install_dep() is what ships a dependency inside the wheel (there is no switch in the settings; an `if()`
# around the call is the project's own). The destinations are install() destinations (relative to the wheel root with
# scikit-build-core): the project decides, connective only does the install().
#
#   RUNTIME   the shared library (.dll, .so, .dylib) of the dependency's targets
#   HEADERS   the include directories of those targets (without generator expressions)
#   LICENSE   the license files (LICENSE*, LICENCE*, COPYING*, NOTICE*): of the fetched source, or of the Python package
#   SDK       what a C++ installation needs of a dependency that came from a Python package (providers python, uv, pip): the
#             shared library, the headers and a CMake package written here (lib/cmake/<n>/<n>Config.cmake), in the usual layout,
#             below DESTINATION (default: the install prefix), so that `cmake --install` of the project holds both and
#             find_package(<n>) from the prefix works. Nothing for fetch (its own install() rules join ours) and system.
#   no keyword at all means RUNTIME and LICENSE
#
# Without DESTINATION the files go below <package-dir>/<RUNTIME_DIR>/<name>/ (RUNTIME_DIR defaults to connective_runtime):
#   lib/  include/  licenses/
#
# connective_package() also installs, into <package-dir>/<RUNTIME_DIR>/:
#   __init__.py   a small module that the package imports first: `from . import connective_runtime`. It registers the
#                 bundled DLL directories with os.add_dll_directory() on Windows (a wheel has no rpath there), and the
#                 directory of the shared library of every `runtime = true` dependency's Python package (found on sys.path,
#                 not imported; the rpath does it elsewhere), and has __version__, DEPS (name -> version), DLL_DIRS and RUNTIME_DLL_DIRS.
#   bundle.json   the report: every dependency the build resolved (version, provider) and what of it went into the wheel
#                 (destination, file names). `connective bundle <wheel | directory>` reads it.
# TARGET modules get an INSTALL_RPATH ($ORIGIN, @loader_path) that finds the bundled libraries on Linux and macOS.
# connective_package() may come before or after connective_install_dep(): both files are written at the end of the top-level
# CMakeLists.

# _connective_bundle_destination(<out> <default> <arg>...): the value after DESTINATION in <arg>..., else <default>.
function(_connective_bundle_destination out default)
    set(_dest "${default}")
    if(ARGC GREATER 2)
        list(GET ARGN 0 _word)
        if(NOT _word STREQUAL "DESTINATION" OR ARGC LESS 4)
            message(FATAL_ERROR "deps: expected `DESTINATION <dir>`, got '${ARGN}'")
        endif()
        list(GET ARGN 1 _dest)
    endif()
    set(${out} "${_dest}" PARENT_SCOPE)
endfunction()

function(connective_package package_dir)
    cmake_parse_arguments(PARSE_ARGV 1 _a "" "RUNTIME_DIR" "TARGET")
    if(_a_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "deps: connective_package: unknown arguments '${_a_UNPARSED_ARGUMENTS}'")
    endif()
    get_property(_json GLOBAL PROPERTY CONNECTIVE_DEPS_JSON)
    if(NOT _json)
        message(FATAL_ERROR "deps: call connective_deps_load() before connective_package()")
    endif()
    get_property(_done GLOBAL PROPERTY CONNECTIVE_PACKAGE_DIR SET)
    if(_done)
        message(FATAL_ERROR "deps: connective_package() is called once per project")
    endif()
    if(NOT _a_RUNTIME_DIR)
        set(_a_RUNTIME_DIR connective_runtime)
    endif()
    set_property(GLOBAL PROPERTY CONNECTIVE_PACKAGE_DIR "${package_dir}")
    set_property(GLOBAL PROPERTY CONNECTIVE_PACKAGE_RUNTIME "${package_dir}/${_a_RUNTIME_DIR}")
    set_property(GLOBAL PROPERTY CONNECTIVE_PACKAGE_TARGETS "${_a_TARGET}")
    set_property(GLOBAL PROPERTY CONNECTIVE_PACKAGE_DLL_DIRS "")
    cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _connective_package_finalize)
endfunction()

# The license files of a dependency: the fetched source, or what sits next to the Python package (a LICENSE file, or the
# license files of its .dist-info). Looks upwards from the CMake directory of the package and stops at the install's root.
function(_connective_bundle_licenses out name)
    _connective_deps_uname(_uname "${name}")
    get_property(_src GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_SOURCE_DIR)
    get_property(_cmake_dir GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_CMAKE_DIR)
    get_property(_json GLOBAL PROPERTY CONNECTIVE_DEPS_JSON)
    _connective_json_get(_package "${_json}" dependencies ${name} python package)
    string(REPLACE "-" "_" _dist "${_package}")
    string(TOLOWER "${name}" _lname)
    set(_stop "${CMAKE_BINARY_DIR}/connective-deps/python/${_lname}")
    set(_patterns LICENSE* LICENCE* COPYING* NOTICE*)

    set(_dirs "")
    if(_src)
        list(APPEND _dirs "${_src}")
    endif()
    set(_dir "${_cmake_dir}")
    foreach(_level RANGE 8)
        if(NOT _dir OR _dir STREQUAL "/")
            break()
        endif()
        list(APPEND _dirs "${_dir}")
        if(_package)
            file(GLOB _dist_infos LIST_DIRECTORIES true "${_dir}/${_dist}-*.dist-info")
            foreach(_info IN LISTS _dist_infos)
                list(APPEND _dirs "${_info}" "${_info}/licenses")
            endforeach()
        endif()
        get_filename_component(_leaf "${_dir}" NAME)
        if(_dir STREQUAL _stop OR _leaf STREQUAL "site-packages" OR _leaf STREQUAL "dist-packages")
            break()
        endif()
        get_filename_component(_dir "${_dir}" DIRECTORY)
    endforeach()

    set(_files "")
    foreach(_d IN LISTS _dirs)
        foreach(_pattern IN LISTS _patterns)
            file(GLOB _found LIST_DIRECTORIES false "${_d}/${_pattern}")
            list(APPEND _files ${_found})
        endforeach()
        if(_files)
            break()  # the nearest directory that has license files
        endif()
    endforeach()
    list(REMOVE_DUPLICATES _files)
    set(${out} "${_files}" PARENT_SCOPE)
endfunction()

# _connective_wheel_libs_dir(<out> <file>): the `<package>.libs` directory that auditwheel (Linux wheels) puts beside the package of <file>
# for the libraries it vendored (libstdc++, libgcc_s, ... with a hash in their names, as the musllinux wheels need), or "".
function(_connective_wheel_libs_dir out file)
    set(${out} "" PARENT_SCOPE)
    cmake_path(GET file PARENT_PATH _dir)
    while(TRUE)
        cmake_path(GET _dir PARENT_PATH _parent)
        if(_parent STREQUAL _dir)
            return()
        endif()
        if(IS_DIRECTORY "${_dir}.libs")
            set(${out} "${_dir}.libs" PARENT_SCOPE)
            return()
        endif()
        set(_dir "${_parent}")
    endwhile()
endfunction()

# _connective_install_dep_sdk(<name> <uname> <entry-json> [DESTINATION <dir>]): `connective_install_dep(<name> SDK ...)`. For a dependency
# that came from a Python package (providers python, uv, pip) it installs, below the destination (default: the install prefix
# itself), what a C++ installation needs of it, in the usual layout:
#   <libdir>/<shared library>           (and the import library on Windows; the DLL goes to <bindir>)
#   <includedir>/...                    the include directories of the targets
#   <libdir>/cmake/<name>/<name>Config.cmake, <name>ConfigVersion.cmake
#   <libdir>/<vendored libraries>       (Linux) the `<package>.libs/` of an auditwheel-repaired wheel, next to the copy of the library, whose RPATH
#                                       is set to $ORIGIN: in the wheel it points at ../../../<package>.libs, which does not exist in the installation
# so `cmake --install` of a project whose dependency lives in site-packages leaves the project and its dependency side by side, and
# find_package(<name>) from that prefix finds the copy. The CMake package is written here, from the targets as they were resolved
# (library file, include directory, interface compile and link options): the one in the Python package is relative to the root of the wheel
# (site-packages), not to itself, so it would not work from another place. Nothing is installed for the other providers: `fetch`
# builds the dependency in this tree (its own install() rules already join ours) and `system` is installed where it is.
function(_connective_install_dep_sdk name uname entry)
    include(GNUInstallDirs)
    include(CMakePackageConfigHelpers)
    _connective_bundle_destination(_dest "." ${ARGN})
    get_property(_provider GLOBAL PROPERTY CONNECTIVE_DEP_${uname}_PROVIDER)
    if(_provider STREQUAL "fetch")
        message(STATUS "deps: ${name}: built in this tree (fetch), its own install() rules install it: SDK installs nothing")
        return()
    elseif(_provider STREQUAL "system")
        message(STATUS "deps: ${name}: found on the system (system), it stays where it is installed: SDK installs nothing")
        return()
    endif()
    get_property(_version GLOBAL PROPERTY CONNECTIVE_DEP_${uname}_VERSION)
    set(_libdir "${CMAKE_INSTALL_LIBDIR}")
    set(_bindir "${CMAKE_INSTALL_BINDIR}")
    set(_incdir "${CMAKE_INSTALL_INCLUDEDIR}")
    set(_runtimedir "${_libdir}")
    if(WIN32)
        set(_runtimedir "${_bindir}")  # a DLL goes beside the executables, its import library to <libdir>
    endif()
    set(_cmakedir "${_libdir}/cmake/${name}")
    # Where the generated config finds the prefix: from its own directory, so the installation can be moved.
    cmake_path(NORMAL_PATH _dest OUTPUT_VARIABLE _dest_n)
    cmake_path(APPEND _root "/connective-prefix" "${_dest_n}")
    cmake_path(NORMAL_PATH _root)
    cmake_path(APPEND _config_dir "${_root}" "${_cmakedir}")
    cmake_path(NORMAL_PATH _config_dir)
    file(RELATIVE_PATH _to_prefix "${_config_dir}" "${_root}")

    set(_config "# Generated by connective (connective_install_dep(${name} SDK)): ${name} ${_version}, from its Python package.\n")
    string(APPEND _config "get_filename_component(_connective_prefix \"\${CMAKE_CURRENT_LIST_DIR}/${_to_prefix}\" ABSOLUTE)\n")
    set(_shipped FALSE)
    string(JSON _nt ERROR_VARIABLE _e LENGTH "${entry}" targets)
    if(NOT _e AND _nt GREATER 0)
        math(EXPR _last "${_nt} - 1")
        foreach(_i RANGE ${_last})
            string(JSON _t GET "${entry}" targets ${_i})
            get_target_property(_alias ${_t} ALIASED_TARGET)
            set(_real ${_t})
            if(_alias)
                set(_real ${_alias})
            endif()
            get_target_property(_type ${_real} TYPE)
            if(NOT _type STREQUAL "SHARED_LIBRARY")
                message(STATUS "deps: ${name}: ${_t} is ${_type}, it has no shared library to install")
                continue()
            endif()
            set(_location "")
            foreach(_property IMPORTED_LOCATION IMPORTED_LOCATION_RELEASE IMPORTED_LOCATION_RELWITHDEBINFO
                              IMPORTED_LOCATION_MINSIZEREL IMPORTED_LOCATION_NOCONFIG IMPORTED_LOCATION_DEBUG)
                get_target_property(_location ${_real} ${_property})
                if(_location)
                    break()
                endif()
            endforeach()
            if(NOT _location)
                message(FATAL_ERROR "deps: connective_install_dep(${name} SDK): ${_t} has no IMPORTED_LOCATION")
            endif()
            get_filename_component(_file "${_location}" NAME)
            install(IMPORTED_RUNTIME_ARTIFACTS ${_real} RUNTIME DESTINATION "${_dest}/${_runtimedir}" LIBRARY DESTINATION "${_dest}/${_runtimedir}")
            if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
                _connective_wheel_libs_dir(_wheel_libs "${_location}")
                if(_wheel_libs)
                    file(GLOB _vendored LIST_DIRECTORIES false "${_wheel_libs}/*")
                    install(FILES ${_vendored} DESTINATION "${_dest}/${_runtimedir}")
                    install(CODE "set(_connective_vendored_user \"${_dest}/${_runtimedir}/${_file}\")")
                    install(CODE [[
                        set(_connective_f "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/${_connective_vendored_user}")
                        file(READ "${_connective_f}" _connective_magic LIMIT 4 HEX)
                        if(NOT _connective_magic STREQUAL "7f454c46")
                            # not an ELF file: nothing to change
                        elseif(CMAKE_VERSION VERSION_LESS 3.21)
                            message(WARNING "deps: the vendored libraries of ${_connective_f} are installed beside it, but its RPATH needs CMake 3.21 to be set to $ORIGIN")
                        else()
                            file(RPATH_SET FILE "${_connective_f}" NEW_RPATH "$ORIGIN")
                        endif()
                    ]])
                endif()
            endif()
            set(_props "IMPORTED_LOCATION \"\${_connective_prefix}/${_runtimedir}/${_file}\"")
            set(_implib "")
            foreach(_property IMPORTED_IMPLIB IMPORTED_IMPLIB_RELEASE IMPORTED_IMPLIB_RELWITHDEBINFO IMPORTED_IMPLIB_MINSIZEREL
                              IMPORTED_IMPLIB_NOCONFIG IMPORTED_IMPLIB_DEBUG)
                get_target_property(_implib ${_real} ${_property})
                if(_implib)
                    break()
                endif()
            endforeach()
            if(_implib)
                get_filename_component(_implib_file "${_implib}" NAME)
                install(FILES "${_implib}" DESTINATION "${_dest}/${_libdir}")
                string(APPEND _props "\n        IMPORTED_IMPLIB \"\${_connective_prefix}/${_libdir}/${_implib_file}\"")
            endif()
            get_target_property(_includes ${_real} INTERFACE_INCLUDE_DIRECTORIES)
            set(_has_headers FALSE)
            foreach(_inc IN LISTS _includes)
                if(_inc MATCHES "^\\$<BUILD_INTERFACE:([^>]*)>$")
                    set(_inc "${CMAKE_MATCH_1}")
                elseif(_inc MATCHES "\\$<")
                    continue()
                endif()
                if(IS_DIRECTORY "${_inc}")
                    install(DIRECTORY "${_inc}/" DESTINATION "${_dest}/${_incdir}")
                    set(_has_headers TRUE)
                endif()
            endforeach()
            if(_has_headers)
                string(APPEND _props "\n        INTERFACE_INCLUDE_DIRECTORIES \"\${_connective_prefix}/${_incdir}\"")
            endif()
            # The rest of the interface goes over as it is (a value may hold generator expressions, hence the bracket argument).
            foreach(_property INTERFACE_COMPILE_OPTIONS INTERFACE_COMPILE_DEFINITIONS INTERFACE_COMPILE_FEATURES INTERFACE_LINK_OPTIONS)
                get_target_property(_value ${_real} ${_property})
                if(_value)
                    string(APPEND _props "\n        ${_property} [==[${_value}]==]")
                endif()
            endforeach()
            string(APPEND _config "if(NOT TARGET ${_t})\n    add_library(${_t} SHARED IMPORTED)\n    set_target_properties(${_t} PROPERTIES\n        ${_props})\nendif()\n")
            set(_shipped TRUE)
        endforeach()
    endif()
    if(NOT _shipped)
        message(WARNING "deps: ${name}: SDK was asked for, but none of its targets is a shared library")
        return()
    endif()
    set(_staging "${CMAKE_BINARY_DIR}/connective-deps/sdk/${name}")
    file(MAKE_DIRECTORY "${_staging}")
    file(WRITE "${_staging}/${name}Config.cmake" "${_config}")
    set(_compat SameMajorVersion)
    if(_version MATCHES "^0\\.")
        set(_compat SameMinorVersion)  # 0.x: the API is not frozen, only the same minor version is compatible
    endif()
    write_basic_package_version_file("${_staging}/${name}ConfigVersion.cmake" VERSION "${_version}" COMPATIBILITY ${_compat})
    install(FILES "${_staging}/${name}Config.cmake" "${_staging}/${name}ConfigVersion.cmake" DESTINATION "${_dest}/${_cmakedir}")
    set_property(GLOBAL PROPERTY CONNECTIVE_BUNDLE_${uname}_SDK "${_dest}")
    message(STATUS "deps: ${name}: its SDK (library, headers, CMake package) is installed to ${_dest}")
endfunction()

function(connective_install_dep name)
    cmake_parse_arguments(PARSE_ARGV 1 _a "" "" "RUNTIME;HEADERS;LICENSE;SDK")
    if(_a_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "deps: connective_install_dep(${name}): unknown arguments '${_a_UNPARSED_ARGUMENTS}'")
    endif()
    get_property(_json GLOBAL PROPERTY CONNECTIVE_DEPS_JSON)
    if(NOT _json)
        message(FATAL_ERROR "deps: call connective_deps_load() before connective_install_dep()")
    endif()
    string(JSON _entry ERROR_VARIABLE _err GET "${_json}" dependencies ${name})
    if(_err)
        message(FATAL_ERROR "deps: '${name}' is not declared in the settings ([deps.${name}] of connective.toml)")
    endif()
    _connective_deps_uname(_uname "${name}")
    get_property(_resolved GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_RESOLVED)
    if(NOT _resolved)
        message(STATUS "deps: ${name}: not resolved, so nothing is installed")
        return()
    endif()
    set(_want_RUNTIME FALSE)
    set(_want_HEADERS FALSE)
    set(_want_LICENSE FALSE)
    set(_want_SDK FALSE)
    foreach(_kind RUNTIME HEADERS LICENSE SDK)
        if(DEFINED _a_${_kind} OR "${_kind}" IN_LIST _a_KEYWORDS_MISSING_VALUES)
            set(_want_${_kind} TRUE)
        endif()
    endforeach()
    if(NOT _want_RUNTIME AND NOT _want_HEADERS AND NOT _want_LICENSE AND NOT _want_SDK)
        set(_want_RUNTIME TRUE)
        set(_want_LICENSE TRUE)
    endif()

    get_property(_root GLOBAL PROPERTY CONNECTIVE_PACKAGE_RUNTIME)
    foreach(_kind RUNTIME HEADERS LICENSE)
        if(_want_${_kind})
            set(_default "")
            if(_root)
                if(_kind STREQUAL "RUNTIME")
                    set(_default "${_root}/${name}/lib")
                elseif(_kind STREQUAL "HEADERS")
                    set(_default "${_root}/${name}/include")
                else()
                    set(_default "${_root}/${name}/licenses")
                endif()
            endif()
            _connective_bundle_destination(_dest_${_kind} "${_default}" ${_a_${_kind}})
            if(NOT _dest_${_kind})
                message(FATAL_ERROR "deps: connective_install_dep(${name} ${_kind}): give `${_kind} DESTINATION <dir>` or call connective_package() first")
            endif()
        endif()
    endforeach()

    set(_targets "")
    string(JSON _nt ERROR_VARIABLE _e LENGTH "${_entry}" targets)
    if(NOT _e AND _nt GREATER 0)
        math(EXPR _last "${_nt} - 1")
        foreach(_i RANGE ${_last})
            string(JSON _t GET "${_entry}" targets ${_i})
            list(APPEND _targets ${_t})
        endforeach()
    endif()

    if(_want_RUNTIME)
        set(_shipped FALSE)
        set(_runtime_targets "")
        set(_runtime_files "")
        foreach(_t IN LISTS _targets)
            get_target_property(_alias ${_t} ALIASED_TARGET)
            if(_alias)
                set(_t ${_alias})
            endif()
            get_target_property(_type ${_t} TYPE)
            if(NOT _type STREQUAL "SHARED_LIBRARY" AND NOT _type STREQUAL "MODULE_LIBRARY")
                message(STATUS "deps: ${name}: ${_t} is ${_type}, it has no shared library to bundle")
                continue()
            endif()
            get_target_property(_imported ${_t} IMPORTED)
            if(_imported)
                install(IMPORTED_RUNTIME_ARTIFACTS ${_t} RUNTIME DESTINATION "${_dest_RUNTIME}" LIBRARY DESTINATION "${_dest_RUNTIME}")
                foreach(_property IMPORTED_LOCATION IMPORTED_LOCATION_RELEASE IMPORTED_LOCATION_RELWITHDEBINFO
                                  IMPORTED_LOCATION_MINSIZEREL IMPORTED_LOCATION_NOCONFIG IMPORTED_LOCATION_DEBUG)
                    get_target_property(_location ${_t} ${_property})
                    if(_location)
                        get_filename_component(_file "${_location}" NAME)
                        list(APPEND _runtime_files "${_file}")
                        break()
                    endif()
                endforeach()
            else()
                install(TARGETS ${_t} RUNTIME DESTINATION "${_dest_RUNTIME}" LIBRARY DESTINATION "${_dest_RUNTIME}")
            endif()
            set(_shipped TRUE)
            list(APPEND _runtime_targets ${_t})
        endforeach()
        if(_shipped)
            set_property(GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_RUNTIME "${_dest_RUNTIME}")
            set_property(GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_RUNTIME_TARGETS "${_runtime_targets}")
            set_property(GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_RUNTIME_FILES "${_runtime_files}")
            _connective_json_get(_runtime "${_json}" dependencies ${name} runtime)
            if(_runtime)
                message(WARNING "deps: ${name}: its library is bundled and runtime = true: the wheel also depends on the Python "
                                "package, which brings its own copy (two copies in one process); keep runtime only if the Python import is needed")
            endif()
            set_property(GLOBAL APPEND PROPERTY CONNECTIVE_PACKAGE_DLL_DIRS "${_dest_RUNTIME}")
            message(STATUS "deps: ${name}: the shared library is installed to ${_dest_RUNTIME}")
        else()
            message(WARNING "deps: ${name}: RUNTIME was asked for, but none of its targets (${_targets}) is a shared library")
        endif()
    endif()

    if(_want_HEADERS)
        foreach(_t IN LISTS _targets)
            get_target_property(_includes ${_t} INTERFACE_INCLUDE_DIRECTORIES)
            if(NOT _includes)
                continue()
            endif()
            foreach(_inc IN LISTS _includes)
                if(_inc MATCHES "^\\$<BUILD_INTERFACE:([^>]*)>$")
                    set(_inc "${CMAKE_MATCH_1}")
                elseif(_inc MATCHES "\\$<")
                    continue()  # INSTALL_INTERFACE and the like: not a directory that exists now
                endif()
                if(IS_DIRECTORY "${_inc}")
                    install(DIRECTORY "${_inc}/" DESTINATION "${_dest_HEADERS}")
                    set_property(GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_HEADERS "${_dest_HEADERS}")
                endif()
            endforeach()
        endforeach()
    endif()

    if(_want_SDK)
        _connective_install_dep_sdk(${name} "${_uname}" "${_entry}" ${_a_SDK})
    endif()

    if(_want_LICENSE)
        _connective_bundle_licenses(_licenses ${name})
        if(_licenses)
            install(FILES ${_licenses} DESTINATION "${_dest_LICENSE}")
            set(_license_names "")
            foreach(_file IN LISTS _licenses)
                get_filename_component(_file "${_file}" NAME)
                list(APPEND _license_names "${_file}")
            endforeach()
            set_property(GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_LICENSE "${_dest_LICENSE}")
            set_property(GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_LICENSE_FILES "${_license_names}")
        else()
            message(WARNING "deps: ${name}: no license file was found to ship (redistributing a library means shipping its license)")
        endif()
    endif()
endfunction()

# _connective_json_string(<out> <text>): <text> as a JSON string.
function(_connective_json_string out text)
    string(REPLACE "\\" "\\\\" _t "${text}")
    string(REPLACE "\"" "\\\"" _t "${_t}")
    set(${out} "\"${_t}\"" PARENT_SCOPE)
endfunction()

# _connective_json_strings(<out> <item>...): a JSON array of strings.
function(_connective_json_strings out)
    set(_items "")
    foreach(_item IN LISTS ARGN)
        _connective_json_string(_j "${_item}")
        list(APPEND _items "${_j}")
    endforeach()
    string(JOIN ", " _joined ${_items})
    set(${out} "[${_joined}]" PARENT_SCOPE)
endfunction()

# One dependency's entry of bundle.json: what the build resolved and what of it was installed into the wheel.
function(_connective_bundle_entry out name)
    _connective_deps_uname(_uname "${name}")
    get_property(_json GLOBAL PROPERTY CONNECTIVE_DEPS_JSON)
    get_property(_version GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_VERSION)
    get_property(_provider GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_PROVIDER)
    _connective_json_get(_runtime "${_json}" dependencies ${name} runtime)
    _connective_json_string(_v "${_version}")
    _connective_json_string(_p "${_provider}")
    if(_runtime)
        set(_r true)
    else()
        set(_r false)
    endif()
    set(_installed "")
    foreach(_kind RUNTIME HEADERS LICENSE)
        get_property(_set GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_${_kind} SET)
        if(NOT _set)
            continue()
        endif()
        get_property(_dest GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_${_kind})
        _connective_json_string(_d "${_dest}")
        string(TOLOWER "${_kind}" _key)
        set(_part "\"${_key}\": {\"destination\": ${_d}")
        if(_kind STREQUAL "RUNTIME")
            get_property(_targets GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_RUNTIME_TARGETS)
            get_property(_files GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_RUNTIME_FILES)
            _connective_json_strings(_ts ${_targets})
            _connective_json_strings(_fs ${_files})
            string(APPEND _part ", \"targets\": ${_ts}, \"files\": ${_fs}")
        elseif(_kind STREQUAL "LICENSE")
            get_property(_files GLOBAL PROPERTY CONNECTIVE_BUNDLE_${_uname}_LICENSE_FILES)
            _connective_json_strings(_fs ${_files})
            string(APPEND _part ", \"files\": ${_fs}")
        endif()
        string(APPEND _part "}")
        list(APPEND _installed "${_part}")
    endforeach()
    string(JOIN ", " _installed_joined ${_installed})
    set(${out} "{\"version\": ${_v}, \"provider\": ${_p}, \"runtime\": ${_r}, \"installed\": {${_installed_joined}}}" PARENT_SCOPE)
endfunction()

# _connective_runtime_dll_dir(<out> <name>): the directory with the shared library of the Python package of dependency <name>,
# relative to that package (`sdk/lib` for libstb), or empty. The package is the directory named like the top module of the
# dependency's `python.module` above the library.
function(_connective_runtime_dll_dir out name)
    set(${out} "" PARENT_SCOPE)
    get_property(_json GLOBAL PROPERTY CONNECTIVE_DEPS_JSON)
    _connective_json_get(_module "${_json}" dependencies ${name} python module)
    if(NOT _module)
        return()
    endif()
    string(REGEX REPLACE "\\..*$" "" _top "${_module}")
    string(JSON _entry GET "${_json}" dependencies ${name})
    string(JSON _nt ERROR_VARIABLE _e LENGTH "${_entry}" targets)
    if(_e OR _nt EQUAL 0)
        return()
    endif()
    math(EXPR _last "${_nt} - 1")
    foreach(_i RANGE ${_last})
        string(JSON _t GET "${_entry}" targets ${_i})
        if(NOT TARGET ${_t})
            continue()
        endif()
        get_target_property(_alias ${_t} ALIASED_TARGET)
        if(_alias)
            set(_t ${_alias})
        endif()
        get_target_property(_type ${_t} TYPE)
        get_target_property(_imported ${_t} IMPORTED)
        if(NOT _imported OR NOT _type STREQUAL "SHARED_LIBRARY")
            continue()
        endif()
        foreach(_property IMPORTED_LOCATION IMPORTED_LOCATION_RELEASE IMPORTED_LOCATION_RELWITHDEBINFO
                          IMPORTED_LOCATION_MINSIZEREL IMPORTED_LOCATION_NOCONFIG IMPORTED_LOCATION_DEBUG)
            get_target_property(_location ${_t} ${_property})
            if(_location)
                break()
            endif()
        endforeach()
        if(NOT _location)
            continue()
        endif()
        get_filename_component(_dir "${_location}" DIRECTORY)
        set(_root "${_dir}")
        foreach(_level RANGE 8)
            get_filename_component(_leaf "${_root}" NAME)
            if(_leaf STREQUAL _top)
                cmake_path(RELATIVE_PATH _dir BASE_DIRECTORY "${_root}" OUTPUT_VARIABLE _relative)
                if(NOT _relative)
                    set(_relative ".")
                endif()
                set(${out} "${_relative}" PARENT_SCOPE)
                return()
            endif()
            get_filename_component(_root "${_root}" DIRECTORY)
        endforeach()
    endforeach()
endfunction()

# The name of the shared library of an imported target (liburlparser.so.2, httpp.dll, libhttpp.0.dylib), or empty.
function(_connective_library_name out target)
    set(${out} "" PARENT_SCOPE)
    if(NOT TARGET ${target})
        return()
    endif()
    get_target_property(_type ${target} TYPE)
    get_target_property(_imported ${target} IMPORTED)
    if(NOT _type STREQUAL "SHARED_LIBRARY" OR NOT _imported)
        return()
    endif()
    get_target_property(_configs ${target} IMPORTED_CONFIGURATIONS)
    set(_suffixes "")
    foreach(_c IN LISTS _configs)
        if(_c)
            list(APPEND _suffixes "_${_c}")
        endif()
    endforeach()
    foreach(_suffix IN LISTS _suffixes ITEMS "")
        get_target_property(_soname ${target} IMPORTED_SONAME${_suffix})
        get_target_property(_location ${target} IMPORTED_LOCATION${_suffix})
        if(_soname)
            get_filename_component(_name "${_soname}" NAME)
        elseif(_location)
            get_filename_component(_name "${_location}" NAME)
        else()
            continue()
        endif()
        set(${out} "${_name}" PARENT_SCOPE)
        return()
    endforeach()
endfunction()

# The end of the top-level CMakeLists: write connective_runtime/__init__.py and bundle.json, set the rpath of the module targets.
function(_connective_package_finalize)
    get_property(_json GLOBAL PROPERTY CONNECTIVE_DEPS_JSON)
    get_property(_package GLOBAL PROPERTY CONNECTIVE_PACKAGE_DIR)
    get_property(_root GLOBAL PROPERTY CONNECTIVE_PACKAGE_RUNTIME)
    get_property(_targets GLOBAL PROPERTY CONNECTIVE_PACKAGE_TARGETS)
    get_property(_dll_dirs GLOBAL PROPERTY CONNECTIVE_PACKAGE_DLL_DIRS)

    # Directories as the module finds them: relative to connective_runtime/ (Windows) and to the package (rpath).
    set(_dll_py "")
    set(_rpaths "")
    foreach(_d IN LISTS _dll_dirs)
        cmake_path(SET _abs NORMALIZE "${_d}")
        cmake_path(RELATIVE_PATH _abs BASE_DIRECTORY "${_root}" OUTPUT_VARIABLE _from_runtime)
        cmake_path(RELATIVE_PATH _abs BASE_DIRECTORY "${_package}" OUTPUT_VARIABLE _from_package)
        string(APPEND _dll_py "    \"${_from_runtime}\",\n")
        list(APPEND _rpaths "${_from_package}")
    endforeach()

    set(_deps_py "")
    set(_runtime_py "")
    connective_deps_names(_names)
    foreach(_n IN LISTS _names)
        _connective_deps_uname(_uname "${_n}")
        get_property(_resolved GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_RESOLVED)
        if(NOT _resolved)
            continue()
        endif()
        get_property(_version GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_VERSION)
        _connective_json_get(_runtime "${_json}" dependencies ${_n} runtime)
        string(APPEND _deps_py "    \"${_n}\": \"${_version}\",\n")
        if(_runtime)
            _connective_runtime_dll_dir(_relative ${_n})
            if(_relative)
                _connective_json_get(_module "${_json}" dependencies ${_n} python module)
                string(REGEX REPLACE "\\..*$" "" _top "${_module}")
                string(APPEND _runtime_py "    \"${_top}\": \"${_relative}\",\n")
            endif()
        endif()
    endforeach()

    if(DEFINED SKBUILD_PROJECT_VERSION)
        set(_project_version "${SKBUILD_PROJECT_VERSION}")
    else()
        set(_project_version "${PROJECT_VERSION}")
    endif()

    set(_module "${CMAKE_BINARY_DIR}/connective-deps/package/__init__.py")
    file(WRITE "${_module}" [=[
"""Made by connective (connective_package in CMake). Import it first thing in the package: `from . import connective_runtime`.

It makes the shared libraries findable on Windows, which has no rpath: the bundled ones, and the ones of the Python
packages the wheel depends on at run time, found on sys.path without importing the package. Elsewhere it does nothing,
the rpath of the module does that. Do not edit: it is written again by every build.
"""

import os as _os

]=])
    file(APPEND "${_module}" "__version__ = \"${_project_version}\"\n\n")
    file(APPEND "${_module}" "# What the build resolved: dependency -> version.\nDEPS = {\n${_deps_py}}\n\n")
    file(APPEND "${_module}" "# Directories with bundled shared libraries, relative to this file.\nDLL_DIRS = (\n${_dll_py})\n\n")
    file(APPEND "${_module}" "# Python packages the wheel needs at run time -> where their shared libraries are, relative to the package.\nRUNTIME_DLL_DIRS = {\n${_runtime_py}}\n\n")
    file(APPEND "${_module}" [=[
_dll_handles = []
if hasattr(_os, "add_dll_directory"):  # Windows only: the function is asked for, not the platform
    from importlib.machinery import PathFinder as _PathFinder

    _here = _os.path.dirname(_os.path.abspath(__file__))
    for _relative in DLL_DIRS:
        _directory = _os.path.normpath(_os.path.join(_here, *_relative.split("/")))
        if _os.path.isdir(_directory):
            _dll_handles.append(_os.add_dll_directory(_directory))  # a handle that is dropped removes the directory
    for _package, _relative in RUNTIME_DLL_DIRS.items():
        # Looked up on sys.path, not imported: the package is not needed, only its library, and sys.modules cannot hide it.
        # Not installed (a build tree finds the library through its runpath) registers nothing.
        _spec = _PathFinder.find_spec(_package)
        for _root in (_spec.submodule_search_locations or ()) if _spec else ():
            _directory = _os.path.normpath(_os.path.join(_root, *_relative.split("/")))
            if _os.path.isdir(_directory):
                _dll_handles.append(_os.add_dll_directory(_directory))
                break
]=])
    install(FILES "${_module}" DESTINATION "${_root}")

    # bundle.json: `connective bundle` reads it from the wheel or from the installed package.
    set(_entries "")
    foreach(_n IN LISTS _names)
        _connective_deps_uname(_uname "${_n}")
        get_property(_resolved GLOBAL PROPERTY CONNECTIVE_DEP_${_uname}_RESOLVED)
        if(_resolved)
            _connective_bundle_entry(_entry "${_n}")
            _connective_json_string(_key "${_n}")
            list(APPEND _entries "    ${_key}: ${_entry}")
        endif()
    endforeach()
    string(JOIN ",\n" _entries_joined ${_entries})
    get_property(_py GLOBAL PROPERTY CONNECTIVE_DEPS_PYTHON_EXE)
    set(_connective_version "")
    if(_py)
        execute_process(COMMAND "${_py}" -m connective --version OUTPUT_VARIABLE _out ERROR_QUIET RESULT_VARIABLE _rc)
        if(_rc EQUAL 0 AND _out MATCHES "([0-9][^ \n]*)")
            set(_connective_version "${CMAKE_MATCH_1}")
        endif()
    endif()
    # The file names of the run-time libraries as the linker recorded them: `connective repair` leaves them out of the wheel.
    set(_libraries "")
    foreach(_n IN LISTS _names)
        _connective_json_get(_runtime "${_json}" dependencies ${_n} runtime)
        if(NOT _runtime)
            continue()
        endif()
        _connective_json_get(_targets_json "${_json}" dependencies ${_n} targets)
        string(JSON _count ERROR_VARIABLE _err LENGTH "${_targets_json}")
        if(_err OR _count EQUAL 0)
            continue()
        endif()
        math(EXPR _count "${_count} - 1")
        foreach(_i RANGE ${_count})
            string(JSON _t GET "${_targets_json}" ${_i})
            _connective_library_name(_file "${_t}")
            if(_file)
                _connective_json_string(_file_json "${_file}")
                list(APPEND _libraries "${_file_json}")
            endif()
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES _libraries)
    string(JOIN ", " _libraries_json ${_libraries})
    get_filename_component(_package_name "${_package}" NAME)
    _connective_json_string(_pk "${_package_name}")
    _connective_json_string(_pv "${_project_version}")
    _connective_json_string(_bv "${_connective_version}")
    set(_report "${CMAKE_BINARY_DIR}/connective-deps/package/bundle.json")
    file(WRITE "${_report}" "{\n  \"schema\": 1,\n  \"package\": ${_pk},\n  \"version\": ${_pv},\n  \"connective\": ${_bv},\n"
                            "  \"runtime_libraries\": [${_libraries_json}],\n"
                            "  \"dependencies\": {\n${_entries_joined}\n  }\n}\n")
    install(FILES "${_report}" DESTINATION "${_root}")

    if(UNIX)
        if(APPLE)
            set(_origin "@loader_path")
        else()
            set(_origin "$ORIGIN")
        endif()
        foreach(_t IN LISTS _targets)
            foreach(_r IN LISTS _rpaths)
                set_property(TARGET ${_t} APPEND PROPERTY INSTALL_RPATH "${_origin}/${_r}")
            endforeach()
        endforeach()
    endif()
endfunction()

# ---- Python requirements of a development build ----------------------------------------------------------------------
#
#   connective_python_setup([ROOT <dir>] [PYTHON <exe>] [EXTRAS <name>...] [GROUPS <name>...] [POST_INSTALL <module> [arg...]])
#       [build-system].requires, [project].dependencies and the wheels of [tool.connective.deps] in <dir>/pyproject.toml,
#       plus the named extras and dependency groups.
#       POST_INSTALL runs `python -m <module> ...`, only after something was installed.
#   connective_python_requires(<requirement>... [PYTHON <exe>])
#       just these (a requirement with a ";" marker belongs in pyproject.toml).
#
# connective does not have to be installed: it is a requirement like the others. Only what is missing is installed, with
# uv when found, else pip. Nothing happens under `pip install` (SKBUILD), where the build backend provides them, and with
# CONNECTIVE_DEPS_OFFLINE the missing ones are only reported.

set(_CONNECTIVE_SETUP_SCRIPT [==[
import argparse, re, shutil, subprocess, sys
from importlib import metadata

parser = argparse.ArgumentParser()
parser.add_argument("--root")
parser.add_argument("--offline", action="store_true")
for flag in ("--extra", "--group", "--require"):
    parser.add_argument(flag, action="append", default=[])
args = parser.parse_args()

def fail(text):
    sys.exit("connective setup: " + text)

def load(*names):
    for name in names:
        try:
            return __import__(name, fromlist=["_"])
        except ImportError:
            pass
    return None

def key(name):
    return re.sub(r"[-_.]+", "-", name).lower()

def from_project():
    toml = load("tomllib", "tomli", "pip._vendor.tomli")
    if toml is None:
        fail("reading pyproject.toml needs Python 3.11+, tomli or pip")
    # loads(), not load(): the tomli of an old pip reads text files, tomllib binary ones
    with open(args.root + "/pyproject.toml", encoding="utf-8") as stream:
        data = toml.loads(stream.read())
    project = data.get("project", {})
    extras = {key(k): v for k, v in project.get("optional-dependencies", {}).items()}
    groups = {key(k): v for k, v in data.get("dependency-groups", {}).items()}
    out, seen = [], set()
    # [tool.connective.deps]: an entry is a dependency; a table of tables is a group, installed with the extra of its name
    plain, grouped = {}, {}
    for name, entry in data.get("tool", {}).get("connective", {}).get("deps", {}).items():
        if entry and all(isinstance(v, dict) for k, v in entry.items() if k not in ("python", "fetch", "system")) \
                and not any(k in entry for k in ("python", "fetch", "system", "version-spec")):
            grouped[key(name)] = entry
        else:
            plain[name] = entry

    def add_native(entries):
        for entry in entries.values():
            package = entry.get("python", {}).get("package")
            if package and (entry.get("runtime", True) or entry.get("buildtime", True)):
                out.append(package + entry.get("version-spec", ""))

    def add(item):
        # an extra that names the project itself ("name[other]") stands for those extras
        match = re.match(r"\s*([A-Za-z0-9._-]+)\s*\[([^\]]*)\]", item)
        if match and key(match.group(1)) == key(project.get("name", "")):
            for name in match.group(2).split(","):
                add_extra(name.strip())
        else:
            out.append(item)

    def add_extra(name):
        if key(name) not in extras and key(name) not in grouped:
            fail("unknown extra '%s' (known: %s)" % (name, ", ".join(sorted({*extras, *grouped})) or "none"))
        if ("extra", key(name)) not in seen:
            seen.add(("extra", key(name)))
            for item in extras.get(key(name), []):
                add(item)
            add_native(grouped.get(key(name), {}))

    def add_group(name):
        if key(name) not in groups:
            fail("unknown dependency group '%s' (known: %s)" % (name, ", ".join(groups) or "none"))
        if ("group", key(name)) not in seen:
            seen.add(("group", key(name)))
            for item in groups[key(name)]:
                if isinstance(item, str):
                    add(item)
                else:
                    add_group(item["include-group"])

    # what a build and its tests import: the build requirements, what the package needs to run, the native wheels
    for item in data.get("build-system", {}).get("requires", []) + project.get("dependencies", []):
        add(item)
    add_native(plain)
    for name in args.extra:
        add_extra(name)
    for name in args.group:
        add_group(name)
    return out

packaging = load("packaging.requirements", "pip._vendor.packaging.requirements")

def satisfied(req, extra=""):
    if req.marker and not req.marker.evaluate({"extra": extra}):
        return True
    try:
        dist = metadata.distribution(req.name)
    except metadata.PackageNotFoundError:
        return False
    if req.url or not req.specifier.contains(dist.version, prereleases=True):
        return False
    for name in req.extras:
        for line in dist.requires or []:
            child = packaging.Requirement(line)
            if child.marker and child.marker.evaluate({"extra": name}) and not satisfied(child, name):
                return False
    return True

reqs = list(dict.fromkeys((from_project() if args.root else []) + args.require))
# without `packaging` or pip nothing can be checked: the installer gets the whole list and decides
missing = reqs if packaging is None else [r for r in reqs if not satisfied(packaging.Requirement(r))]
if not missing:
    sys.exit(0)
if args.offline:
    print("offline, not installed: " + " ".join(missing))
    sys.exit(0)
uv = shutil.which("uv")
if uv:
    command = [uv, "pip", "install", "--python", sys.executable]
else:
    command = [sys.executable, "-m", "pip", "install", "--disable-pip-version-check"]
print("installing: " + " ".join(missing), flush=True)
if subprocess.run(command + missing).returncode:
    fail("could not install: " + " ".join(missing))
print("connective setup: installed")
]==])

function(_connective_setup_run python installed)
    set(${installed} FALSE PARENT_SCOPE)
    set(_offline)
    if(CONNECTIVE_DEPS_OFFLINE)
        set(_offline --offline)
    endif()
    execute_process(COMMAND "${python}" -c "${_CONNECTIVE_SETUP_SCRIPT}" ${_offline} ${ARGN}
        RESULT_VARIABLE _result OUTPUT_VARIABLE _output ERROR_VARIABLE _output OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT _result EQUAL 0)
        if(NOT _output MATCHES "could not install:")
            message(FATAL_ERROR "the Python requirements could not be checked for ${python}\n${_output}")
        endif()
        message(FATAL_ERROR "the Python requirements could not be installed into ${python}\n${_output}\n"
            "An interpreter that the system manages refuses this (PEP 668). Use a virtual environment:\n"
            "  python3 -m venv .venv && . .venv/bin/activate\n"
            "then configure again in a new build directory (or pass -DPython3_EXECUTABLE=<.venv>/bin/python).")
    endif()
    if(_output STREQUAL "")
        return()
    endif()
    if(CONNECTIVE_DEPS_OFFLINE)
        message(WARNING "connective: ${_output}")
        return()
    endif()
    message(STATUS "connective: ${_output}")
    if(_output MATCHES "connective setup: installed")
        set(${installed} TRUE PARENT_SCOPE)
    endif()
endfunction()

macro(_connective_setup_python out given)
    if(NOT "${given}" STREQUAL "")
        set(${out} "${given}")
    elseif(Python_EXECUTABLE)
        set(${out} "${Python_EXECUTABLE}")
    else()
        if(NOT Python3_EXECUTABLE)
            find_package(Python3 REQUIRED COMPONENTS Interpreter)
        endif()
        set(${out} "${Python3_EXECUTABLE}")
    endif()
endmacro()

function(connective_python_setup)
    cmake_parse_arguments(_a "" "ROOT;PYTHON" "EXTRAS;GROUPS;POST_INSTALL" ${ARGN})
    if(_a_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "connective_python_setup: unknown argument(s): ${_a_UNPARSED_ARGUMENTS}")
    endif()
    if(SKBUILD)
        return()
    endif()
    if(NOT _a_ROOT)
        set(_a_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    _connective_setup_python(_python "${_a_PYTHON}")
    set(_args --root "${_a_ROOT}")
    foreach(_name IN LISTS _a_EXTRAS)
        list(APPEND _args --extra "${_name}")
    endforeach()
    foreach(_name IN LISTS _a_GROUPS)
        list(APPEND _args --group "${_name}")
    endforeach()
    _connective_setup_run("${_python}" _installed ${_args})
    if(_installed AND _a_POST_INSTALL)
        execute_process(COMMAND "${_python}" -m ${_a_POST_INSTALL} RESULT_VARIABLE _result)
        if(NOT _result EQUAL 0)
            string(REPLACE ";" " " _command "${_a_POST_INSTALL}")
            message(FATAL_ERROR "connective: POST_INSTALL failed; run it by hand: ${_python} -m ${_command}")
        endif()
    endif()
endfunction()

function(connective_python_requires)
    cmake_parse_arguments(_a "" "PYTHON" "" ${ARGN})
    if(SKBUILD OR NOT _a_UNPARSED_ARGUMENTS)
        return()
    endif()
    _connective_setup_python(_python "${_a_PYTHON}")
    set(_args)
    foreach(_requirement IN LISTS _a_UNPARSED_ARGUMENTS)
        list(APPEND _args --require "${_requirement}")
    endforeach()
    _connective_setup_run("${_python}" _installed ${_args})
endfunction()
