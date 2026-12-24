add_subdirectory(layout)
add_subdirectory(view)
add_subdirectory(style)
add_subdirectory(widget)

add_custom_target(SparkleUiTests
    DEPENDS
        sparkle_tests_ui_layout
        sparkle_tests_ui_view
        sparkle_tests_ui_style
        sparkle_tests_ui_widget
)
