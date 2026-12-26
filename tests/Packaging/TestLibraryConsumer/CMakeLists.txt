cmake_minimum_required(VERSION 3.25)
project(SparkleTestConsumer LANGUAGES CXX)

find_package(sparkle CONFIG REQUIRED COMPONENTS
    Core Graphics TestLibrary test_library core::base)

if(NOT TARGET sparkle::core OR NOT TARGET sparkle::application OR NOT TARGET sparkle::all OR
   NOT TARGET Sparkle::TestLibrary)
    message(FATAL_ERROR "The graphical package consumer is missing Sparkle targets")
endif()

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE sparkle::all Sparkle::TestLibrary)

enable_testing()
add_test(NAME installed-test-library COMMAND consumer)
