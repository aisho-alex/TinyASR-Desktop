cmake_minimum_required(VERSION 3.22)

project(TinyASRDesktop VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
include(CTest)
find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)
find_program(CARGO_EXECUTABLE cargo REQUIRED)

# JUCE 9.0.7, official Linux release archive.
FetchContent_Declare(
    JUCE
    URL "https://github.com/juce-framework/JUCE/releases/download/9.0.7/juce-9.0.7-linux.zip"
    URL_HASH "SHA256=f8f2f39c104f364e51a2e84eb66423e07cbb94bcf068a8b5c67aeb227108980b"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(JUCE)

set(TINYASR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../tinyasr" CACHE PATH "TinyASR source directory")
set(TINYASR_STATIC_LIBRARY "${TINYASR_ROOT}/target/release/libtinyasr.a")
file(GLOB TINYASR_RUST_SOURCES CONFIGURE_DEPENDS "${TINYASR_ROOT}/src/*.rs")

add_custom_command(
    OUTPUT "${TINYASR_STATIC_LIBRARY}"
    COMMAND "${CARGO_EXECUTABLE}" build --release --features c-api
    WORKING_DIRECTORY "${TINYASR_ROOT}"
    DEPENDS
        "${TINYASR_ROOT}/Cargo.toml"
        "${TINYASR_ROOT}/Cargo.lock"
        ${TINYASR_RUST_SOURCES}
    COMMENT "Building TinyASR C API (static, release)"
    VERBATIM
)
add_custom_target(tinyasr_native DEPENDS "${TINYASR_STATIC_LIBRARY}")

add_library(tinyasr_static STATIC IMPORTED GLOBAL)
set_target_properties(tinyasr_static PROPERTIES IMPORTED_LOCATION "${TINYASR_STATIC_LIBRARY}")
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
target_link_libraries(tinyasr_desktop_asr
    PUBLIC
        juce::juce_core
        juce::juce_data_structures
        juce::juce_audio_devices
    PRIVATE
        tinyasr_static
        SQLite::SQLite3
        Threads::Threads
        ${CMAKE_DL_LIBS}
        m
)

juce_add_gui_app(TinyASRDesktop
    PRODUCT_NAME "TinyASR Desktop"
    BUNDLE_ID "org.tinyasr.Desktop"
    NEEDS_MICROPHONE_ACCESS TRUE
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
    add_executable(${target} ${source})
    target_compile_definitions(${target} PRIVATE JUCE_STRICT_REFCOUNTEDPOINTER=1)
    target_link_libraries(${target}
        PRIVATE
            tinyasr_desktop_asr
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endfunction()

tinyasr_add_test_executable(TinyASRUnitTests tests/UnitTests.cpp)
tinyasr_add_test_executable(TinyASRMediaSmoke tests/MediaSmoke.cpp)
tinyasr_add_test_executable(TinyASRAsrSmoke tests/AsrSmoke.cpp)
tinyasr_add_test_executable(TinyASRStreamingSmoke tests/StreamingSmoke.cpp)
tinyasr_add_test_executable(TinyASRWorkerLifecycleSmoke tests/WorkerLifecycleSmoke.cpp)
tinyasr_add_test_executable(TinyASRHistorySmoke tests/HistorySmoke.cpp)
tinyasr_add_test_executable(TinyASRSettingsSmoke tests/SettingsSmoke.cpp)

set(TINYASR_TEST_RUSSIAN "" CACHE FILEPATH "Russian speech WAV used by opt-in integration tests")
set(TINYASR_TEST_ENGLISH "" CACHE FILEPATH "English speech WAV used by opt-in integration tests")
set(TINYASR_TEST_RUSSIAN_TEXT "достопримечательности" CACHE STRING "Expected substring in the Russian test sample")
set(TINYASR_TEST_ENGLISH_TEXT "authorization certificates" CACHE STRING "Expected substring in the English test sample")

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
        add_test(NAME integration.speech
            COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/IntegrationTests.sh"
                "${CMAKE_CURRENT_BINARY_DIR}"
                "${TINYASR_TEST_RUSSIAN}"
                "${TINYASR_TEST_ENGLISH}"
                "${CMAKE_CURRENT_BINARY_DIR}/Testing/speech-integration"
                "${TINYASR_TEST_RUSSIAN_TEXT}"
                "${TINYASR_TEST_ENGLISH_TEXT}")
        set_tests_properties(integration.speech PROPERTIES
            LABELS "integration;speech;streaming;lifecycle"
            RUN_SERIAL TRUE
            TIMEOUT 360)
    else()
        message(STATUS "Speech integration test is disabled; set TINYASR_TEST_RUSSIAN and TINYASR_TEST_ENGLISH")
    endif()
endif()
