# The app of phase 1: it tries out what the DAW needs from a computer, and plays projects through the engine.
juce_add_gui_app(daw-app
  PRODUCT_NAME "Homemade DAW Test"
  COMPANY_NAME "Homemade DAW"
  BUNDLE_ID "io.github.autocosm.daw.test"
  VERSION ${PROJECT_VERSION}
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "To record from a microphone or line input, and to measure how late sound comes back."
  HARDENED_RUNTIME_ENABLED FALSE)
target_sources(daw-app PRIVATE Audio.cpp Example.cpp Look.cpp Main.cpp Panels.cpp Timeline.cpp)
target_link_libraries(daw-app PRIVATE daw_engine daw_warnings)
target_compile_definitions(daw-app PRIVATE JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:daw-app,JUCE_PRODUCT_NAME>" JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:daw-app,JUCE_VERSION>")
