cmake_minimum_required(VERSION 3.24)

project(rGBA
    VERSION 0.2.2
    DESCRIPTION "mGBA-inspired Qt 6 desktop frontend for Game Boy Advance with RetroArch and RetroAchievements Hardcore"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(MSVC)
    # Ensure all targets (including tests) treat UTF-8 source files consistently on Windows
    add_compile_options(/utf-8)
endif()

option(RGBA_BUILD_TESTS "Build automated CTest unit tests" ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
if(RGBA_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
endif()

# Shared core library: strictly free of X11, Win32, or KDE headers
add_library(rgba_core STATIC
    src/config/AppPaths.hpp
    src/config/AppPaths.cpp
    src/config/AppSettings.hpp
    src/config/AppSettings.cpp
    src/i18n/JsonTranslator.hpp
    src/i18n/JsonTranslator.cpp
    src/input/InputConfig.hpp
    src/input/InputConfig.cpp
    src/platform/WindowHost.hpp
    src/retroarch/VideoDrivers.hpp
    src/retroarch/ConfigBuilder.hpp
    src/retroarch/ConfigBuilder.cpp
    src/retroarch/LogParser.hpp
    src/retroarch/LogParser.cpp
    src/retroarch/RetroAchievementsAuth.hpp
    src/retroarch/RetroAchievementsAuth.cpp
    src/retroarch/RetroAchievementsClient.hpp
    src/retroarch/RetroAchievementsClient.cpp
    src/retroarch/UdpCommandClient.hpp
    src/retroarch/UdpCommandClient.cpp
    src/session/SessionState.hpp
    src/session/SessionController.hpp
    src/session/SessionController.cpp
    src/ui/AchievementsDialog.hpp
    src/ui/AchievementsDialog.cpp
    src/ui/MainWindow.hpp
    src/ui/MainWindow.cpp
    src/ui/GameVolumeControl.hpp
    src/ui/SettingsDialog.hpp
    src/ui/SettingsDialog.cpp
    resources/resources.qrc
)

target_compile_definitions(rgba_core PUBLIC RGBA_VERSION="${PROJECT_VERSION}")

target_include_directories(rgba_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(rgba_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)

if(WIN32)
    find_package(Qt6 REQUIRED COMPONENTS Multimedia)
    target_link_libraries(rgba_core PRIVATE Qt6::Multimedia)
endif()

if(MSVC)
    target_compile_options(rgba_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(rgba_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Platform-specific native window hosting implementation
add_library(rgba_platform STATIC)
target_include_directories(rgba_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(rgba_platform PUBLIC rgba_core)

if(UNIX AND NOT APPLE)
    find_package(X11 REQUIRED)
    target_sources(rgba_platform PRIVATE
        src/platform/linux/X11WindowHost.hpp
        src/platform/linux/X11WindowHost.cpp
    )
    target_link_libraries(rgba_platform PRIVATE X11::X11)
    target_compile_definitions(rgba_platform PRIVATE RGBA_PLATFORM_LINUX=1)

    # Lightweight GLX/EGL frame limiter for custom target FPS separate from unlimited fast-forward
    add_library(rgba_fps_limiter SHARED
        src/platform/linux/FpsLimiter.cpp
    )
    target_link_libraries(rgba_fps_limiter PRIVATE ${CMAKE_DL_LIBS})
    target_compile_options(rgba_fps_limiter PRIVATE -Wall -Wextra -Wpedantic)
    set_target_properties(rgba_fps_limiter PROPERTIES
        OUTPUT_NAME "rgba_fps_limiter"
    )
elseif(WIN32)
    target_sources(rgba_platform PRIVATE
        src/platform/windows/Win32WindowHost.hpp
        src/platform/windows/Win32WindowHost.cpp
    )
    target_link_libraries(rgba_platform PRIVATE user32)
    target_compile_definitions(rgba_platform PRIVATE RGBA_PLATFORM_WINDOWS=1)

    # Built-in Vulkan explicit layer frame limiter for custom target FPS separate from unlimited fast-forward
    add_library(rgba_fps_limiter SHARED
        src/platform/windows/VkFpsLimiter.cpp
        src/platform/windows/rgba_fps_limiter.def
    )
    target_link_libraries(rgba_fps_limiter PRIVATE winmm)
    set_target_properties(rgba_fps_limiter PROPERTIES
        OUTPUT_NAME "rgba_fps_limiter"
    )
    add_custom_command(TARGET rgba_fps_limiter POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/VK_LAYER_RGBA_fps_limiter.json"
            "$<TARGET_FILE_DIR:rgba_fps_limiter>/VK_LAYER_RGBA_fps_limiter.json"
    )
else()
    message(FATAL_ERROR "Unsupported platform for rGBA.")
endif()

# Main executable
if(WIN32)
    configure_file(packaging/windows/rgba.rc "${CMAKE_CURRENT_BINARY_DIR}/rgba.rc" @ONLY)
    add_executable(rGBA WIN32
        src/app/main.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/rgba.rc"
    )
else()
    add_executable(rGBA
        src/app/main.cpp
    )
endif()

target_link_libraries(rGBA PRIVATE
    rgba_core
    rgba_platform
)

if(MSVC)
    target_compile_options(rGBA PRIVATE /W4 /permissive-)
else()
    target_compile_options(rGBA PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(RGBA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
