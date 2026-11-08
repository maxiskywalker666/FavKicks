#include "NativeWindow.h"

// Other platforms: the system title bar stays as it is.
namespace NativeWindow
{
    void hideTitleBar (juce::Component&) {}
    void hideTitleBarButtons (juce::Component&) {}
    void toggleFullScreen (juce::Component&) {}
    bool beginWindowDrag (juce::Component&) { return false; }
}
