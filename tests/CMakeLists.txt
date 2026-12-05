# Register non-overlapping GoogleTest partitions with explicit CTest labels.
# Keep the original test names and individual test processes.
include(GoogleTest)

function(sparkle_discover_category target prefix filter labels)
    string(REPLACE ";" "\\;" escapedLabels "${labels}")
    gtest_discover_tests(${target}
        TEST_PREFIX "${prefix}."
        TEST_FILTER "${filter}"
        PROPERTIES LABELS "${escapedLabels}" ${ARGN}
    )
endfunction()

add_subdirectory(Core)

if(SPARKLE_BUILD_GRAPHICS)
    add_subdirectory(Graphics)
endif()

# The external engine is only fetched for explicitly enabled comparison builds.
option(SPARKLE_BUILD_JOLT_COMPARISON "Build external Jolt collision comparison tests" OFF)
if(SPARKLE_BUILD_JOLT_COMPARISON)
    find_package(GTest REQUIRED)
    include(FetchContent)
    set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
    set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
    set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(jolt
        GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
        GIT_TAG v5.3.0
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR Build
    )
    FetchContent_MakeAvailable(jolt)

    add_executable(SparkleJoltComparison
        JoltComparison/jolt_capsule_benchmark.cpp
        JoltComparison/jolt_voxel_mesh_benchmark.cpp
    )
    target_compile_features(SparkleJoltComparison PRIVATE cxx_std_23)
    target_compile_definitions(SparkleJoltComparison PRIVATE
        SPARKLE_VOXEL_SHAPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Core/resources/voxel/shapes")
    target_link_libraries(SparkleJoltComparison PRIVATE sparkle::core Jolt GTest::gtest_main)
    sparkle_discover_category(SparkleJoltComparison Core "JoltComparisonBenchmark.*"
        "Core;Benchmark;JoltComparison" RUN_SERIAL TRUE TIMEOUT 600)
    if(SPARKLE_BUILD_GRAPHICS)
        target_link_libraries(SparkleGraphicsTestSuite PRIVATE Jolt)
        target_compile_definitions(SparkleGraphicsTestSuite PRIVATE SPARKLE_ENABLE_JOLT_COMPARISON)
    endif()
endif()
