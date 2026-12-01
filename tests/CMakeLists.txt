set(NOVA_TEST_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR})

set(NOVA_TEST_BINARY_DIR ${CMAKE_BINARY_DIR}/tests)
set(NOVA_COVERAGE_BINARY_DIR ${CMAKE_BINARY_DIR}/coverage)

set(NOVA_COVERAGE_TOTAL_BINARY_DIR ${NOVA_COVERAGE_BINARY_DIR}/total CACHE PATH "Total coverage output directory")
set(NOVA_COVERAGE_CPP_BINARY_DIR ${NOVA_COVERAGE_BINARY_DIR}/cpp CACHE PATH "C++ coverage output directory")
set(NOVA_COVERAGE_PYTHON_BINARY_DIR ${NOVA_COVERAGE_BINARY_DIR}/python CACHE PATH "Python coverage output directory")

file(REMOVE_RECURSE ${NOVA_COVERAGE_BINARY_DIR})
file(MAKE_DIRECTORY ${NOVA_COVERAGE_BINARY_DIR})

add_custom_target(novasvg_test
    COMMAND ${CMAKE_COMMAND} -E echo "-- Running All tests..."
)

add_custom_target(novasvg_coverage
    COMMAND ${CMAKE_COMMAND} -E echo "-- Running coverage for all languages ..."
)


find_package(Python3 COMPONENTS Interpreter REQUIRED)
find_program(LCOV_EXECUTABLE lcov)
find_program(GENHTML_EXECUTABLE genhtml)

# lcov/genhtml 2.x are stricter than 1.x, and only 2.x knows these --ignore-errors classes (1.x refuses an unknown
# argument), so pass them only there:
#  - genhtml rejects the merged C++ + Python tracefile with "unexpected category UNK for line ...";
#  - lcov --capture stops on a "negative hit count" gcov derives from counters that lost updates (see the coverage
#    flags of test_novasvg_cpp). -fprofile-update=atomic removes the cause, this keeps one odd count from failing CI.
set(GENHTML_MERGED_ARGS "")
set(LCOV_CAPTURE_ARGS "")
if(GENHTML_EXECUTABLE)
    execute_process(COMMAND ${GENHTML_EXECUTABLE} --version
                    OUTPUT_VARIABLE _genhtml_version ERROR_VARIABLE _genhtml_version OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(_genhtml_version MATCHES "version ([0-9]+)" AND CMAKE_MATCH_1 GREATER_EQUAL 2)
        set(GENHTML_MERGED_ARGS --ignore-errors category)
        set(LCOV_CAPTURE_ARGS --ignore-errors negative)
    endif()
endif()

add_subdirectory(${NOVA_TEST_SOURCE_DIR}/cpp)
add_subdirectory(${NOVA_TEST_SOURCE_DIR}/python)

if(TARGET novasvg_coverage_cpp AND TARGET novasvg_coverage_python)
    if(LCOV_EXECUTABLE AND GENHTML_EXECUTABLE)

        # Build the list of --add-tracefile arguments dynamically so more
        # languages can be added later by appending to these lists.
        # coverage.py writes `FNDA:0,<fn>` for a function that is defined but never called, and also counts its first line
        # (the `def`, executed at import) as hit. lcov >= 2.x refuses such a tracefile as "inconsistent"; the merge fixes
        # the record, so only that class of error is ignored (nothing else in the files is).
        set(LCOV_MERGE_ARGS
            --add-tracefile ${NOVA_COVERAGE_CPP_BINARY_DIR}/coverage.lcov
            --add-tracefile ${NOVA_COVERAGE_PYTHON_BINARY_DIR}/coverage.lcov
            --ignore-errors inconsistent
        )
        set(LCOV_MERGE_DEPS novasvg_coverage_cpp novasvg_coverage_python)
        set(LCOV_MERGE_ECHO "-- Merging C++ and Python coverage...")

        add_custom_target(novasvg_coverage_total
            # Clean previous coverage data
            COMMAND ${CMAKE_COMMAND} -E remove_directory ${NOVA_COVERAGE_TOTAL_BINARY_DIR}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${NOVA_COVERAGE_TOTAL_BINARY_DIR}/html
            # Merge all coverage info files
            COMMAND ${CMAKE_COMMAND} -E echo ${LCOV_MERGE_ECHO}
            COMMAND ${LCOV_EXECUTABLE}
                    ${LCOV_MERGE_ARGS}
                    --output-file ${NOVA_COVERAGE_TOTAL_BINARY_DIR}/coverage.lcov
            COMMAND ${CMAKE_COMMAND} -E echo "-- Total coverage info created at: ${NOVA_COVERAGE_TOTAL_BINARY_DIR}/coverage.lcov"

            # Generate HTML report
            COMMAND ${CMAKE_COMMAND}
                -DCOV_FILE=${NOVA_COVERAGE_TOTAL_BINARY_DIR}/coverage.lcov
                -DPREFIX_PATH=${PROJECT_SOURCE_DIR}/
                -P ${PROJECT_SOURCE_DIR}/cmake/FixLCovPaths.cmake
            COMMAND ${CMAKE_COMMAND} -E echo "-- Generating HTML report..."
            COMMAND ${GENHTML_EXECUTABLE} --quiet
                    ${GENHTML_MERGED_ARGS}
                    ${NOVA_COVERAGE_TOTAL_BINARY_DIR}/coverage.lcov
                    --output-directory ${NOVA_COVERAGE_TOTAL_BINARY_DIR}/html
                    --prefix ${PROJECT_SOURCE_DIR}
                    --title "NovaSVG Total Coverage"
                    --css-file ${NOVA_TEST_SOURCE_DIR}/genhtml.css
                    --dark-mode
            COMMAND ${CMAKE_COMMAND}
                -DCOV_FILE=${NOVA_COVERAGE_TOTAL_BINARY_DIR}/coverage.lcov
                -DSOURCE_PATH=${PROJECT_SOURCE_DIR}/
                -P ${PROJECT_SOURCE_DIR}/cmake/FixLCovPaths.cmake
            COMMAND ${CMAKE_COMMAND} -E echo "-- HTML entry point created here: ${NOVA_COVERAGE_TOTAL_BINARY_DIR}/html/index.html"

            WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
            USES_TERMINAL
        )

        foreach(_dep IN LISTS LCOV_MERGE_DEPS)
            add_dependencies(novasvg_coverage_total ${_dep})
        endforeach()

        add_dependencies(novasvg_coverage novasvg_coverage_total)

        add_custom_command(TARGET novasvg_coverage_total POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                -DIFRAME_SRC="html/index.html"
                -DSECTION_TITLE="Total%20Coverage"
                -DLOGO_SVG="${PROJECT_SOURCE_DIR}/docs/images/novasvg-sq.svg"
                -DPROJECT_NAME="${PROJECT_NAME}"
                -DOUTPUT_DIR="${NOVA_COVERAGE_TOTAL_BINARY_DIR}"
                -P "${PROJECT_SOURCE_DIR}/cmake/GenerateIframe.cmake"
            COMMENT "Generating iframe wrapper for total coverage report"
            WORKING_DIRECTORY ${NOVA_TEST_SOURCE_DIR}
        )
    endif()
endif()

# --- Generate Coverage Dashboard HTML ---
set(COVERAGE_DATA_JSON "[")

if(TARGET novasvg_coverage_total)
    set(COVERAGE_DATA_JSON "${COVERAGE_DATA_JSON}
        {
            \"id\": \"total\",
            \"title\": \"Total Coverage\",
            \"badge\": \"Merged\",
            \"badgeClass\": \"total\",
            \"color\": \"#b07dd0\",
            \"desc\": \"Combined coverage report for the C++ and Python codebases. Useful for SonarQube analysis.\",
            \"htmlLink\": \"total/index.html\",
            \"lcovLink\": \"total/coverage.lcov\"
        },")
endif()

if(TARGET novasvg_coverage_cpp)
    set(COVERAGE_DATA_JSON "${COVERAGE_DATA_JSON}
        {
            \"id\": \"cpp\",
            \"title\": \"C++ Core\",
            \"badge\": \"Native\",
            \"color\": \"#5aa7f0\",
            \"desc\": \"Detailed coverage report for the core C++ library, including headers and implementation files generated by LCOV.\",
            \"htmlLink\": \"cpp/index.html\",
            \"lcovLink\": \"cpp/coverage.lcov\"
        },")
endif()

if(TARGET novasvg_coverage_python)
    set(COVERAGE_DATA_JSON "${COVERAGE_DATA_JSON}
        {
            \"id\": \"py\",
            \"title\": \"Python Bindings\",
            \"badge\": \"Interpreter\",
            \"color\": \"#e06bbd\",
            \"desc\": \"Coverage analysis for Python bindings and high-level logic, generated by coverage.py.\",
            \"htmlLink\": \"python/index.html\",
            \"lcovLink\": \"python/coverage.lcov\"
        },")
endif()

set(COVERAGE_DATA_JSON "${COVERAGE_DATA_JSON}]")

set(NOVA_LOGO_SVG "${PROJECT_SOURCE_DIR}/docs/images/novasvg-sq.svg")
if(EXISTS "${NOVA_LOGO_SVG}")
    file(READ "${NOVA_LOGO_SVG}" LOGO_CONTENT)
else()
    set(LOGO_CONTENT "")
endif()

configure_file(
    ${NOVA_TEST_SOURCE_DIR}/coverage_dashboard.html.in
    ${NOVA_COVERAGE_BINARY_DIR}/index.html
    @ONLY
)