cmake_minimum_required(VERSION 3.22)

project(PlotTwist VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED JUCE_PATH)
    message(STATUS "PlotTwist: using vendored JUCE at ${JUCE_PATH}")
    add_subdirectory(${JUCE_PATH} juce_build)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(PLOTTWIST_FORMATS VST3 AU Standalone)
if(APPLE OR WIN32)
    list(APPEND PLOTTWIST_FORMATS AAX)
endif()

juce_add_plugin(PlotTwist
    COMPANY_NAME                "ZandersAudio"
    BUNDLE_ID                   com.zandersaudio.plottwist
    PLUGIN_MANUFACTURER_CODE    Zand
    PLUGIN_CODE                 Pltw
    FORMATS                     ${PLOTTWIST_FORMATS}
    PRODUCT_NAME                "ZandersPlotTwist"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Generator
    AU_MAIN_TYPE                kAudioUnitType_MIDIProcessor
    AAX_IDENTIFIER              com.zandersaudio.plottwist
    AAX_CATEGORY                AAX_ePlugInCategory_SWGenerators
    DISABLE_AAX_MULTI_MONO      TRUE)

juce_generate_juce_header(PlotTwist)

set(PLOTTWIST_APP_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Zanders/ZandersTheme.cpp
    Source/Zanders/ZandersLookAndFeel.cpp)

target_sources(PlotTwist PRIVATE ${PLOTTWIST_APP_SOURCES})

target_compile_definitions(PlotTwist
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JucePlugin_AAXDisableAudioSuite=1)

target_link_libraries(PlotTwist
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

option(PLOTTWIST_BUILD_TESTS "Build the PlotTwist tests" ON)
option(PLOTTWIST_ENABLE_COVERAGE "Instrument the tests for gcov/llvm coverage" OFF)
option(PLOTTWIST_RT_SANITIZE "Build rt_check with clang RealtimeSanitizer (needs clang>=20)" OFF)
option(PLOTTWIST_BUILD_BENCH "Build the perf_bench micro-benchmark (fetches nanobench)" OFF)

function(plottwist_coverage target)
    if(PLOTTWIST_ENABLE_COVERAGE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE --coverage -O0 -g)
        target_link_options(${target} PRIVATE --coverage)
    endif()
endfunction()

if(PLOTTWIST_BUILD_TESTS)
    enable_testing()

    add_executable(PlotTwistEngineTests Tests/SurpriseEngineTests.cpp)
    target_include_directories(PlotTwistEngineTests PRIVATE Source)
    plottwist_coverage(PlotTwistEngineTests)
    add_test(NAME PlotTwistEngine COMMAND PlotTwistEngineTests)

    add_executable(PlotTwistVisualModelTests Tests/PianoRollModelTests.cpp)
    target_include_directories(PlotTwistVisualModelTests PRIVATE Source)
    plottwist_coverage(PlotTwistVisualModelTests)
    add_test(NAME PlotTwistVisualModel COMMAND PlotTwistVisualModelTests)

    juce_add_console_app(PlotTwistPluginTests PRODUCT_NAME "PlotTwistPluginTests")
    juce_generate_juce_header(PlotTwistPluginTests)
    target_sources(PlotTwistPluginTests PRIVATE Tests/PluginTests.cpp ${PLOTTWIST_APP_SOURCES})
    target_include_directories(PlotTwistPluginTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    target_compile_definitions(PlotTwistPluginTests PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="ZandersPlotTwist")
    target_link_libraries(PlotTwistPluginTests PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    plottwist_coverage(PlotTwistPluginTests)

    set(PLOTTWIST_GUI_TEST_LAUNCHER "")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_program(XVFB_RUN xvfb-run)
        if(XVFB_RUN)
            set(PLOTTWIST_GUI_TEST_LAUNCHER ${XVFB_RUN} -a)
        endif()
    endif()
    add_test(NAME PlotTwistPlugin COMMAND ${PLOTTWIST_GUI_TEST_LAUNCHER} $<TARGET_FILE:PlotTwistPluginTests>)
endif()

if(PLOTTWIST_RT_SANITIZE)
    juce_add_console_app(rt_check PRODUCT_NAME "rt_check")
    juce_generate_juce_header(rt_check)
    set_target_properties(rt_check PROPERTIES EXCLUDE_FROM_ALL TRUE)
    target_sources(rt_check PRIVATE Tests/rt_check.cpp ${PLOTTWIST_APP_SOURCES})
    target_include_directories(rt_check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
    target_compile_definitions(rt_check PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="ZandersPlotTwist"
        "PLOTTWIST_RT_NONBLOCKING=[[clang::nonblocking]]")
    target_compile_options(rt_check PRIVATE -fsanitize=realtime)
    target_link_options   (rt_check PRIVATE -fsanitize=realtime)
    target_link_libraries(rt_check PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()

if(PLOTTWIST_BUILD_BENCH)
    include(FetchContent)
    FetchContent_Declare(nanobench
        GIT_REPOSITORY https://github.com/martinus/nanobench.git
        GIT_TAG        v4.3.11
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(nanobench)

    juce_add_console_app(perf_bench PRODUCT_NAME "perf_bench")
    juce_generate_juce_header(perf_bench)
    set_target_properties(perf_bench PROPERTIES EXCLUDE_FROM_ALL TRUE)
    target_sources(perf_bench PRIVATE Tests/perf_bench.cpp ${PLOTTWIST_APP_SOURCES})
    target_include_directories(perf_bench PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
        ${nanobench_SOURCE_DIR}/src/include)
    target_compile_definitions(perf_bench PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JucePlugin_Name="ZandersPlotTwist")
    target_link_libraries(perf_bench PRIVATE
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
endif()
