# The app of phase 1, which tries out what the DAW needs from a computer. It shares the sound card with the real one.
juce_add_gui_app(daw-testapp
  PRODUCT_NAME "Homemade DAW Test"
  COMPANY_NAME "Homemade DAW"
  BUNDLE_ID "io.github.autocosm.daw.test"
  VERSION ${PROJECT_VERSION}
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "To record from a microphone or line input, and to measure how late sound comes back."
  HARDENED_RUNTIME_ENABLED FALSE)
target_sources(daw-testapp PRIVATE ../app/Audio.cpp ../app/Example.cpp Look.cpp Main.cpp Panels.cpp Timeline.cpp)
target_link_libraries(daw-testapp PRIVATE daw_engine daw_warnings)
target_compile_definitions(daw-testapp PRIVATE JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:daw-testapp,JUCE_PRODUCT_NAME>" JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:daw-testapp,JUCE_VERSION>")
