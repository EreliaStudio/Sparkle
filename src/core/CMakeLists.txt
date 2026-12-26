set(SPARKLE_DEFINING_GRAPHICS_MODULES OFF)

add_subdirectory(base)
add_subdirectory(container)
add_subdirectory(math)
add_subdirectory(runtime)
add_subdirectory(patterns)
add_subdirectory(geometry)
add_subdirectory(threading)
add_subdirectory(asset)
add_subdirectory(cli)

sparkle_add_interface_module(sparkle_core core)
sparkle_link_libraries(sparkle_core INTERFACE
    sparkle_core_asset
    sparkle_core_base
    sparkle_core_cli
    sparkle_core_container
    sparkle_core_geometry
    sparkle_core_math
    sparkle_core_patterns
    sparkle_core_runtime
    sparkle_core_threading
)
