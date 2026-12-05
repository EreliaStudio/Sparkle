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

# External reference engine is never a runtime dependency of Sparkle.
option(SPARKLE_BUILD_JOLT_MESH_COMPARISON "Build external convex mesh comparison" OFF)
if(SPARKLE_BUILD_JOLT_MESH_COMPARISON)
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
    add_executable(SparkleJoltMeshComparison JoltComparison/jolt_mesh_benchmark.cpp)
    target_compile_features(SparkleJoltMeshComparison PRIVATE cxx_std_23)
    target_compile_definitions(SparkleJoltMeshComparison PRIVATE
        SPARKLE_VOXEL_SHAPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Core/resources/voxel/shapes")
    target_link_libraries(SparkleJoltMeshComparison PRIVATE sparkle::core Jolt GTest::gtest_main)
    sparkle_discover_category(SparkleJoltMeshComparison Core "JoltMeshComparisonBenchmark.*"
        "Core;Benchmark;JoltComparison" RUN_SERIAL TRUE TIMEOUT 900)
endif()
