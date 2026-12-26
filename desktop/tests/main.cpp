/* daw-tests [engine|reference]: all tests, or those of one group. */
#include <juce_core/juce_core.h>

#include <iostream>

int main (int argc, char* argv[]) {
  struct Runner : juce::UnitTestRunner { void logMessage (const juce::String& m) override { std::cout << m << std::endl; } } runner;
  runner.setAssertOnFailure (false);
  if (argc > 1) runner.runTestsInCategory (argv[1]); else runner.runAllTests();
  int failed = 0;
  for (int i = 0; i < runner.getNumResults(); i++) failed += runner.getResult (i)->failures;
  std::cout << (failed ? juce::String (failed) + " failed" : juce::String ("All passed")) << " in " << runner.getNumResults() << " tests" << std::endl;
  return failed || ! runner.getNumResults() ? 1 : 0;
}
