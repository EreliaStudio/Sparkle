# Register non-overlapping GoogleTest partitions with explicit CTest labels.
# Keep the original test names and individual test processes.
include(GoogleTest)

# Generation profiling is test-only instrumentation; keep it out of the public
# target interface so installed packages do not inherit a test build definition.
add_compile_definitions(SPARKLE_ENABLE_GENERATION_PROFILING)

function(sparkle_add_test_metadata target module_label prefix)
    set_target_properties(${target} PROPERTIES
        SPARKLE_TEST_MODULE_LABEL "${module_label}"
        SPARKLE_TEST_PREFIX "${prefix}"
    )
endfunction()

function(sparkle_discover_category target prefix filter labels)
    get_target_property(module_label ${target} SPARKLE_TEST_MODULE_LABEL)
    if(module_label)
        string(REGEX MATCH "^module-([a-z]+)-" _ "${module_label}")
        set(layer_label "layer-${CMAKE_MATCH_1}")
        if(CMAKE_MATCH_1 STREQUAL "test" OR CMAKE_MATCH_1 STREQUAL "public")
            set(layer_label "layer-support")
        endif()
        set(labels "${labels};${module_label};${layer_label}")
    endif()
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

add_subdirectory(PublicHeaders)
add_dependencies(SparkleCoreTestSuites SparklePublicHeaderChecks)
if(TARGET SparkleGraphicsTestSuites)
    add_dependencies(SparkleGraphicsTestSuites SparklePublicHeaderChecks)
endif()

# Layer aggregate build targets. Each layer groups its module test
# executables; SparkleAllTests groups every layer and is the single entry
# point used by local builds and CI before invoking `ctest -j8`.
add_custom_target(SparkleAllTests)
set(SPARKLE_LAYER_TEST_TARGETS SparkleCoreTests SparkleEngineTests)
if(TARGET SparkleKernelTests)
    list(APPEND SPARKLE_LAYER_TEST_TARGETS
        SparkleKernelTests
        SparkleGpuTests
        SparkleApplicationTests
        SparkleUiTests
        SparkleSupportTests
    )
endif()
add_dependencies(SparkleAllTests ${SPARKLE_LAYER_TEST_TARGETS} SparklePublicHeaderChecks)
