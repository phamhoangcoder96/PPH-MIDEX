cmake_minimum_required(VERSION 3.22)
project(HoangProducerMidi VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(HPM_COPY_AFTER_BUILD "Chép .vst3 vào thư mục VST3 hệ thống sau khi build (cần quyền Admin trên Windows)" OFF)
option(HPM_BUILD_STANDALONE "Build thêm bản Standalone để test" OFF)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(HPM_FORMATS VST3)
if(HPM_BUILD_STANDALONE)
    list(APPEND HPM_FORMATS Standalone)
endif()

# Tên file .vst3 dùng ASCII để FL Studio/Windows không gặp lỗi Unicode;
# tiêu đề tiếng Việt "HOÀNG PRODUCER MIDI" hiển thị trong giao diện plugin.
juce_add_plugin(HoangProducerMidi
    COMPANY_NAME "Hoang Producer"
    PLUGIN_MANUFACTURER_CODE Hpmd
    PLUGIN_CODE Hpm1
    FORMATS ${HPM_FORMATS}
    PRODUCT_NAME "HOANG PRODUCER MIDI"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD ${HPM_COPY_AFTER_BUILD})

target_sources(HoangProducerMidi PRIVATE
    Source/Dsp/Analysis.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PianoRoll.cpp)

target_compile_definitions(HoangProducerMidi PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_options(HoangProducerMidi PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(HoangProducerMidi
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)
