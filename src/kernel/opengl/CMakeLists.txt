if(WIN32)
    add_subdirectory(win32)
elseif(UNIX AND NOT APPLE)
    add_subdirectory(glx)
else()
    message(FATAL_ERROR "Sparkle graphics currently supports Windows and Linux/X11 only")
endif()

sparkle_link_libraries(sparkle_kernel_opengl PUBLIC sparkle_kernel_window GLEW::GLEW OpenGL::GL)
if(WIN32)
    sparkle_link_libraries(sparkle_kernel_opengl PRIVATE user32 gdi32)
elseif(UNIX AND NOT APPLE)
    sparkle_link_libraries(sparkle_kernel_opengl PRIVATE X11::X11)
endif()

sparkle_add_module_headers(sparkle_kernel_opengl
    "include/kernel/context.hpp"
)

sparkle_add_module_owned_files(sparkle_kernel_opengl source
    "src/kernel/opengl/win32/context.cpp"
)

sparkle_register_module_tests(sparkle_kernel_opengl)
