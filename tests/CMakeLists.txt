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

add_executable(test_achievements test_achievements.cpp)
target_link_libraries(test_achievements PRIVATE rgba_core Qt6::Test)
add_test(NAME test_achievements COMMAND test_achievements -o -,txt)
set_tests_properties(test_achievements PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Run beside the packaged limiter, unlike test_session_controller (missing limiter).
add_executable(test_video_drivers FakeWindowHost.hpp test_video_drivers.cpp)
set_target_properties(test_video_drivers PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
add_dependencies(test_video_drivers rgba_fps_limiter)
target_link_libraries(test_video_drivers PRIVATE rgba_core Qt6::Test)
add_test(NAME test_video_drivers COMMAND test_video_drivers -o -,txt)
set_tests_properties(test_video_drivers PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
