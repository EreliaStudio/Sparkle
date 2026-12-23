add_subdirectory(opengl)
add_subdirectory(resources)
add_subdirectory(rendering)

add_custom_target(SparkleGpuTests
    DEPENDS
        sparkle_tests_gpu_opengl
        sparkle_tests_gpu_resources
        sparkle_tests_gpu_rendering
)
