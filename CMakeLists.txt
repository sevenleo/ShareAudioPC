cmake_minimum_required(VERSION 3.24)

project(ShareAudioLite
    VERSION 1.6.0
    DESCRIPTION "Cross-platform low-latency LAN audio transmitter and receiver"
    LANGUAGES CXX
)

find_package(Threads REQUIRED)

option(SHAREAUDIO_ENABLE_OPUS "Enable libopus-backed Efficient AudioMode codec support" OFF)
option(SHAREAUDIO_ENABLE_MINIAUDIO "Enable miniaudio-backed real audio capture/playback" ON)
option(SHAREAUDIO_ENABLE_TESTS "Build automated tests" ON)
option(SHAREAUDIO_ENABLE_CONSOLE_UI "Build the console UI executable" ON)
option(SHAREAUDIO_ENABLE_DESKTOP_UI "Build a future desktop UI target" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(shareaudio_core
    src/app/Application.cpp
    src/app/AppController.cpp
    src/app/Config.cpp
    src/app/Logger.cpp
    src/app/SessionController.cpp
    src/app/SingleInstance.cpp
    src/app/StartupConfig.cpp
    src/audio/AudioAbstractions.cpp
    src/audio/MiniaudioBackend.cpp
    src/audio/PcmRateBuffer.cpp
    src/audio/PcmTransition.cpp
    src/audio/SourceClockEstimator.cpp
    src/audio/AudioPipeline.cpp
    src/codec/OpusCodec.cpp
    src/network/LoopbackTest.cpp
    src/network/PcmBroadcastServer.cpp
    src/network/TcpSocket.cpp
    src/network/UdpAudioServer.cpp
    src/network/UdpAudioClient.cpp
    src/platform/LocalIp.cpp
    src/platform/SystemVolume.cpp
    src/protocol/JitterBuffer.cpp
    src/protocol/AdaptiveUdpJitter.cpp
    src/protocol/PcmChunker.cpp
    src/protocol/Protocol.cpp
    src/storage/RecentDevices.cpp
    src/ui/ConsoleUi.cpp
)

target_include_directories(shareaudio_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/asio-src/include
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniaudio-src
)

target_compile_definitions(shareaudio_core
    PUBLIC
        ASIO_STANDALONE=1
        SHAREAUDIO_VERSION="${PROJECT_VERSION}"
        SHAREAUDIO_ENABLE_OPUS=$<BOOL:${SHAREAUDIO_ENABLE_OPUS}>
        SHAREAUDIO_ENABLE_MINIAUDIO=$<BOOL:${SHAREAUDIO_ENABLE_MINIAUDIO}>
        SHAREAUDIO_ENABLE_CONSOLE_UI=$<BOOL:${SHAREAUDIO_ENABLE_CONSOLE_UI}>
        SHAREAUDIO_ENABLE_DESKTOP_UI=$<BOOL:${SHAREAUDIO_ENABLE_DESKTOP_UI}>
)

if(MSVC)
    target_compile_options(shareaudio_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(shareaudio_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_link_libraries(shareaudio_core PUBLIC ws2_32 mswsock ole32 uuid winmm avrt bcrypt)
    # Core imports standard libraries and networking on Windows
else()
    target_link_libraries(shareaudio_core PUBLIC dl m)
endif()

target_link_libraries(shareaudio_core PUBLIC Threads::Threads)

if(SHAREAUDIO_ENABLE_OPUS)
    include(FetchContent)
    FetchContent_Declare(
        opus
        GIT_REPOSITORY https://github.com/xiph/opus.git
        GIT_TAG v1.4
    )
    
    set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_EXTRA_DEBUG OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    
    FetchContent_GetProperties(opus)
    if(NOT opus_POPULATED)
        FetchContent_Populate(opus)
        add_subdirectory(${opus_SOURCE_DIR} ${opus_BINARY_DIR} EXCLUDE_FROM_ALL)
    endif()
    
    target_link_libraries(shareaudio_core PUBLIC opus)
    target_compile_definitions(shareaudio_core PUBLIC SHAREAUDIO_HAS_LIBOPUS=1)
else()
    target_compile_definitions(shareaudio_core PUBLIC SHAREAUDIO_HAS_LIBOPUS=0)
endif()

if(SHAREAUDIO_ENABLE_CONSOLE_UI)
    add_executable(shareaudio_cli src/main.cpp)
    target_link_libraries(shareaudio_cli PRIVATE shareaudio_core)
    if(WIN32 AND MINGW)
        target_link_options(shareaudio_cli PRIVATE -static-libgcc -static-libstdc++ -static)
    endif()
endif()

if(SHAREAUDIO_ENABLE_DESKTOP_UI)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    add_executable(shareaudio_gui
        src/gui/main.cpp
        src/gui/MainWindow.cpp
        src/gui/Theme.cpp
        third_party/nayuki-qrcodegen/qrcodegen.cpp
        resources.qrc
        resources.rc
    )
    set_target_properties(shareaudio_gui PROPERTIES AUTORCC ON)
    target_include_directories(shareaudio_gui PRIVATE third_party/nayuki-qrcodegen)
    target_link_libraries(shareaudio_gui PRIVATE shareaudio_core Qt6::Widgets)
    if(MINGW)
        target_link_options(shareaudio_gui PRIVATE -static-libgcc -static-libstdc++)
    endif()
    if(WIN32)
        set_target_properties(shareaudio_gui PROPERTIES WIN32_EXECUTABLE TRUE)
        target_link_libraries(shareaudio_gui PRIVATE Dwmapi)
    endif()
endif()

if(SHAREAUDIO_ENABLE_TESTS)
    enable_testing()
    add_executable(shareaudio_tests
        tests/main.cpp
        third_party/nayuki-qrcodegen/qrcodegen.cpp
    )
    target_include_directories(shareaudio_tests PRIVATE third_party/nayuki-qrcodegen)
    target_link_libraries(shareaudio_tests PRIVATE shareaudio_core)
    add_executable(shareaudio_udp_peer tests/udp_peer.cpp)
    target_link_libraries(shareaudio_udp_peer PRIVATE shareaudio_core)
    if(WIN32 AND MINGW)
        target_link_options(shareaudio_tests PRIVATE -static-libgcc -static-libstdc++ -static)
        target_link_options(shareaudio_udp_peer PRIVATE -static-libgcc -static-libstdc++ -static)
    endif()
    add_test(NAME shareaudio_tests COMMAND shareaudio_tests)
    set_tests_properties(shareaudio_tests PROPERTIES TIMEOUT 55)
endif()

# Install rules for portable release packaging
configure_file(cmake/ReleaseDestination.cmake.in "${CMAKE_CURRENT_BINARY_DIR}/ReleaseDestination.cmake" @ONLY)
install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/ReleaseDestination.cmake")
if(SHAREAUDIO_ENABLE_CONSOLE_UI)
    install(TARGETS shareaudio_cli DESTINATION .)
endif()

if(SHAREAUDIO_ENABLE_DESKTOP_UI)
    install(TARGETS shareaudio_gui DESTINATION .)
    if(WIN32)
        find_program(SHAREAUDIO_WINDEPLOYQT_EXECUTABLE
            NAMES windeployqt windeployqt.exe
            HINTS "${CMAKE_PREFIX_PATH}/bin"
            REQUIRED
        )
        install(CODE "
            execute_process(
                COMMAND \"${SHAREAUDIO_WINDEPLOYQT_EXECUTABLE}\"
                    \"\${CMAKE_INSTALL_PREFIX}/shareaudio_gui.exe\"
                    --compiler-runtime
                    --no-translations
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    --no-ffmpeg
                    --skip-plugin-types
                    sqldrivers,networkinformation
                RESULT_VARIABLE _shareaudio_windeployqt_result
            )
            if(NOT _shareaudio_windeployqt_result EQUAL 0)
                message(FATAL_ERROR \"windeployqt failed with exit code \${_shareaudio_windeployqt_result}\")
            endif()
        ")
    endif()
endif()

install(FILES shareaudio.cfg.example DESTINATION .)
if(SHAREAUDIO_ENABLE_CONSOLE_UI AND NOT CMAKE_CROSSCOMPILING)
    install(CODE "
        execute_process(COMMAND \"\${CMAKE_INSTALL_PREFIX}/$<TARGET_FILE_NAME:shareaudio_cli>\" help RESULT_VARIABLE _smoke_result)
        if(NOT _smoke_result EQUAL 0)
            message(FATAL_ERROR \"Installed CLI smoke check failed: \${_smoke_result}\")
        endif()
    ")
endif()
