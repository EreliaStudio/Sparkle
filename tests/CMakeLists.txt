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
        set(labels "${labels};${module_label}")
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

# Keep the CI matrix manifest in sync with the CMake test targets. The
# manifest is consumed by .github/scripts/test-matrix.py in the workflow.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/TestModules.json")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/TestModules.json" SPARKLE_TEST_MODULE_MANIFEST)
    string(JSON SPARKLE_TEST_MODULE_COUNT LENGTH "${SPARKLE_TEST_MODULE_MANIFEST}" modules)
    if(SPARKLE_TEST_MODULE_COUNT GREATER 0)
        math(EXPR SPARKLE_TEST_MODULE_LAST "${SPARKLE_TEST_MODULE_COUNT} - 1")
        foreach(SPARKLE_TEST_MODULE_INDEX RANGE ${SPARKLE_TEST_MODULE_LAST})
            string(JSON SPARKLE_TEST_MODULE_TARGET GET "${SPARKLE_TEST_MODULE_MANIFEST}" modules ${SPARKLE_TEST_MODULE_INDEX} target)
            string(JSON SPARKLE_TEST_MODULE_GRAPHICS GET "${SPARKLE_TEST_MODULE_MANIFEST}" modules ${SPARKLE_TEST_MODULE_INDEX} graphics)
            string(JSON SPARKLE_TEST_MODULE_WINDOWS_ONLY GET "${SPARKLE_TEST_MODULE_MANIFEST}" modules ${SPARKLE_TEST_MODULE_INDEX} windows_only)
            if(TARGET ${SPARKLE_TEST_MODULE_TARGET})
                # present as expected
            elseif(SPARKLE_TEST_MODULE_GRAPHICS AND NOT SPARKLE_BUILD_GRAPHICS)
                # graphical targets are not built in a headless configure
            elseif(SPARKLE_TEST_MODULE_WINDOWS_ONLY AND NOT WIN32)
                # platform-specific targets are absent on other hosts
            else()
                message(FATAL_ERROR
                    "TestModules.json lists target '${SPARKLE_TEST_MODULE_TARGET}' that is not defined by the test configuration")
            endif()
        endforeach()
    endif()
endif()
