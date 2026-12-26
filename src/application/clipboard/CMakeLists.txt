sparkle_add_interface_module(sparkle_application_clipboard application::clipboard)

sparkle_link_libraries(sparkle_application_clipboard INTERFACE sparkle_kernel_clipboard)

sparkle_add_module_headers(sparkle_application_clipboard
    "include/application/clipboard.hpp"
)

sparkle_register_module_tests()
