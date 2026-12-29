cmake_minimum_required(VERSION 3.22)

project(TinyASRDesktop VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# JUCE 9.0.7, official Linux release archive.
FetchContent_Declare(
    JUCE
    URL "https://github.com/juce-framework/JUCE/releases/download/9.0.7/juce-9.0.7-linux.zip"
    URL_HASH "SHA256=f8f2f39c104f364e51a2e84eb66423e07cbb94bcf068a8b5c67aeb227108980b"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(JUCE)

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
        src/ui/PlaceholderPage.cpp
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
        juce::juce_audio_utils
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
