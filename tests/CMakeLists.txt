add_executable(test_config_and_logs
    test_config_and_logs.cpp
)
target_link_libraries(test_config_and_logs PRIVATE
    rgba_core
    Qt6::Test
)
add_test(NAME test_config_and_logs COMMAND test_config_and_logs -o -,txt)
set_tests_properties(test_config_and_logs PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(test_session_controller
    FakeWindowHost.hpp
    test_session_controller.cpp
)
target_link_libraries(test_session_controller PRIVATE
    rgba_core
    Qt6::Test
)
add_test(NAME test_session_controller COMMAND test_session_controller -o -,txt)
set_tests_properties(test_session_controller PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)
