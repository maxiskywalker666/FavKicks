#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Platform bits JUCE does not expose (same as LePlayer). Only macOS is implemented;
// elsewhere these do nothing, so the calling code stays the same everywhere.
namespace NativeWindow
{
    // Hides the system title bar and its buttons while keeping a native window:
    // rounded corners, shadow and full screen still work.
    void hideTitleBar (juce::Component& windowComponent);

    // Hides only the three system buttons. AppKit brings them back whenever the
    // window's style mask changes, so this has to run again after such changes.
    void hideTitleBarButtons (juce::Component& windowComponent);

    // What the green button does: enter or leave the full screen space.
    void toggleFullScreen (juce::Component& windowComponent);

    // Hands the current mouse-down to the system so it runs the window drag itself.
    // Returns false where that is not available (the caller then drags with JUCE).
    bool beginWindowDrag (juce::Component& windowComponent);
}
