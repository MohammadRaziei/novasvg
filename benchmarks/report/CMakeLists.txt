# One small step over what novasvg_bench_run left in outputs/:
#   gather.py   renders/<engine>/result.json (x N) + ../ratings.json  ->  benchmark.json  (+ RMSE vs Chromium, + the grades, + summary)
# It renders nothing, so `cmake --build build --target novasvg_bench_report` is a quick re-run after editing ratings.json or after redoing a
# single engine's folder. The docs site draws its benchmark cards from benchmark.json (docs/site, ADR-0020).

set(NOVA_BENCH_REPORT_JSON "${NOVA_BENCH_OUTPUT_DIR}/benchmark.json")

add_custom_command(
    OUTPUT "${NOVA_BENCH_REPORT_JSON}"
    # the stamp FILE, not just the target: a target-only dependency orders the steps but does not
    # notice a fresh run, so a rerun of run_benchmark.py would leave a stale benchmark.json behind
    DEPENDS novasvg_bench_run "${NOVA_BENCH_RUN_STAMP}"
            "${CMAKE_CURRENT_SOURCE_DIR}/gather.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/../python/compare.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/../ratings.json"
    COMMAND "${NOVA_BENCH_PYTHON}" "${CMAKE_CURRENT_SOURCE_DIR}/gather.py" "${NOVA_BENCH_OUTPUT_DIR}"
    COMMENT "novasvg_bench: gathering renders/*/result.json -> benchmark.json in ${NOVA_BENCH_OUTPUT_DIR}"
    VERBATIM
)
add_custom_target(novasvg_bench_report DEPENDS "${NOVA_BENCH_REPORT_JSON}")
