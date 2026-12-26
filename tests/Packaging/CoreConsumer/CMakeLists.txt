cmake_minimum_required(VERSION 3.25)
project(SparkleCoreConsumer LANGUAGES CXX)

find_package(sparkle CONFIG REQUIRED COMPONENTS
    core engine kernel::network engine::network core::base base)

if(NOT TARGET sparkle::core OR NOT TARGET sparkle::core::base)
    message(FATAL_ERROR "The Core component did not expose the core module targets")
endif()
if(NOT TARGET sparkle::kernel OR NOT TARGET sparkle::engine OR
   NOT TARGET sparkle::engine::network OR NOT TARGET sparkle::kernel::network OR
   NOT TARGET sparkle::all OR NOT TARGET sparkle::no-gpu)
    message(FATAL_ERROR "The Engine component did not expose the headless engine targets")
endif()
if(TARGET sparkle::network OR TARGET sparkle::gpu OR TARGET sparkle::application OR
   TARGET sparkle::ui OR TARGET sparkle::graphics OR TARGET sparkle::sparkle OR
   TARGET sparkle::simulation OR sparkle_Graphics_FOUND OR sparkle_Gpu_FOUND OR
   sparkle_Application_FOUND OR sparkle_Ui_FOUND)
    message(FATAL_ERROR "A headless installation unexpectedly exposes graphical layers")
endif()

add_executable(core-consumer main.cpp)
target_link_libraries(core-consumer PRIVATE
    sparkle::no-gpu
    sparkle::core
    sparkle::kernel::network
    sparkle::engine::network
)

enable_testing()
add_test(NAME installed-sparkle-core COMMAND core-consumer)
