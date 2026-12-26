sparkle_add_graphics_test_suite(sparkle_tests_ui_layout
    MODULE_LABEL module-ui-layout
    MODULE_TARGET sparkle_ui_layout
    PREFIX Ui.Layout
    LINKS sparkle::ui::widget
    SOURCES
        form_layout_test.cpp
        grid_layout_fixed_columns_test.cpp
        grid_layout_fixed_grid_test.cpp
        grid_layout_fixed_rows_test.cpp
        grid_layout_test.cpp
        layout_test.cpp
        linear_layout_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_ui_layout)
