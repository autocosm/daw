# The app. Its typeface may be part of an app but not of a repository, so it is downloaded here. Without it the app uses the computer's own.
option(DAW_FONT "Download the typeface Excon for the app" ON)
juce_add_gui_app(daw-app
  PRODUCT_NAME "Homemade DAW"
  COMPANY_NAME "Homemade DAW"
  BUNDLE_ID "io.github.autocosm.daw"
  VERSION ${PROJECT_VERSION}
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "To record from a microphone or line input."
  HARDENED_RUNTIME_ENABLED FALSE)
target_sources(daw-app PRIVATE Audio.cpp Beat.cpp Controls.cpp Effects.cpp Example.cpp Exporting.cpp Keybed.cpp Main.cpp Mixer.cpp Moves.cpp Panel.cpp PianoRoll.cpp PlayView.cpp Picture.cpp PictureBands.cpp PictureBleed.cpp PictureEnvelope.cpp PictureMotion.cpp PictureSpace.cpp PictureDistortion.cpp PicturePhase.cpp PictureWidth.cpp PictureSound.cpp PictureStrings.cpp PictureSampler.cpp PatchBay.cpp Field.cpp MixView.cpp Synths.cpp PictureEq.cpp Pictures.cpp Ribbons.cpp Routing.cpp Settings.cpp Sheets.cpp Commands.cpp Shell.cpp Frozen.cpp Load.cpp Sound.cpp Theme.cpp Tools.cpp Tracks.cpp Trial.cpp)
juce_add_binary_data(daw_demos NAMESPACE DawDemos HEADER_NAME DawDemos.h SOURCES ../../shared/demos/demos.json ../../shared/demos/sodium.zip ../../shared/demos/lanterns.zip ../../shared/demos/tide.zip ../../shared/demos/snap.zip)
target_link_libraries(daw-app PRIVATE daw_edit daw_demos daw_warnings)
target_compile_definitions(daw-app PRIVATE JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:daw-app,JUCE_PRODUCT_NAME>" JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:daw-app,JUCE_VERSION>")

set(DAW_FONT_PLACE "${CMAKE_BINARY_DIR}/excon")
set(DAW_FONT_FILES "${DAW_FONT_PLACE}/Excon_Complete/Fonts/OTF/Excon-Regular.otf" "${DAW_FONT_PLACE}/Excon_Complete/Fonts/OTF/Excon-Medium.otf" "${DAW_FONT_PLACE}/Excon_Complete/Fonts/OTF/Excon-Bold.otf")
list(GET DAW_FONT_FILES 2 DAW_FONT_LAST)
if(DAW_FONT AND NOT EXISTS "${DAW_FONT_LAST}")
  file(DOWNLOAD https://api.fontshare.com/v2/fonts/download/excon "${DAW_FONT_PLACE}/excon.zip" STATUS DAW_FONT_STATUS TIMEOUT 60)
  list(GET DAW_FONT_STATUS 0 DAW_FONT_WRONG)
  if(NOT DAW_FONT_WRONG)
    execute_process(COMMAND ${CMAKE_COMMAND} -E tar xf excon.zip WORKING_DIRECTORY "${DAW_FONT_PLACE}" OUTPUT_QUIET ERROR_QUIET)
  endif()
endif()
if(DAW_FONT AND EXISTS "${DAW_FONT_LAST}")
  juce_add_binary_data(daw_fonts NAMESPACE DawFonts HEADER_NAME DawFonts.h SOURCES ${DAW_FONT_FILES})
  target_link_libraries(daw-app PRIVATE daw_fonts)
  target_compile_definitions(daw-app PRIVATE DAW_EXCON=1)
else()
  message(STATUS "The app will use the computer's own typeface, since Excon could not be downloaded.")
  target_compile_definitions(daw-app PRIVATE DAW_EXCON=0)
endif()
