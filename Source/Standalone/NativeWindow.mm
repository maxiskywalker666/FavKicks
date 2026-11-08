#include "NativeWindow.h"

#import <AppKit/AppKit.h>

namespace NativeWindow
{
    namespace
    {
        NSWindow* nsWindowFor (juce::Component& component)
        {
            if (auto* view = (NSView*) component.getWindowHandle())
                return [view window];

            return nil;
        }
    }

    void hideTitleBar (juce::Component& windowComponent)
    {
        if (auto* window = nsWindowFor (windowComponent))
        {
            // The content view grows to cover the title bar, which stays in place
            // but draws nothing. Everything else about the window stays native.
            window.styleMask |= NSWindowStyleMaskFullSizeContentView;
            window.titlebarAppearsTransparent = YES;
            window.titleVisibility = NSWindowTitleHidden;

            [[window standardWindowButton: NSWindowCloseButton] setHidden: YES];
            [[window standardWindowButton: NSWindowMiniaturizeButton] setHidden: YES];
            [[window standardWindowButton: NSWindowZoomButton] setHidden: YES];
        }
    }

    void hideTitleBarButtons (juce::Component& windowComponent)
    {
        if (auto* window = nsWindowFor (windowComponent))
            for (auto type : { NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton })
                if (NSButton* button = [window standardWindowButton: type]; button != nil && ! button.hidden)
                    button.hidden = YES;
    }

    void toggleFullScreen (juce::Component& windowComponent)
    {
        if (auto* window = nsWindowFor (windowComponent))
            [window toggleFullScreen: nil];
    }

    bool beginWindowDrag (juce::Component& windowComponent)
    {
        if (auto* window = nsWindowFor (windowComponent))
        {
            // [NSApp currentEvent] is the mouse-down JUCE is dispatching right now.
            // AppKit then runs the whole drag, so fast gestures stay glued to the pointer.
            if (NSEvent* event = [NSApp currentEvent])
            {
                [window performWindowDragWithEvent: event];
                return true;
            }
        }

        return false;
    }
}
