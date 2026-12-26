sparkle_add_static_module(sparkle_gpu_opengl gpu::opengl
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/buffer_gpu_resource.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/framebuffer.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/gpu_resource.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/gpu_resource_collection.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/index_buffer.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/mesh_buffer.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/program.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/sampler.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/shader_storage_buffer.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/state.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/texture.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/texture_factory.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/uniform_buffer.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/vertex_array.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/vertex_buffer.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/vertex_layout.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/vertex_layouts.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/image.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/window_surface.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/opengl/window_surface_render_target.cpp"
)

sparkle_link_libraries(sparkle_gpu_opengl
    PUBLIC
        sparkle_core_asset
        sparkle_core_base
        sparkle_core_container
        sparkle_core_geometry
        sparkle_core_math
        sparkle_core_patterns
        sparkle_core_runtime
        sparkle_kernel_window
        sparkle_kernel_opengl
        GLEW::GLEW
        OpenGL::GL
)

get_target_property(_sparkle_prebuilt sparkle_gpu_opengl SPARKLE_PREBUILT)
if(NOT _sparkle_prebuilt)
    target_include_directories(sparkle_gpu_opengl PRIVATE ${Stb_INCLUDE_DIR})
endif()
if(WIN32)
    sparkle_link_libraries(sparkle_gpu_opengl PRIVATE user32)
endif()

sparkle_register_module_tests()
