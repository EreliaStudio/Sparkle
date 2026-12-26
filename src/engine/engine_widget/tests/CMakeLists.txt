sparkle_add_graphics_test_suite(sparkle_tests_engine_engine_widget
    MODULE_LABEL module-engine-engine-widget
    MODULE_TARGET sparkle_engine_engine_widget
    PREFIX Engine.EngineWidget
    LINKS sparkle::engine::engine_widget sparkle::engine::rendering sparkle::ui::widget sparkle::engine::engine_runtime sparkle::core::geometry
    SOURCES
        engine_view_first_image_test.cpp
        raycast_graphics_integration_test.cpp
        engine_widget_binding_test.cpp
        engine_widget_integration_test.cpp
        engine_widget_test.cpp
        engine_widget_type_test.cpp
)
sparkle_discover_graphics_suite(sparkle_tests_engine_engine_widget)
