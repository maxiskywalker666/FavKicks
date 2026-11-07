#include "Theme.h"

#include "BinaryData.h"

namespace Theme
{
    const juce::Colour panel (0xffd4d2cb);
    const juce::Colour header (0xff2a2927);
    const juce::Colour headerText (0xfff2efe6);
    const juce::Colour headerSubText (0xffb9b5aa);
    const juce::Colour accent (0xffd9432b);
    const juce::Colour accentText (0xffffffff);
    const juce::Colour label (0xff2a2927);
    const juce::Colour value (0xff3d3b37);
    const juce::Colour section (0xff5a574f);
    const juce::Colour rule (0xffb3b0a7);

    const juce::Colour knobSkirt (0xffbdbab2);
    const juce::Colour knobCap (0xff1d1d1d);
    const juce::Colour knobPointer (0xfff2efe6);
    const juce::Colour knobTick (0xff6b6860);

    const juce::Colour keyRed (0xffd9432b);
    const juce::Colour keyOrange (0xffec8a2a);
    const juce::Colour keyYellow (0xffecc63a);
    const juce::Colour keyCream (0xffece5cf);
    const juce::Colour keyEdge (0xff8c8a84);
    const juce::Colour keyText (0xff1d1d1d);
    const juce::Colour ledOn (0xffe8241a);
    const juce::Colour ledOff (0xff8e8b84);

    const juce::Colour display (0xff141312);
    const juce::Colour displayText (0xffec8a2a);

    const juce::Colour well (0xff2a2927);
    const juce::Colour wellEdge (0xffb9b5aa);
    const juce::Colour wellText (0xffe8e4d9);

    namespace
    {
        juce::Typeface::Ptr loadTypeface (const char* data, int size)
        {
            return juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size));
        }

        // Created once, on first use.
        juce::Typeface::Ptr semiBoldTypeface()
        {
            static juce::Typeface::Ptr typeface = loadTypeface (BinaryData::BarlowCondensedSemiBold_ttf,
                                                                BinaryData::BarlowCondensedSemiBold_ttfSize);
            return typeface;
        }

        juce::Typeface::Ptr boldTypeface()
        {
            static juce::Typeface::Ptr typeface = loadTypeface (BinaryData::BarlowCondensedBold_ttf,
                                                                BinaryData::BarlowCondensedBold_ttfSize);
            return typeface;
        }

        juce::Typeface::Ptr monoTypeface()
        {
            static juce::Typeface::Ptr typeface = loadTypeface (BinaryData::IBMPlexMonoRegular_ttf,
                                                                BinaryData::IBMPlexMonoRegular_ttfSize);
            return typeface;
        }
    }

    juce::Font labelFont (float height)
    {
        return juce::Font (juce::FontOptions (semiBoldTypeface()).withHeight (height));
    }

    juce::Font boldFont (float height)
    {
        return juce::Font (juce::FontOptions (boldTypeface()).withHeight (height));
    }

    juce::Font monoFont (float height)
    {
        return juce::Font (juce::FontOptions (monoTypeface()).withHeight (height));
    }
}
