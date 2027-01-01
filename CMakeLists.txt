cmake_minimum_required(VERSION 3.16)

if(CMAKE_HOST_APPLE)
    if(NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET OR CMAKE_OSX_DEPLOYMENT_TARGET STREQUAL "")
        set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS deployment target")
    endif()
    if(NOT DEFINED CMAKE_OSX_ARCHITECTURES OR CMAKE_OSX_ARCHITECTURES STREQUAL "")
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Target macOS architectures")
    endif()
endif()

project(PikoIsland LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(PIKO_CORE_SOURCES
    src/core/config.cpp
    src/core/file_share.cpp
    src/core/i18n.cpp
    src/core/ipc.cpp
    src/core/spotlight.cpp
    src/core/app.cpp
    src/core/ui_draw.cpp
    src/core/ui_draw_tabs.cpp
)

add_library(piko_core STATIC ${PIKO_CORE_SOURCES})
target_include_directories(piko_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
if(MSVC)
    target_compile_options(piko_core PRIVATE /W4 /utf-8)
    target_compile_definitions(piko_core PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(piko_core PRIVATE -Wall -Wextra)
endif()

if(APPLE)
    enable_language(OBJCXX)
    target_compile_options(piko_core PRIVATE -Wunguarded-availability-new -Werror=unguarded-availability-new)
    set(PIKO_MAC_RESOURCES "")
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/AppIcon.icns")
        set(PIKO_MAC_RESOURCES "${CMAKE_CURRENT_SOURCE_DIR}/resources/AppIcon.icns")
        set_source_files_properties("${PIKO_MAC_RESOURCES}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    endif()
    add_executable(piko-island MACOSX_BUNDLE
        src/main.cpp
        src/platform/macos/cg_canvas.mm
        src/platform/macos/macos_platform.mm
        ${PIKO_MAC_RESOURCES}
    )
    set_source_files_properties(
        src/platform/macos/cg_canvas.mm
        src/platform/macos/macos_platform.mm
        PROPERTIES COMPILE_FLAGS "-fobjc-arc"
    )
    target_link_libraries(piko-island PRIVATE
        piko_core
        "-framework Cocoa"
        "-framework QuartzCore"
        "-framework CoreGraphics"
        "-framework CoreText"
        "-framework Carbon"
        "-framework Foundation"
        "-framework Network"
        "-framework CoreServices"
        "-framework ApplicationServices"
        "-framework CoreAudio"
        "-framework AudioToolbox"
        "-framework UniformTypeIdentifiers"
        "-framework UserNotifications"
        "-framework Security"
        "-framework CoreFoundation"
    )
    target_compile_options(piko-island PRIVATE -Wunguarded-availability-new -Werror=unguarded-availability-new)
    set_target_properties(piko-island PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/resources/Info.plist"
        OUTPUT_NAME "piko-island"
    )
    add_custom_command(TARGET piko-island POST_BUILD
        COMMAND codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:piko-island>"
        COMMENT "Ad-hoc signing PikoIsland.app"
    )
elseif(WIN32)
    enable_language(RC)
    add_executable(piko-island WIN32
        src/main.cpp
        src/platform/windows/win_platform.cpp
        resources/piko.rc
    )
    target_link_libraries(piko-island PRIVATE
        piko_core
        d2d1
        d3d11
        dxgi
        dwrite
        windowscodecs
        winhttp
        ws2_32
        winmm
        shell32
        user32
        gdi32
        advapi32
        ole32
        bcrypt
        crypt32
        comdlg32
    )
    if(MINGW)
        target_link_libraries(piko-island PRIVATE uuid)
    endif()
    if(MSVC)
        target_compile_options(piko-island PRIVATE /utf-8)
        target_compile_definitions(piko-island PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_link_options(piko-island PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
    else()
        target_link_options(piko-island PRIVATE -mwindows)
    endif()
endif()

enable_testing()
add_executable(piko_tests tests/test_core.cpp)
target_link_libraries(piko_tests PRIVATE piko_core)
if(MSVC)
    target_compile_options(piko_tests PRIVATE /utf-8 /UNDEBUG)
else()
    target_compile_options(piko_tests PRIVATE -UNDEBUG)
endif()
if(WIN32)
    target_link_libraries(piko_tests PRIVATE ws2_32 bcrypt crypt32)
elseif(APPLE)
    target_link_libraries(piko_tests PRIVATE "-framework Security" "-framework CoreFoundation" pthread)
elseif(UNIX)
    target_link_libraries(piko_tests PRIVATE pthread)
endif()
add_test(NAME piko_core_tests COMMAND piko_tests)
