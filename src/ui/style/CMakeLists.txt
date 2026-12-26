sparkle_add_static_module(sparkle_ui_style ui::style
    "${PROJECT_SOURCE_DIR}/src/ui/style/widget_style.cpp"
)

sparkle_link_libraries(sparkle_ui_style
    PUBLIC
        sparkle_application_widget
        sparkle_gpu_resources
)

sparkle_add_resource("fonts/LICENSE-Liberation.txt" ui style)
sparkle_add_resource("fonts/liberation_sans_regular.ttf" ui style)
sparkle_add_resource("textures/default_break.png" ui style)
sparkle_add_resource("textures/default_iconset.png" ui style)
sparkle_add_resource("textures/default_iconset_16.png" ui style)
sparkle_add_resource("textures/default_iconset_8.png" ui style)
sparkle_add_resource("textures/default_nine_slice.png" ui style)
sparkle_add_resource("textures/default_nine_slice_dark.png" ui style)
sparkle_add_resource("textures/default_nine_slice_darker.png" ui style)
sparkle_add_resource("textures/default_nine_slice_light.png" ui style)
sparkle_add_resource("textures/default_slider_body.png" ui style)
sparkle_add_resource("textures/default_toggle_switch_nine_slice.png" ui style)
sparkle_add_resource("textures/default_toggle_switch_off_background.png" ui style)
sparkle_add_resource("textures/default_toggle_switch_on_background.png" ui style)
sparkle_add_resource("textures/default_toggle_switch_thumb_nine_slice.png" ui style)
sparkle_add_resource("examples/hello.txt" ui style)

sparkle_finalize_resources()

sparkle_register_module_tests(sparkle_ui_style)
