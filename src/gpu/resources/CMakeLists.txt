sparkle_add_static_module(sparkle_gpu_resources gpu::resources
    "${PROJECT_SOURCE_DIR}/src/gpu/resources/font.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/resources/font_true_type.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/resources/material.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/resources/material_factory.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/resources/palette.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/resources/sprite_sheet.cpp"
    "${PROJECT_SOURCE_DIR}/src/gpu/resources/sprite_sheet_factory.cpp"
)

sparkle_link_libraries(sparkle_gpu_resources PUBLIC sparkle_core_asset sparkle_core_base sparkle_core_container sparkle_core_math sparkle_gpu_opengl GLEW::GLEW OpenGL::GL)

get_target_property(_sparkle_prebuilt sparkle_gpu_resources SPARKLE_PREBUILT)
if(NOT _sparkle_prebuilt)
    target_include_directories(sparkle_gpu_resources PRIVATE ${Stb_INCLUDE_DIR})
endif()

sparkle_add_module_headers(sparkle_gpu_resources
    "include/gpu/resources/font.hpp"
    "include/gpu/resources/material.hpp"
    "include/gpu/resources/palette.hpp"
    "include/gpu/resources/sprite_sheet.hpp"
)

sparkle_register_module_tests(sparkle_gpu_resources)
