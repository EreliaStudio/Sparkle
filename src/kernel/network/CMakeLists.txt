sparkle_add_static_module(sparkle_kernel_network kernel::network
    "${PROJECT_SOURCE_DIR}/src/kernel/network/internal/socket.cpp"
)

sparkle_link_libraries(sparkle_kernel_network PUBLIC sparkle_core_base)

if(WIN32)
    sparkle_link_libraries(sparkle_kernel_network PRIVATE ws2_32)
endif()

sparkle_add_module_owned_files(sparkle_kernel_network private-header
    "src/kernel/network/internal/socket.hpp"
)

sparkle_register_module_tests(sparkle_kernel_network)
