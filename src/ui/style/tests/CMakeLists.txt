sparkle_add_graphics_test_suite(sparkle_tests_ui_style
    MODULE_LABEL module-ui-style
    MODULE_TARGET sparkle_ui_style
    PREFIX Ui.Style
    LINKS sparkle::ui::widget
    SOURCES
        widget_style_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_ui_style)
