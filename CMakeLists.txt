cmake_minimum_required(VERSION 3.22)
project(ToneShelf VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(JUCE_PATH "" CACHE PATH "Local JUCE checkout (downloaded when empty)")
set(TS_REPO "MSGrishna/tone-shelf" CACHE STRING "GitHub repository the plugin updates from")
set(TS_UPDATE_URL "https://github.com/${TS_REPO}/releases/latest/download/" CACHE STRING "Where update.json and the downloads are")
if(JUCE_PATH)
  add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 7.0.12 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

# Never change the name or the two codes: saved projects find the plugin by them.
juce_add_plugin(ToneShelf
  PRODUCT_NAME "Tone Shelf"
  COMPANY_NAME "Tone Shelf"
  BUNDLE_ID com.toneshelf.guitar
  PLUGIN_MANUFACTURER_CODE Tnsh
  PLUGIN_CODE Tshl
  FORMATS VST3 Standalone
  VST3_CATEGORIES Fx Distortion
  VST3_AUTO_MANIFEST FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(Sounds SOURCES presets/presets.json)
set(SOURCES Source/Artists.cpp Source/Library.cpp Source/Updater.cpp Source/Processor.cpp Source/Editor.cpp)
set(DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=1 JUCE_LOAD_CURL_SYMBOLS_LAZILY=1 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_JACK=1 JUCE_ALSA=1 # JACK is found at run time; PipeWire provides it on Fedora
  TS_VERSION="${PROJECT_VERSION}" TS_REPO="${TS_REPO}" TS_UPDATE_URL="${TS_UPDATE_URL}")
set(LIBS Sounds juce::juce_audio_utils juce::juce_cryptography)

target_sources(ToneShelf PRIVATE ${SOURCES})
target_compile_definitions(ToneShelf PUBLIC ${DEFS})
target_link_libraries(ToneShelf PRIVATE ${LIBS} PUBLIC juce::juce_recommended_config_flags)
foreach(t ToneShelf_VST3 ToneShelf_Standalone)
  target_link_options(${t} PRIVATE -static-libstdc++ -static-libgcc)
endforeach()

juce_add_console_app(tests)
target_sources(tests PRIVATE tests/tests.cpp ${SOURCES})
target_include_directories(tests PRIVATE Source)
target_compile_definitions(tests PRIVATE ${DEFS} JucePlugin_Name="Tone Shelf" JUCE_MODAL_LOOPS_PERMITTED=1 TS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tests PRIVATE ${LIBS} juce::juce_recommended_config_flags)
set_target_properties(tests PROPERTIES EXCLUDE_FROM_ALL TRUE)
