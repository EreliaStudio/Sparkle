cmake_minimum_required(VERSION 3.25)
project(SparkleDefaultConsumer LANGUAGES CXX)

find_package(sparkle CONFIG REQUIRED COMPONENTS
    core graphics gpu::opengl engine::rendering ui::widget style base)

foreach(required_target IN ITEMS
        sparkle::core
        sparkle::core::base
        sparkle::kernel
        sparkle::kernel::window
        sparkle::gpu
        sparkle::gpu::opengl
        sparkle::gpu::resources
        sparkle::resources::gpu
        sparkle::application
        sparkle::application::runtime
        sparkle::ui
        sparkle::ui::style
        sparkle::ui::widget
        sparkle::resources::ui_style
        sparkle::engine
        sparkle::engine::engine_runtime
        sparkle::engine::shadow
        sparkle::engine::rendering
        sparkle::graphics
        sparkle::all
        sparkle::no-gpu)
    if(NOT TARGET ${required_target})
        message(FATAL_ERROR "The default installation is missing ${required_target}")
    endif()
endforeach()
if(TARGET Sparkle::TestLibrary OR sparkle_TestLibrary_FOUND)
    message(FATAL_ERROR "The default installation unexpectedly exposes TestLibrary")
endif()

add_executable(default-consumer main.cpp)
target_link_libraries(default-consumer PRIVATE sparkle::graphics)

add_executable(all-consumer main.cpp)
target_link_libraries(all-consumer PRIVATE sparkle::all)

enable_testing()
add_test(NAME default-package COMMAND default-consumer)
add_test(NAME all-package COMMAND all-consumer)
