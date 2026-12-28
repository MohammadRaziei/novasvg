find_package(Python COMPONENTS Interpreter REQUIRED)
# nanobind's STABLE_ABI (used below for Python >= 3.12) needs the SABIModule
# component; without it nanobind silently builds a regular, non-abi3 extension.
if(DEFINED SKBUILD AND Python_VERSION VERSION_GREATER_EQUAL "3.12")
    find_package(Python COMPONENTS Interpreter Development.Module Development.SABIModule REQUIRED)
else()
    find_package(Python COMPONENTS Interpreter Development.Module REQUIRED)
endif()

if(DEFINED SKBUILD)

    # Find Python and nanobind
    find_package(nanobind CONFIG REQUIRED)

    # Define the source file for the binding
    set(BINDING_SOURCE_FILE ${CMAKE_CURRENT_SOURCE_DIR}/binding.cpp)

    # Create the Python extension module
    # Note: The module name here ('novasvg_py') should match the NB_MODULE name in binding.cpp
    # Python >=3.12 gets one abi3 wheel via nanobind's STABLE_ABI (Limited API);
    # below that, STABLE_ABI isn't available so each version still builds its own wheel.
    if(Python_VERSION VERSION_GREATER_EQUAL "3.12")
        set(NOVA_NANOBIND_ABI_OPTION STABLE_ABI)
    else()
        set(NOVA_NANOBIND_ABI_OPTION "")
    endif()

    # No NB_DOMAIN of its own: nanobind modules of one process share their type registry, which is what makes
    # novasvg.Image and novasvg.Matrix the very classes of libstb (libstb.Image, libstb.Matrix: nova::image is stb::image).
    # The binding must therefore not register a class for a libstb type (a second "Matrix" aborts the import).
    nanobind_add_module(novasvg_py
        ${NOVA_NANOBIND_ABI_OPTION}
        ${BINDING_SOURCE_FILE}
    )

    # Link against the novasvg library
    target_link_libraries(novasvg_py PRIVATE novasvg::novasvg)
    # The binding reaches into the private SVG layer (foreignObject text measurement).
    target_include_directories(novasvg_py PRIVATE "${PROJECT_SOURCE_DIR}/src/sources")

    # libstb is a shared library and the wheel puts it in site-packages/libstb/sdk/lib (next to the `novasvg`
    # package; libstb installs its SDK as a regular prefix, libstb/sdk/{include,lib}). Without this runpath `import novasvg` only works if something imported `libstb` first.
    if(APPLE)
        set_target_properties(novasvg_py PROPERTIES INSTALL_RPATH "@loader_path/../libstb/sdk/lib")
    elseif(UNIX)
        set_target_properties(novasvg_py PROPERTIES INSTALL_RPATH "$ORIGIN/../libstb/sdk/lib")
    endif()

    # Windows has no rpath: the extension finds stb.dll only next to itself, or in a directory registered with
    # os.add_dll_directory (what the installed package does, see novasvg/__init__.py). The stub generator below imports
    # the module straight from the build directory, so stb.dll is copied there first (this command comes before it).
    if(WIN32)
        add_custom_command(TARGET novasvg_py POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:libstb::libstb> $<TARGET_FILE_DIR:novasvg_py>
            COMMENT "Copying stb.dll next to novasvg_py..."
        )
    endif()

    # Generate Python stubs
    # Run stubgen from the directory that actually contains the built module.
    # On multi-config generators (Visual Studio, Xcode) the .pyd/.so lands in a
    # per-config subdirectory (e.g. Debug/), so CMAKE_CURRENT_BINARY_DIR is the
    # wrong import path and stubgen fails with ModuleNotFoundError.
    add_custom_command(TARGET novasvg_py POST_BUILD
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gen_stubs.py
                novasvg_py
                $<TARGET_FILE_DIR:novasvg_py>
                $<TARGET_FILE_DIR:novasvg_py>/novasvg_py.pyi
        WORKING_DIRECTORY $<TARGET_FILE_DIR:novasvg_py>
        COMMENT "Generating Python stubs (.pyi) for novasvg_py..."
    )
    
    # Install rules for the Python package
    # This installs the compiled module (.so or .pyd) and the python source files

    # 1. Install the compiled extension module into the 'novasvg' package directory
    install(TARGETS novasvg_py
        LIBRARY DESTINATION novasvg
    )

    install(FILES $<TARGET_FILE_DIR:novasvg_py>/novasvg_py.pyi
        DESTINATION novasvg
        OPTIONAL
    )

    # connective_runtime/__init__.py and bundle.json (the package imports the first, `connective bundle` reads the second). libstb is not
    # bundled (the wheel depends on the libstb wheel): the module imports libstb, which registers its DLL directory on Windows,
    # where a wheel has no rpath. No connective_install_dep(libstb ...) on purpose: that would put a second stb.dll into this wheel.
    connective_package(novasvg)

    # 2. Install the Python source files (.py) into the package directory
    # We use DIRECTORY to copy the contents of the 'novasvg' folder
    install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/novasvg/
        DESTINATION novasvg
        FILES_MATCHING PATTERN "*.py"
    )

    # Installation
    # The CLI sits in novasvg/sdk/bin (the shape of an SDK prefix, like httpp and libstb), so the libstb wheel is three levels up,
    # in site-packages (the plain-install runpath, ../lib, does not exist here).
    if(APPLE)
        set_target_properties(novasvg_cli PROPERTIES INSTALL_RPATH "@loader_path/../../../libstb/sdk/lib")
    elseif(UNIX)
        set_target_properties(novasvg_cli PROPERTIES INSTALL_RPATH "$ORIGIN/../../../libstb/sdk/lib")
    endif()
    # SKBUILD=2 is the install tree of the CMake-driven build (cmake --build, ctest), not a wheel: there is no libstb wheel next
    # to the package, so the module and the CLI also look in the directory of the libstb they were linked against.
    if(SKBUILD EQUAL 2 AND UNIX)
        foreach(_t novasvg_py novasvg_cli)
            get_target_property(_rp ${_t} INSTALL_RPATH)
            set_target_properties(${_t} PROPERTIES INSTALL_RPATH "${_rp};$<TARGET_FILE_DIR:libstb::libstb>")
        endforeach()
    endif()
    install(TARGETS novasvg_cli
        RUNTIME DESTINATION novasvg/sdk/bin
    )
    # The `novasvg` command: a module next to the package, not in it, so starting it does not import the package (and libstb).
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/novasvg_cli.py
        DESTINATION .
    )

    return()
endif()


# Include the ExternalProject module
include(ExternalProject)

# --- Check for nanobind dependency ---
# We need to find the nanobind cmake directory using the python module.
execute_process(
    COMMAND ${Python_EXECUTABLE} -c "import nanobind; print(nanobind.cmake_dir())"
    OUTPUT_VARIABLE NANOBIND_CMAKE_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
    RESULT_VARIABLE NANOBIND_CHECK_RESULT
)

if(NOT NANOBIND_CHECK_RESULT EQUAL 0)
    message(WARNING "nanobind python module is not installed or not found.")
    message(WARNING "Please install it using: pip install nanobind")
    # We set a dummy variable to prevent further errors if find_package is called conditionally later,
    # but ideally we should stop configuration if it's strictly required.
    # For now, we let it fail naturally in ExternalProject if not found, or handle it there.
endif()

# Setup the external project
# We use the current source directory but build it in a separate binary directory
# to avoid conflicts with the main build.

# Configuration used for the nested python build. Prefer the single-config
# CMAKE_BUILD_TYPE the user asked for; fall back to Release so multi-config
# generators don't silently produce a Debug .pyd against a release Python.
if(CMAKE_BUILD_TYPE)
    set(NOVA_PYTHON_CONFIG ${CMAKE_BUILD_TYPE})
else()
    set(NOVA_PYTHON_CONFIG Release)
endif()

set(NOVA_PYTHON_INSTALL_DIR ${CMAKE_BINARY_DIR}/python/install)

# The nested build resolves libstb on its own; every setting that decides where it comes from has to reach it too,
# or the module is built against another libstb than the rest.
set(NOVA_PYTHON_FORWARDED_ARGS "")
foreach(_v FETCHCONTENT_SOURCE_DIR_LIBSTB CONNECTIVE_DEPS_PROVIDER CONNECTIVE_DEPS_PROVIDER_LIBSTB CONNECTIVE_DEPS_PREFER_PROVIDER
           CONNECTIVE_DEPS_PYTHON CONNECTIVE_DEPS_OFFLINE CONNECTIVE_DEPS_PIN)
    if(DEFINED ${_v})
        list(APPEND NOVA_PYTHON_FORWARDED_ARGS "-D${_v}=${${_v}}")
    endif()
endforeach()

ExternalProject_Add(novasvg_build_python
    SOURCE_DIR ${CMAKE_SOURCE_DIR}
    BINARY_DIR ${CMAKE_BINARY_DIR}/python/build
    INSTALL_DIR ${NOVA_PYTHON_INSTALL_DIR}
    
    # Pass configuration arguments to CMake
    CMAKE_ARGS  
        --no-warn-unused-cli
        -DNOVA_BUILD_PYTHON="ON"
        -DSKBUILD=2
        -DCMAKE_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/python/install
        -Dnanobind_DIR=${NANOBIND_CMAKE_DIR}
        -DCMAKE_BUILD_TYPE=${NOVA_PYTHON_CONFIG}
        -DPython_EXECUTABLE=${Python_EXECUTABLE}
        ${NOVA_PYTHON_FORWARDED_ARGS}

    # Multi-config generators (Visual Studio, Xcode) ignore CMAKE_BUILD_TYPE:
    # tell the nested build/install which configuration to use explicitly.
    BUILD_COMMAND ${CMAKE_COMMAND} --build . --config ${NOVA_PYTHON_CONFIG} --parallel 8
    
    # Ensure the build step runs the install command
    INSTALL_COMMAND ${CMAKE_COMMAND} --build . --target install --config ${NOVA_PYTHON_CONFIG} --parallel 8
    
    # Build this target always, useful for testing workflows
    BUILD_ALWAYS 1
)
add_dependencies(novasvg_build_python novasvg)