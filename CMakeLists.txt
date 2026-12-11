cmake_minimum_required(VERSION 3.22)

project(VSTRunner VERSION 0.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Link the MSVC runtime statically so the shipped executable does not
# require the Visual C++ Redistributable to be installed.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(third_party/JUCE)

juce_add_gui_app(VSTRunner
    PRODUCT_NAME "VST Runner"
    COMPANY_NAME "VST Runner"
    BUNDLE_ID "com.vstrunner.app"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/VST Runner Icon.png"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE
    MICROPHONE_PERMISSION_ENABLED FALSE)

juce_generate_juce_header(VSTRunner)

juce_add_binary_data(VSTRunnerData SOURCES
    "VST Runner Icon.png"
    assets/fonts/Montserrat-Regular.ttf
    assets/fonts/Montserrat-SemiBold.ttf
    assets/fonts/Montserrat-Bold.ttf
    assets/fonts/OFL.txt)

target_sources(VSTRunner PRIVATE
    src/Main.cpp
    src/MainComponent.cpp
    src/Theme.cpp
    src/AppSettings.cpp
    src/AudioEngine.cpp
    src/PluginDatabase.cpp
    src/PluginScanner.cpp
    src/PluginSlot.cpp
    src/PluginWindow.cpp
    src/PluginChooser.cpp
    src/ChainPanel.cpp
    src/PlayMode.cpp
    src/ProcessMode.cpp
    src/SettingsDialog.cpp
    src/FileRenderer.cpp
    src/SelfTest.cpp)

target_compile_definitions(VSTRunner PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_ASIO=1
    JUCE_WASAPI=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_AU=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_APPLICATION_NAME_STRING="VST Runner"
    JUCE_APPLICATION_VERSION_STRING="0.1.1")

target_link_libraries(VSTRunner
    PRIVATE
        VSTRunnerData
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

set_target_properties(VSTRunner PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
