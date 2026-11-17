#pragma once

#include <JuceHeader.h>

/** Runs a headless instantiation/processing check for key plugins.
    Used by the hidden --selftest command line option.
*/
juce::String runPluginSelfTest();
