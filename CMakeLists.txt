cmake_minimum_required(VERSION 3.24)

project(rGBA
    VERSION 0.1.0
    DESCRIPTION "Frontend desktop estilo mGBA para GBA com RetroArch e RetroAchievements Hardcore"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

option(RGBA_BUILD_TESTS "Compilar testes automatizados via CTest" ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
if(RGBA_BUILD_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
endif()

# Biblioteca compartilhada: estritamente independente de X11/Win32/KDE
add_library(rgba_core STATIC
    src/config/AppPaths.hpp
    src/config/AppPaths.cpp
    src/config/AppSettings.hpp
    src/config/AppSettings.cpp
    src/input/InputConfig.hpp
    src/input/InputConfig.cpp
    src/platform/WindowHost.hpp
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
    src/ui/SettingsDialog.hpp
    src/ui/SettingsDialog.cpp
)

target_include_directories(rgba_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(rgba_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)

if(MSVC)
    target_compile_options(rgba_core PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(rgba_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Implementação específica da plataforma para hospedagem de janela externa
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

    # Limitador leve de apresentacao GLX/EGL para FPS alvo personalizado separado do fast-forward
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
        src/platform/windows/StubWin32WindowHost.hpp
        src/platform/windows/StubWin32WindowHost.cpp
    )
    target_compile_definitions(rgba_platform PRIVATE RGBA_PLATFORM_WINDOWS=1)
else()
    message(FATAL_ERROR "Plataforma nao suportada pelo rGBA nesta etapa.")
endif()

# Executável principal
add_executable(rGBA WIN32
    src/app/main.cpp
    resources/resources.qrc
)

target_link_libraries(rGBA PRIVATE
    rgba_core
    rgba_platform
)

if(MSVC)
    target_compile_options(rGBA PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(rGBA PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(RGBA_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
