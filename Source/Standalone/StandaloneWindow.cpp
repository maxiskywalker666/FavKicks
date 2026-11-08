#include "StandaloneWindow.h"

#include "NativeWindow.h"
#include "../UI/FavKicksLookAndFeel.h"
#include "../UI/Theme.h"

//==============================================================================
StandaloneContent::StandaloneContent (juce::StandalonePluginHolder& pluginHolder)
    : holder (pluginHolder)
{
    addAndMakeVisible (windowControls);
    windowControls.onClose = [this]
    {
        if (onCloseRequested != nullptr)
            onCloseRequested();
    };
    windowControls.onMinimise = [this]
    {
        if (auto* peer = getPeer())
            peer->setMinimised (true);
    };
    windowControls.onZoom = [this]
    {
        if (auto* window = getTopLevelComponent())
            NativeWindow::toggleFullScreen (*window);
    };

    optionsButton.getProperties().set (kCompactButtonProperty, true);
    optionsButton.setColour (juce::TextButton::textColourOffId, Theme::headerText);
    optionsButton.setTriggeredOnMouseDown (true);
    optionsButton.onClick = [this] { showOptionsMenu(); };
    addAndMakeVisible (optionsButton);

    createEditor();

    // AppKit brings the system buttons back whenever the window's style mask changes
    // (it does when a dialog opens or closes): they are hidden again here.
    startTimerHz (4);
}

StandaloneContent::~StandaloneContent()
{
    stopTimer();
    deleteEditor();
}

void StandaloneContent::createEditor()
{
    if (holder.processor == nullptr)
        return;

    editor.reset (holder.processor->hasEditor() ? holder.processor->createEditorIfNeeded()
                                                : new juce::GenericAudioProcessorEditor (*holder.processor));
    if (editor == nullptr)
        return;

    addAndMakeVisible (*editor);
    editor->addComponentListener (this);
    fitToEditor();
}

void StandaloneContent::deleteEditor()
{
    if (editor == nullptr)
        return;

    editor->removeComponentListener (this);
    if (holder.processor != nullptr)
        holder.processor->editorBeingDeleted (editor.get());
    editor = nullptr;
}

void StandaloneContent::fitToEditor()
{
    if (editor == nullptr)
        return;

    setSize (editor->getWidth(), editor->getHeight() + kTitleHeight);

    // The window follows (its border is whatever the hidden title bar leaves).
    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
        window->setSize (getWidth(), getHeight() + window->getContentComponentBorder().getTopAndBottom());
}

void StandaloneContent::componentMovedOrResized (juce::Component& component, bool, bool wasResized)
{
    // The editor grows with the sequencer rows: the window follows.
    if (&component == editor.get() && wasResized && getHeight() != editor->getHeight() + kTitleHeight)
        fitToEditor();
}

void StandaloneContent::paint (juce::Graphics& g)
{
    // Same dark as the editor's header, so the strip and the header read as one bar
    g.setColour (Theme::header);
    g.fillRect (getLocalBounds().removeFromTop (kTitleHeight));
}

void StandaloneContent::resized()
{
    auto strip = getLocalBounds().removeFromTop (kTitleHeight);
    windowControls.setBounds (strip.getX() + 12, strip.getY(), WindowControls::idealWidth(), strip.getHeight());
    optionsButton.setBounds (strip.getRight() - 12 - 64, strip.getY() + 5, 64, strip.getHeight() - 10);

    if (editor != nullptr)
        editor->setTopLeftPosition (0, kTitleHeight);
}

void StandaloneContent::mouseDown (const juce::MouseEvent& e)
{
    // Dragging the title strip moves the window, as the title bar used to. The system
    // takes the drag when it can; JUCE's dragger is the fallback.
    usingFallbackDrag = false;
    if (e.eventComponent != this || e.y >= kTitleHeight)
        return;

    if (auto* window = getTopLevelComponent())
    {
        if (! NativeWindow::beginWindowDrag (*window))
        {
            usingFallbackDrag = true;
            windowDragger.startDraggingComponent (window, e.getEventRelativeTo (window));
        }
    }
}

void StandaloneContent::mouseDrag (const juce::MouseEvent& e)
{
    if (usingFallbackDrag)
        if (auto* window = getTopLevelComponent())
            windowDragger.dragComponent (window, e.getEventRelativeTo (window), nullptr);
}

void StandaloneContent::timerCallback()
{
    if (auto* window = getTopLevelComponent())
        NativeWindow::hideTitleBarButtons (*window);
}

void StandaloneContent::showOptionsMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("Audio/MIDI Settings...", [this] { holder.showAudioSettingsDialog(); });
    menu.addSeparator();
    menu.addItem ("Save current state...", [this] { holder.askUserToSaveState(); });
    menu.addItem ("Load a saved state...", [this] { holder.askUserToLoadState(); });
    menu.addSeparator();
    menu.addItem ("Reset to default state", [this] { resetToDefaultState(); });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (optionsButton));
}

void StandaloneContent::resetToDefaultState()
{
    holder.stopPlaying();
    deleteEditor();
    holder.deletePlugin();

    if (auto* props = holder.settings.get())
        props->removeValue ("filterState");

    holder.createPlugin();
    createEditor();
    resized();
    holder.startPlaying();
}

//==============================================================================
StandaloneWindow::StandaloneWindow (const juce::String& title, juce::StandalonePluginHolder& pluginHolder)
    : juce::DocumentWindow (title, Theme::header, juce::DocumentWindow::allButtons),
      holder (pluginHolder)
{
    setUsingNativeTitleBar (true);

    auto* content = new StandaloneContent (holder);
    content->onCloseRequested = [this] { closeButtonPressed(); };
    setContentOwned (content, true);
    setResizable (false, false);

    // Last position, or centred
    const int x = holder.settings != nullptr ? holder.settings->getIntValue ("windowX", -100) : -100;
    const int y = holder.settings != nullptr ? holder.settings->getIntValue ("windowY", -100) : -100;
    if (x != -100 && y != -100)
        setTopLeftPosition (x, y);
    else
        centreWithSize (getWidth(), getHeight());

    setVisible (true);

    // Native window, but its title bar draws nothing: the title strip takes over.
    // The content view now covers the old title bar: size the window to the content again.
    NativeWindow::hideTitleBar (*this);
    if (auto* content = dynamic_cast<StandaloneContent*> (getContentComponent()))
        content->fitToEditor();
}

StandaloneWindow::~StandaloneWindow()
{
    if (auto* props = holder.settings.get())
    {
        props->setValue ("windowX", getX());
        props->setValue ("windowY", getY());
    }

    clearContentComponent();
}

void StandaloneWindow::closeButtonPressed()
{
    holder.savePluginState();
    juce::JUCEApplicationBase::quit();
}
