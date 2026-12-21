cmake_minimum_required(VERSION 3.25)
project(SparkleDefaultConsumer LANGUAGES CXX)

find_package(sparkle CONFIG REQUIRED COMPONENTS Core Graphics)

foreach(required_target IN ITEMS
        sparkle::core
        sparkle::gpu
        sparkle::application
        sparkle::widget
        sparkle::engine
        sparkle::shadow_map
        sparkle::rendering
        sparkle::rendering_core
        sparkle::rendering2d
        sparkle::rendering3d
        sparkle::all
        sparkle::sparkle)
    if(NOT TARGET ${required_target})
        message(FATAL_ERROR "The default installation is missing ${required_target}")
    endif()
endforeach()
if(TARGET Sparkle::TestLibrary OR sparkle_TestLibrary_FOUND)
    message(FATAL_ERROR "The default installation unexpectedly exposes TestLibrary")
endif()

add_executable(default-consumer main.cpp)
target_link_libraries(default-consumer PRIVATE sparkle::sparkle)

add_executable(all-consumer main.cpp)
target_link_libraries(all-consumer PRIVATE sparkle::all)

enable_testing()
add_test(NAME default-package COMMAND default-consumer)
add_test(NAME all-package COMMAND all-consumer)
