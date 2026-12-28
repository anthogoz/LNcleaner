cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Version minimale de macOS")
project(LNcleaner VERSION 0.5.0 LANGUAGES C CXX)
option(LNCLEANER_BUILD_PLUGIN "Compiler le plugin (necessite JUCE)" ON)
option(LNCLEANER_BUILD_CLAP "Compiler aussi le CLAP" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
add_library(lncleaner_warnings INTERFACE)
if(MSVC)
  target_compile_options(lncleaner_warnings INTERFACE /W4 /utf-8 /permissive-)
else()
  target_compile_options(lncleaner_warnings INTERFACE -Wall -Wextra)
endif()

add_library(lncleaner_dsp STATIC dsp/src/Engine.cpp)
target_include_directories(lncleaner_dsp PUBLIC dsp/include)
target_link_libraries(lncleaner_dsp PRIVATE lncleaner_warnings)

add_executable(lncleaner-cli tools/cli.cpp)
target_link_libraries(lncleaner-cli PRIVATE lncleaner_dsp lncleaner_warnings)
add_executable(lncleaner-separate bench/Separate.cpp)
target_link_libraries(lncleaner-separate PRIVATE lncleaner_dsp lncleaner_warnings)

enable_testing()
add_executable(lncleaner-tests tests/tests.cpp)
target_link_libraries(lncleaner-tests PRIVATE lncleaner_dsp lncleaner_warnings)
foreach(suite transparent blocks realtime noise pumping stereo silence robustness cpu)
  add_test(NAME ${suite} COMMAND lncleaner-tests ${suite})
  set_tests_properties(${suite} PROPERTIES TIMEOUT 120)
endforeach()
set_tests_properties(cpu PROPERTIES RUN_SERIAL TRUE)   # mesure de temps : jamais en concurrence

if(LNCLEANER_BUILD_PLUGIN)
  include(FetchContent)
  # JUCE 9.0.7, epingle par empreinte. Copie locale : -DFETCHCONTENT_SOURCE_DIR_JUCE=chemin
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a)
  FetchContent_MakeAvailable(JUCE)
  if(LNCLEANER_BUILD_CLAP)
    # Branche principale epinglee : la derniere etiquette (0.26.0, 2022) est anterieure a CLAP 1.0.
    FetchContent_Declare(clap-juce-extensions
      GIT_REPOSITORY https://github.com/free-audio/clap-juce-extensions.git
      GIT_TAG b37119e4ddf7da3cc386370ae51831c6b37c0333)
    FetchContent_MakeAvailable(clap-juce-extensions)
  endif()

  set(LNCLEANER_FORMATS VST3 Standalone)
  if(APPLE)
    list(APPEND LNCLEANER_FORMATS AU)
  endif()
  if(UNIX AND NOT APPLE)
    set(LNCLEANER_LV2_DEFAULT ON)
  else()
    set(LNCLEANER_LV2_DEFAULT OFF)
  endif()
  option(LNCLEANER_BUILD_LV2 "Compiler aussi le LV2" ${LNCLEANER_LV2_DEFAULT})
  if(LNCLEANER_BUILD_LV2)
    list(APPEND LNCLEANER_FORMATS LV2)
  endif()

  juce_add_plugin(LNcleaner
    PRODUCT_NAME "LNcleaner"
    COMPANY_NAME "Lnkhey"
    BUNDLE_ID com.lnkhey.lncleaner
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/plugin/icon.png"
    # Ces deux codes forment l'identifiant du plugin : les changer casserait les projets existants.
    PLUGIN_MANUFACTURER_CODE Lntu
    PLUGIN_CODE Lnc1
    FORMATS ${LNCLEANER_FORMATS}
    VST3_CATEGORIES Fx Restoration
    AU_MAIN_TYPE kAudioUnitType_Effect
    LV2URI "urn:lnkhey:lncleaner"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "LNcleaner needs the microphone to clean your voice."
    COPY_PLUGIN_AFTER_BUILD FALSE)
  juce_add_binary_data(lncleaner_assets SOURCES plugin/fonts/Inter-Medium.ttf plugin/fonts/Inter-SemiBold.ttf)
  target_sources(LNcleaner PRIVATE plugin/PluginProcessor.cpp plugin/PluginEditor.cpp plugin/Theme.cpp)
  target_compile_definitions(LNcleaner PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_ASIO=$<BOOL:${WIN32}>              # en-tetes fournis par JUCE, licence GPLv3
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
    JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(LNcleaner
    PRIVATE lncleaner_dsp lncleaner_assets juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
  set(LNCLEANER_STANDALONE_SOURCES plugin/AudioHost.cpp plugin/AudioSettings.cpp)
  target_sources(LNcleaner_Standalone PRIVATE plugin/Standalone.cpp ${LNCLEANER_STANDALONE_SOURCES})
  if(LNCLEANER_BUILD_CLAP)
    clap_juce_extensions_plugin(TARGET LNcleaner
      CLAP_ID "com.lnkhey.lncleaner"
      CLAP_FEATURES audio-effect restoration mono stereo)
  endif()

  juce_add_console_app(lncleaner-plugin-tests PRODUCT_NAME "lncleaner-plugin-tests")
  target_sources(lncleaner-plugin-tests PRIVATE tests/plugin_tests.cpp ${LNCLEANER_STANDALONE_SOURCES})
  target_include_directories(lncleaner-plugin-tests PRIVATE plugin)
  target_compile_definitions(lncleaner-plugin-tests PRIVATE LNCLEANER_PROJECTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/projects")
  target_link_libraries(lncleaner-plugin-tests PRIVATE LNcleaner lncleaner_dsp juce::juce_audio_utils)
  add_test(NAME plugin COMMAND lncleaner-plugin-tests)
  set_tests_properties(plugin PROPERTIES TIMEOUT 120)
endif()
