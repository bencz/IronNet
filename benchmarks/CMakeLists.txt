# Managed benchmark programs (IRON_BUILD_BENCHMARKS). Each benchmarks/<Name>.cs is compiled against the corlib like the
# examples; iron_run_benchmarks runs every program IRON_BENCHMARK_REPEAT times on ironnet, checks its output against
# benchmarks/expected/<Name>.out (written by real .NET through iron_benchmark_reference_outputs) and prints the best
# wall time of each. The programs take an optional scale factor as their first argument (IRON_BENCHMARK_SCALE).

if(NOT TARGET iron_managed OR NOT TARGET ironnet)
    message(STATUS "Benchmarks need the managed build and the ironnet host: not built")
    return()
endif()

set(IRON_BENCHMARK_REPEAT 3 CACHE STRING "Runs of each benchmark; the best wall time is reported")
set(IRON_BENCHMARK_SCALE 1 CACHE STRING "Scale factor passed to every benchmark program")

set(iron_benchmark_dir "${PROJECT_BINARY_DIR}/benchmarks")
file(GLOB iron_benchmark_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cs")
set(iron_benchmark_outputs)
set(iron_benchmark_names)
foreach(source IN LISTS iron_benchmark_sources)
    get_filename_component(name "${source}" NAME_WE)
    set(output "${iron_benchmark_dir}/${name}.exe")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${iron_benchmark_dir}"
        COMMAND "${IRON_DOTNET}" "${iron_csc}" ${iron_csc_common} -optimize+ -target:exe "-reference:${IRON_CORLIB}"
                "-out:${output}" "${source}"
        DEPENDS "${source}" "${IRON_CORLIB}"
        COMMENT "Compiling benchmark ${name}.exe"
        VERBATIM
    )
    list(APPEND iron_benchmark_outputs "${output}")
    list(APPEND iron_benchmark_names "${name}")
endforeach()
add_custom_target(iron_benchmarks ALL DEPENDS ${iron_benchmark_outputs})

add_custom_target(iron_run_benchmarks
    COMMAND "${CMAKE_COMMAND}"
            "-DIRONNET=$<TARGET_FILE:ironnet>"
            "-DCORLIB=${IRON_CORLIB}"
            "-DPROGRAM_DIR=${iron_benchmark_dir}"
            "-DEXPECTED_DIR=${CMAKE_CURRENT_SOURCE_DIR}/expected"
            "-DNAMES=${iron_benchmark_names}"
            "-DREPEAT=${IRON_BENCHMARK_REPEAT}"
            "-DSCALE=${IRON_BENCHMARK_SCALE}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/RunBenchmarks.cmake"
    DEPENDS iron_benchmarks ironnet
    COMMENT "Running the benchmarks on ironnet"
    USES_TERMINAL
    VERBATIM
)

if(iron_ref_pack)
    add_custom_target(iron_benchmark_reference_outputs
        COMMAND "${CMAKE_COMMAND}"
                "-DDOTNET=${IRON_DOTNET}"
                "-DCSC=${iron_csc}"
                "-DFRAMEWORK_VERSION=${IRON_REFERENCE_DOTNET_VERSION}"
                "-DREFERENCE_DIR=${iron_ref_pack}/ref/net${IRON_REFERENCE_DOTNET_VERSION}"
                "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DWORK_DIR=${PROJECT_BINARY_DIR}/benchmark-reference"
                "-DOUTPUT_DIR=${CMAKE_CURRENT_SOURCE_DIR}/expected"
                -P "${PROJECT_SOURCE_DIR}/cmake/IronReferenceOutputs.cmake"
        COMMENT "Running the benchmarks on .NET ${IRON_REFERENCE_DOTNET_VERSION} to regenerate benchmarks/expected"
        VERBATIM
    )
endif()
