cmake_minimum_required(VERSION 3.22)

project(StageSustainPedal VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build universal macOS binary" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment target" FORCE)
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(StageSustainPedal
    COMPANY_NAME "AdrielTech"
    BUNDLE_ID "com.adrieltech.stagesustainpedal"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Adrl
    PLUGIN_CODE StSp
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "Stage Sustain Pedal"
    AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
    VST3_CATEGORIES Fx Tools
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
    PLIST_TO_MERGE [[
        <plist version="1.0">
          <dict>
            <key>NSInputMonitoringUsageDescription</key>
            <string>Stage Sustain Pedal reads connected USB HID floor pedals and keyboards to trigger MIDI sustain (CC64).</string>
          </dict>
        </plist>
    ]]
    NEEDS_WEBVIEW2 TRUE
)

juce_add_binary_data(StageSustainWebUI
    SOURCES
        WebUI/index.html
        WebUI/styles.css
        WebUI/app.js
)

target_sources(StageSustainPedal
    PRIVATE
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
)

target_compile_definitions(StageSustainPedal
    PUBLIC
        JUCE_WEB_BROWSER=1
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(StageSustainPedal
    PRIVATE
        StageSustainWebUI
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(APPLE)
    if(TARGET StageSustainPedal_AU)
        set_target_properties(StageSustainPedal_AU PROPERTIES
            XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.adrieltech.stagesustainpedal.au"
        )
    endif()
    if(TARGET StageSustainPedal_VST3)
        set_target_properties(StageSustainPedal_VST3 PROPERTIES
            XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.adrieltech.stagesustainpedal.vst3"
        )
    endif()

    target_link_libraries(StageSustainPedal
        PRIVATE
            "-framework IOKit"
            "-framework CoreFoundation"
    )
endif()