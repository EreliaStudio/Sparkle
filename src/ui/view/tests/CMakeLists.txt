sparkle_add_graphics_test_suite(sparkle_tests_ui_view
    MODULE_LABEL module-ui-view
    PREFIX Ui.View
    LINKS sparkle::ui::widget
    SOURCES
        model_view_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_ui_view)
