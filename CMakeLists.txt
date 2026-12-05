cmake_minimum_required(VERSION 3.22)

# ---- Apple: Universal binary (Apple Silicon + Intel), runs on macOS 10.13 and later ------------
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
option(PRISM_UNIVERSAL "Build a Universal (arm64 + x86_64) binary on macOS" ON)
if(APPLE AND PRISM_UNIVERSAL AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

project(PrismEQ VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(PRISM_BUILD_TESTS "Build the DSP test-suite" ON)
option(PRISM_BUILD_PLUGIN "Build the plugin" ON)
set(PRISM_JUCE_PATH "" CACHE PATH "Use a local JUCE checkout instead of downloading it")
set(PRISM_AAX_SDK_PATH "" CACHE PATH "Path to the Avid AAX SDK (enables the AAX format)")

# ---- JUCE 8 ----------------------------------------------------------------------------------
if(PRISM_JUCE_PATH)
    add_subdirectory(${PRISM_JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(PRISM_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PRISM_FORMATS AU)
endif()
if(PRISM_AAX_SDK_PATH)
    juce_set_aax_sdk_path(${PRISM_AAX_SDK_PATH})
    list(APPEND PRISM_FORMATS AAX)
endif()

# ---- DSP sources (shared by the plugin and the tests) ---------------------------------------
set(PRISM_DSP_SOURCES
    Source/dsp/FirStage.cpp
    Source/dsp/HushEngine.cpp
    Source/dsp/FilterDesign.cpp
    Source/dsp/EqEngine.cpp)

# ---- Plugin ----------------------------------------------------------------------------------
if(PRISM_BUILD_PLUGIN)
juce_add_plugin(PrismEQ
    PRODUCT_NAME "Prism EQ"
    COMPANY_NAME "Dead Gold Plugins"
    COMPANY_WEBSITE "https://deadgoldplugins.com"
    BUNDLE_ID com.deadgoldplugins.prismeq
    PLUGIN_MANUFACTURER_CODE Dgld
    PLUGIN_CODE Prsm
    FORMATS ${PRISM_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    AAX_CATEGORY AAX_ePlugInCategory_EQ
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Prism EQ Standalone processes live audio input."
    HARDENED_RUNTIME_ENABLED TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(PrismEQ PRIVATE
    ${PRISM_DSP_SOURCES}
    Source/Parameters.cpp
    Source/Presets.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/ui/LookAndFeel.cpp
    Source/ui/CurveView.cpp
    Source/ui/BandPanel.cpp
    Source/ui/Panels.cpp
    Source/assist/SmartAssist.cpp)

target_include_directories(PrismEQ PRIVATE Source)
if(NOT MSVC)
    # exact float comparison is used deliberately for parameter change detection
    target_compile_options(PrismEQ PRIVATE -Wno-float-equal)
endif()
target_compile_definitions(PrismEQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(PrismEQ
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endif()

# ---- Tests -----------------------------------------------------------------------------------
if(PRISM_BUILD_TESTS)
    juce_add_console_app(PrismTests PRODUCT_NAME "PrismTests")
    target_sources(PrismTests PRIVATE tests/DspTests.cpp Source/assist/SmartAssist.cpp ${PRISM_DSP_SOURCES})
    target_include_directories(PrismTests PRIVATE Source)
    target_compile_definitions(PrismTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(PrismTests PRIVATE juce::juce_dsp juce::juce_recommended_config_flags)
    enable_testing()
    add_test(NAME PrismDSP COMMAND PrismTests)
endif()
