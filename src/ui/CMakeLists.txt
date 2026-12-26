set(SPARKLE_DEFINING_GRAPHICS_MODULES ON)

add_subdirectory(layout)
add_subdirectory(style)
add_subdirectory(view)
add_subdirectory(widget)

sparkle_add_interface_module(sparkle_ui ui)
sparkle_link_libraries(sparkle_ui INTERFACE
    sparkle_ui_layout
    sparkle_ui_style
    sparkle_ui_view
    sparkle_ui_widget
)
