cmake_minimum_required(VERSION 3.22)

project(TinyASRDesktop VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(WIN32)
    string(TOUPPER "${CMAKE_BUILD_TYPE}" TINYASR_BUILD_TYPE_UPPER)
    if(TINYASR_BUILD_TYPE_UPPER STREQUAL "DEBUG")
        message(FATAL_ERROR "Windows Debug is not supported; use Release with the Rust release static CRT")
    endif()
    if(CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_CONFIGURATION_TYPES "Release" CACHE STRING "Supported Windows configurations" FORCE)
    endif()
endif()
if(MSVC)
    # Rust is always built as a Release staticlib with +crt-static. Windows is
    # restricted to Release so C++/JUCE and Rust use the same static CRT.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
endif()

include(FetchContent)
include(CTest)
find_package(Threads REQUIRED)
find_program(CARGO_EXECUTABLE cargo REQUIRED)

if(WIN32)
    set(TINYASR_JUCE_URL "https://github.com/juce-framework/JUCE/releases/download/9.0.7/juce-9.0.7-windows.zip")
    set(TINYASR_JUCE_SHA256 "b3c26d6d036608d91e8bfd369ee462c88ff20896baef1350fec3d98ec36c8c1d")
else()
    set(TINYASR_JUCE_URL "https://github.com/juce-framework/JUCE/releases/download/9.0.7/juce-9.0.7-linux.zip")
    set(TINYASR_JUCE_SHA256 "f8f2f39c104f364e51a2e84eb66423e07cbb94bcf068a8b5c67aeb227108980b")
endif()

FetchContent_Declare(
    JUCE
    URL "${TINYASR_JUCE_URL}"
    URL_HASH "SHA256=${TINYASR_JUCE_SHA256}"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(JUCE)

if(WIN32)
    FetchContent_Declare(
        tinyasr_sqlite
        URL "https://sqlite.org/2025/sqlite-amalgamation-3510100.zip"
        URL_HASH "SHA256=84a85d6a1b920234349f01720912c12391a4f0cb5cb998087e641dee3ef8ef2e"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_GetProperties(tinyasr_sqlite)
    if(NOT tinyasr_sqlite_POPULATED)
        FetchContent_Populate(tinyasr_sqlite)
    endif()
    add_library(tinyasr_sqlite3 STATIC "${tinyasr_sqlite_SOURCE_DIR}/sqlite3.c")
    target_include_directories(tinyasr_sqlite3 PUBLIC "${tinyasr_sqlite_SOURCE_DIR}")
    target_compile_definitions(tinyasr_sqlite3 PUBLIC SQLITE_THREADSAFE=1 SQLITE_OMIT_LOAD_EXTENSION=1)
    add_library(SQLite::SQLite3 ALIAS tinyasr_sqlite3)
    set(TINYASR_SQLITE_VERSION "3.51.1 (pinned amalgamation)")
else()
    find_package(SQLite3 REQUIRED)
    set(TINYASR_SQLITE_VERSION "${SQLite3_VERSION}")
endif()

set(TINYASR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../tinyasr" CACHE PATH "TinyASR source directory")
set(TINYASR_LOCKFILE "${CMAKE_CURRENT_SOURCE_DIR}/../patches/tinyasr-Cargo.lock")
set(TINYASR_CARGO_TARGET_DIR "${CMAKE_CURRENT_BINARY_DIR}/tinyasr-cargo")
set(TINYASR_CARGO_BUILD_ARGS build --locked --release --features c-api --target-dir "${TINYASR_CARGO_TARGET_DIR}")
if(WIN32)
    list(APPEND TINYASR_CARGO_BUILD_ARGS --target x86_64-pc-windows-msvc)
    set(TINYASR_STATIC_LIBRARY
        "${TINYASR_CARGO_TARGET_DIR}/x86_64-pc-windows-msvc/release/tinyasr.lib")
    set(TINYASR_CARGO_ENV "${CMAKE_COMMAND}" -E env "RUSTFLAGS=-C target-feature=+crt-static")
else()
    set(TINYASR_STATIC_LIBRARY "${TINYASR_CARGO_TARGET_DIR}/release/libtinyasr.a")
    set(TINYASR_CARGO_ENV "${CMAKE_COMMAND}" -E env)
endif()
file(GLOB_RECURSE TINYASR_RUST_SOURCES CONFIGURE_DEPENDS "${TINYASR_ROOT}/src/*.rs")

add_custom_command(
    OUTPUT "${TINYASR_STATIC_LIBRARY}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${TINYASR_LOCKFILE}" "${TINYASR_ROOT}/Cargo.lock"
    COMMAND ${TINYASR_CARGO_ENV} "${CARGO_EXECUTABLE}" ${TINYASR_CARGO_BUILD_ARGS}
    WORKING_DIRECTORY "${TINYASR_ROOT}"
    DEPENDS
        "${TINYASR_ROOT}/Cargo.toml"
        "${TINYASR_LOCKFILE}"
        ${TINYASR_RUST_SOURCES}
    COMMENT "Building TinyASR C API (static, release)"
    VERBATIM
)
add_custom_target(tinyasr_native DEPENDS "${TINYASR_STATIC_LIBRARY}")

add_library(tinyasr_static STATIC IMPORTED GLOBAL)
set_target_properties(tinyasr_static PROPERTIES
    IMPORTED_LOCATION "${TINYASR_STATIC_LIBRARY}"
    IMPORTED_LOCATION_RELEASE "${TINYASR_STATIC_LIBRARY}"
    MAP_IMPORTED_CONFIG_DEBUG Release
    MAP_IMPORTED_CONFIG_RELWITHDEBINFO Release
    MAP_IMPORTED_CONFIG_MINSIZEREL Release
)
add_dependencies(tinyasr_static tinyasr_native)

add_library(tinyasr_desktop_asr STATIC
    src/asr/AsrJson.cpp
    src/asr/AsrModel.cpp
    src/asr/AsrTypes.cpp
    src/asr/FileTranscription.cpp
    src/asr/FileTranscriptionRunner.cpp
    src/asr/LanguageIdentifier.cpp
    src/asr/ResourceResolver.cpp
    src/asr/ResultFormatting.cpp
    src/asr/StreamingSession.cpp
    src/asr/StreamingResultAccumulator.cpp
    src/asr/TranscriptionWorker.cpp
    src/audio/AudioDecoder.cpp
    src/audio/MicrophoneTranscriber.cpp
    src/audio/Process.cpp
    src/history/HistoryStore.cpp
    src/settings/SettingsStore.cpp
)
if(WIN32)
    target_sources(tinyasr_desktop_asr PRIVATE src/audio/ProcessWindows.cpp)
else()
    target_sources(tinyasr_desktop_asr PRIVATE src/audio/ProcessPosix.cpp)
endif()
target_include_directories(tinyasr_desktop_asr
    PUBLIC
        src
        "${TINYASR_ROOT}/include"
)
target_compile_definitions(tinyasr_desktop_asr
    PUBLIC
        JUCE_USE_CURL=0
        JUCE_JACK=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
)
target_compile_options(tinyasr_desktop_asr PUBLIC $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(tinyasr_desktop_asr
    PUBLIC
        juce::juce_core
        juce::juce_data_structures
        juce::juce_audio_devices
    PRIVATE
        tinyasr_static
        SQLite::SQLite3
        Threads::Threads
)
if(WIN32)
    target_link_libraries(tinyasr_static INTERFACE advapi32 bcrypt dbghelp ntdll userenv ws2_32)
else()
    target_link_libraries(tinyasr_desktop_asr PRIVATE ${CMAKE_DL_LIBS} m)
endif()

set(TINYASR_GUI_OPTIONS)
if(WIN32)
    list(APPEND TINYASR_GUI_OPTIONS ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icon.svg")
endif()
juce_add_gui_app(TinyASRDesktop
    PRODUCT_NAME "TinyASR Desktop"
    BUNDLE_ID "org.tinyasr.Desktop"
    COMPANY_NAME "TinyASR"
    COMPANY_COPYRIGHT "Copyright (c) TinyASR Desktop contributors"
    MICROPHONE_PERMISSION_TEXT "TinyASR Desktop needs microphone access for local speech recognition"
    NEEDS_MICROPHONE_ACCESS TRUE
    ${TINYASR_GUI_OPTIONS}
)

juce_generate_juce_header(TinyASRDesktop)

target_sources(TinyASRDesktop
    PRIVATE
        src/app/Main.cpp
        src/app/MainComponent.cpp
        src/ui/FilePage.cpp
        src/ui/HistoryPage.cpp
        src/ui/MicrophonePage.cpp
        src/ui/PlaceholderPage.cpp
        src/ui/ResultView.cpp
        src/ui/SettingsPage.cpp
)

target_include_directories(TinyASRDesktop PRIVATE src)

target_compile_definitions(TinyASRDesktop
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:TinyASRDesktop,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:TinyASRDesktop,JUCE_VERSION>"
)

target_link_libraries(TinyASRDesktop
    PRIVATE
        tinyasr_desktop_asr
        juce::juce_audio_utils
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

function(tinyasr_add_test_executable target source)
    add_executable(${target} ${source} tests/TestUtilities.cpp)
    target_compile_definitions(${target} PRIVATE JUCE_STRICT_REFCOUNTEDPOINTER=1)
    target_link_libraries(${target}
        PRIVATE
            tinyasr_desktop_asr
            SQLite::SQLite3
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
    if(WIN32)
        target_link_libraries(${target} PRIVATE shell32)
    endif()
endfunction()

tinyasr_add_test_executable(TinyASRUnitTests tests/UnitTests.cpp)
tinyasr_add_test_executable(TinyASRMediaSmoke tests/MediaSmoke.cpp)
tinyasr_add_test_executable(TinyASRAsrSmoke tests/AsrSmoke.cpp)
tinyasr_add_test_executable(TinyASRStreamingSmoke tests/StreamingSmoke.cpp)
tinyasr_add_test_executable(TinyASRWorkerLifecycleSmoke tests/WorkerLifecycleSmoke.cpp)
tinyasr_add_test_executable(TinyASRHistorySmoke tests/HistorySmoke.cpp)
tinyasr_add_test_executable(TinyASRSettingsSmoke tests/SettingsSmoke.cpp)
if(WIN32)
    add_executable(TinyASRFakeProcess tests/FakeProcess.cpp)
    target_compile_definitions(TinyASRMediaSmoke PRIVATE
        TINYASR_FAKE_PROCESS_PATH="$<TARGET_FILE:TinyASRFakeProcess>")
endif()

set(TINYASR_TEST_RUSSIAN "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/russian.wav" CACHE FILEPATH "Russian speech WAV used by integration tests")
set(TINYASR_TEST_ENGLISH "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/english.wav" CACHE FILEPATH "English speech WAV used by integration tests")
set(TINYASR_TEST_RUSSIAN_TEXT "достопримечательности" CACHE STRING "Expected substring in the Russian test sample")
set(TINYASR_TEST_ENGLISH_TEXT "surprised" CACHE STRING "Expected substring in the English test sample")

if(BUILD_TESTING)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Testing")

    add_test(NAME unit.core COMMAND TinyASRUnitTests)
    add_test(NAME unit.history
        COMMAND TinyASRHistorySmoke "${CMAKE_CURRENT_BINARY_DIR}/Testing/history-smoke.sqlite3")
    add_test(NAME unit.settings COMMAND TinyASRSettingsSmoke)
    set_tests_properties(unit.settings PROPERTIES
        ENVIRONMENT "TINYASR_SETTINGS_FILE=${CMAKE_CURRENT_BINARY_DIR}/Testing/settings-smoke.properties")
    add_test(NAME integration.media
        COMMAND TinyASRMediaSmoke "${CMAKE_CURRENT_BINARY_DIR}/Testing/media-smoke")

    set_tests_properties(unit.core unit.history unit.settings PROPERTIES
        LABELS "unit"
        TIMEOUT 30)
    set_tests_properties(integration.media PROPERTIES
        LABELS "integration;media"
        TIMEOUT 60)

    if(TINYASR_TEST_RUSSIAN AND TINYASR_TEST_ENGLISH)
        if(WIN32)
            find_program(TINYASR_POWERSHELL_EXECUTABLE NAMES pwsh powershell REQUIRED)
            add_test(NAME integration.speech
                COMMAND "${TINYASR_POWERSHELL_EXECUTABLE}" -NoProfile -ExecutionPolicy Bypass
                    -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/IntegrationTests.ps1"
                    -BuildDir "${CMAKE_CURRENT_BINARY_DIR}"
                    -Configuration "$<CONFIG>"
                    -Russian "${TINYASR_TEST_RUSSIAN}"
                    -English "${TINYASR_TEST_ENGLISH}"
                    -WorkDir "${CMAKE_CURRENT_BINARY_DIR}/Testing/speech-integration"
                    -RussianText "${TINYASR_TEST_RUSSIAN_TEXT}"
                    -EnglishText "${TINYASR_TEST_ENGLISH_TEXT}")
        else()
            add_test(NAME integration.speech
                COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/IntegrationTests.sh"
                    "${CMAKE_CURRENT_BINARY_DIR}"
                    "${TINYASR_TEST_RUSSIAN}"
                    "${TINYASR_TEST_ENGLISH}"
                    "${CMAKE_CURRENT_BINARY_DIR}/Testing/speech-integration"
                    "${TINYASR_TEST_RUSSIAN_TEXT}"
                    "${TINYASR_TEST_ENGLISH_TEXT}")
        endif()
        set_tests_properties(integration.speech PROPERTIES
            LABELS "integration;speech;streaming;lifecycle"
            RUN_SERIAL TRUE
            TIMEOUT 360)
    else()
        message(STATUS "Speech integration test is disabled; set TINYASR_TEST_RUSSIAN and TINYASR_TEST_ENGLISH")
    endif()
endif()
