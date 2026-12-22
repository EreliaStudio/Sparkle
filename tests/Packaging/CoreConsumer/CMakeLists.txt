cmake_minimum_required(VERSION 3.25)
project(SparkleCoreConsumer LANGUAGES CXX)

find_package(sparkle CONFIG REQUIRED COMPONENTS Core Engine)

if(NOT TARGET sparkle::core OR NOT TARGET sparkle::core::base)
    message(FATAL_ERROR "The Core component did not expose the core module targets")
endif()
if(NOT TARGET sparkle::simulation OR NOT TARGET sparkle::all OR NOT TARGET sparkle::no-gpu)
    message(FATAL_ERROR "The Engine component did not expose the simulation engine targets")
endif()
if(TARGET sparkle::gpu OR TARGET sparkle::application OR TARGET sparkle::widget OR
   TARGET sparkle::sparkle OR sparkle_Graphics_FOUND OR sparkle_Gpu_FOUND OR
   sparkle_Application_FOUND OR sparkle_Widget_FOUND OR sparkle_Sparkle_FOUND)
    message(FATAL_ERROR "A simulation installation unexpectedly exposes graphical layers")
endif()

add_executable(core-consumer main.cpp)
target_link_libraries(core-consumer PRIVATE sparkle::simulation)

enable_testing()
add_test(NAME installed-sparkle-core COMMAND core-consumer)
