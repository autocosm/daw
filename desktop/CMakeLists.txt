cmake_minimum_required(VERSION 3.22)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW) # a download that changes is unpacked anew
endif()

# Read before `project`: Monterey is the oldest macOS, and a build for others runs on Intel and Apple processors.
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "The oldest macOS")
project(HomemadeDAW VERSION 0.4.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Release or Debug" FORCE)
endif()

# So that nothing has to be installed first on Windows.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(DAW_APP "Build the app, and not only the engine and daw-render" ON)
option(DAW_STRICT "Stop at every warning in our own code" OFF)

# ---------- what is not ours. All of it is downloaded, and stays out of the repository.
# To use a copy that is already there: -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
include(FetchContent)
FetchContent_Declare(JUCE URL https://github.com/juce-framework/JUCE/archive/ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a.tar.gz) # 9.0.7
FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)
FetchContent_MakeAvailable(JUCE json)
include(cmake/lame.cmake)

# JUCE once, for everything below. See "A note about creating static libraries" in its CMake guide.
add_library(daw_juce STATIC)
target_link_libraries(daw_juce
  PRIVATE juce::juce_audio_basics juce::juce_audio_formats juce::juce_core juce::juce_cryptography
    $<$<BOOL:${DAW_APP}>:juce::juce_audio_devices> $<$<BOOL:${DAW_APP}>:juce::juce_audio_utils> $<$<BOOL:${DAW_APP}>:juce::juce_gui_basics> $<$<BOOL:${DAW_APP}>:juce::juce_opengl>
  PUBLIC juce::juce_recommended_config_flags)
target_compile_definitions(daw_juce
  PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CDREADER=0 JUCE_USE_CDBURNER=0 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_OPUS=1 $<$<PLATFORM_ID:Linux>:JUCE_JACK=1>
    JUCE_STANDALONE_APPLICATION=1 JUCE_REPORT_APP_USAGE=0 JUCE_STRICT_REFCOUNTEDPOINTER=1 JUCE_VST3_CAN_REPLACE_VST2=0
  PRIVATE JUCE_USE_CURL=$<PLATFORM_ID:Linux> JUCE_LOAD_CURL_SYMBOLS_LAZILY=1 # Linux goes to the network with curl, which is only looked for when it is needed
  INTERFACE $<FILTER:$<TARGET_PROPERTY:daw_juce,COMPILE_DEFINITIONS>,EXCLUDE,CURL>)
target_include_directories(daw_juce SYSTEM INTERFACE $<TARGET_PROPERTY:daw_juce,INCLUDE_DIRECTORIES>)
set_target_properties(daw_juce PROPERTIES POSITION_INDEPENDENT_CODE ON)

# For our own code.
add_library(daw_warnings INTERFACE)
if(MSVC)
  target_compile_options(daw_warnings INTERFACE /utf-8 /W4 $<$<BOOL:${DAW_STRICT}>:/WX>)
else()
  target_compile_options(daw_warnings INTERFACE -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion $<$<BOOL:${DAW_STRICT}>:-Werror>)
endif()

# ---------- the engine
juce_add_binary_data(daw_data NAMESPACE DawData HEADER_NAME DawData.h SOURCES ../shared/catalog.json ../shared/originals.json)
set_target_properties(daw_data PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(daw_engine STATIC
  engine/audio/Blocks.cpp engine/audio/Fft.cpp engine/audio/Node.cpp engine/audio/Param.cpp
  engine/effects/Compressor.cpp engine/effects/Delay.cpp engine/effects/Distortion.cpp engine/effects/Effect.cpp engine/effects/Eq.cpp engine/effects/GainStage.cpp engine/effects/Graphic.cpp
  engine/effects/Compare.cpp engine/effects/Bleed.cpp engine/effects/BleedLearn.cpp engine/effects/Debleed.cpp engine/effects/Ducker.cpp engine/effects/Envelope.cpp engine/effects/Gate.cpp engine/effects/Hand.cpp engine/effects/Maximizer.cpp engine/effects/Modulation.cpp engine/effects/Multiband.cpp engine/effects/Parts.cpp engine/effects/Phase.cpp engine/effects/Reverb.cpp engine/effects/Ring.cpp engine/effects/Rotary.cpp
  engine/effects/Saturation.cpp engine/effects/Space.cpp engine/effects/Width.cpp
  engine/instruments/Additive.cpp engine/instruments/Cables.cpp engine/instruments/Calm.cpp engine/instruments/Dls.cpp engine/instruments/Drums.cpp engine/instruments/Instrument.cpp engine/instruments/Keys.cpp
  engine/instruments/Midi.cpp engine/instruments/Originals.cpp engine/instruments/Recordings.cpp engine/instruments/Sampler.cpp engine/instruments/StringModel.cpp engine/instruments/Strings.cpp engine/instruments/Synth.cpp engine/instruments/Tone.cpp engine/instruments/Waveform.cpp
  engine/Automation.cpp engine/Catalog.cpp engine/Crew.cpp engine/Curve.cpp engine/Graph.cpp engine/Hands.cpp engine/Kit.cpp engine/Lanes.cpp engine/Limiter.cpp engine/Loudness.cpp engine/Mp3Writer.cpp engine/Names.cpp engine/Notes.cpp engine/Player.cpp
  engine/Project.cpp engine/ProjectFile.cpp engine/Rack.cpp engine/Render.cpp engine/Route.cpp engine/Show.cpp engine/Sounds.cpp engine/WindowsDecoder.cpp engine/Still.cpp engine/Upgrade.cpp)
if(NOT MSVC)
  target_compile_options(daw_engine PUBLIC -ffp-contract=off) # no a * b + c in one step, which rounds once and not twice, and only where the compiler sees fit
endif()
target_link_libraries(daw_engine PUBLIC daw_juce nlohmann_json::nlohmann_json PRIVATE daw_data daw_lame daw_warnings)
if(WIN32)
  target_link_libraries(daw_engine PRIVATE mfuuid ole32) # the names of what Media Foundation knows; the rest of it is looked for while the app runs
endif()

# ---------- a project as it is edited, without any window
add_library(daw_edit STATIC edit/Bench.cpp edit/Blocks.cpp edit/Desk.cpp edit/Dial.cpp edit/Drums.cpp edit/Kits.cpp edit/Learn.cpp edit/Edits.cpp edit/Export.cpp edit/Fetch.cpp edit/Fields.cpp edit/Freeze.cpp edit/History.cpp edit/Import.cpp edit/Load.cpp edit/Meter.cpp edit/MidiFile.cpp edit/Moving.cpp edit/Pen.cpp edit/Patching.cpp edit/Placement.cpp edit/Pool.cpp edit/Roll.cpp edit/Routes.cpp edit/Song.cpp edit/Steering.cpp edit/Store.cpp edit/Stretches.cpp edit/Take.cpp edit/Touch.cpp)
target_link_libraries(daw_edit PUBLIC daw_engine PRIVATE daw_warnings)

add_executable(daw-render cli/main.cpp)
target_link_libraries(daw-render PRIVATE daw_edit daw_warnings)

# ---------- the app
if(DAW_APP)
  add_subdirectory(app)
  add_subdirectory(testapp)
endif()

# ---------- tests. Those that compare with Chrome need `node reference/record.js engine` first
enable_testing()
add_executable(daw-tests tests/main.cpp tests/BenchTests.cpp tests/BlockTests.cpp tests/DeskTests.cpp tests/DrumTests.cpp tests/EditTests.cpp tests/EngineTests.cpp tests/ExportTests.cpp tests/FetchTests.cpp tests/FreezeTests.cpp tests/KnobTests.cpp tests/LearnTests.cpp tests/LoadTests.cpp tests/MixTests.cpp tests/MovingTests.cpp tests/NoteTests.cpp tests/PatchTests.cpp tests/PlacementTests.cpp tests/ReferenceTests.cpp tests/SongTests.cpp)
target_link_libraries(daw-tests PRIVATE daw_edit daw_warnings)
target_compile_definitions(daw-tests PRIVATE DAW_REFERENCE="${CMAKE_CURRENT_SOURCE_DIR}/reference/out" DAW_TESTS="${CMAKE_CURRENT_SOURCE_DIR}/tests" DAW_SOUNDS="${CMAKE_CURRENT_SOURCE_DIR}/../shared/sounds" DAW_DEMOS="${CMAKE_CURRENT_SOURCE_DIR}/../shared/demos")
add_test(NAME edit COMMAND daw-tests edit)
add_test(NAME engine COMMAND daw-tests engine)
add_test(NAME reference COMMAND daw-tests reference)
