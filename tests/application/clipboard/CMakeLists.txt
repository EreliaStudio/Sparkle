sparkle_add_graphics_test_suite(sparkle_tests_application_clipboard
    MODULE_LABEL module-application-clipboard
    PREFIX Application.Clipboard
    MAIN clipboard_test_main.cpp
    NO_TEST_LIBRARY
    INCLUDES ${PROJECT_SOURCE_DIR}/src
    LINKS sparkle::application user32
    SOURCES
        clipboard_test.cpp
)
sparkle_discover_category(sparkle_tests_application_clipboard Application.Clipboard "*" "Graphics;Native" RUN_SERIAL TRUE)
