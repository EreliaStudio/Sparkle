if(WIN32)
    set(SPARKLE_APPLICATION_CLIPBOARD_TEST_SOURCES clipboard_test.cpp)
    set(SPARKLE_APPLICATION_CLIPBOARD_TEST_MAIN clipboard_test_main.cpp)
    set(SPARKLE_APPLICATION_CLIPBOARD_TEST_LINKS sparkle::application::clipboard sparkle::kernel::clipboard user32)
    set(SPARKLE_APPLICATION_CLIPBOARD_TEST_EXTRA INCLUDES ${PROJECT_SOURCE_DIR}/src)
else()
    set(SPARKLE_APPLICATION_CLIPBOARD_TEST_SOURCES linux_clipboard_test.cpp)
    set(SPARKLE_APPLICATION_CLIPBOARD_TEST_MAIN basic_main.cpp)
    set(SPARKLE_APPLICATION_CLIPBOARD_TEST_LINKS sparkle::application::clipboard sparkle::kernel::clipboard)
    set(SPARKLE_APPLICATION_CLIPBOARD_TEST_EXTRA)
endif()

sparkle_add_graphics_test_suite(sparkle_tests_application_clipboard
    MODULE_LABEL module-application-clipboard
    MODULE_TARGET sparkle_application_clipboard
    PREFIX Application.Clipboard
    MAIN ${SPARKLE_APPLICATION_CLIPBOARD_TEST_MAIN}
    NO_TEST_LIBRARY
    ${SPARKLE_APPLICATION_CLIPBOARD_TEST_EXTRA}
    LINKS ${SPARKLE_APPLICATION_CLIPBOARD_TEST_LINKS}
    SOURCES ${SPARKLE_APPLICATION_CLIPBOARD_TEST_SOURCES}
)
sparkle_discover_category(sparkle_tests_application_clipboard Application.Clipboard "*" "Graphics;Native" RUN_SERIAL TRUE)
