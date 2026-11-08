#include "StandaloneWindow.h"

#include "AudioSettingsWindow.h"
#include "NativeWindow.h"
#include "../UI/FavKicksLookAndFeel.h"
#include "../UI/Theme.h"

//==============================================================================
StandaloneContent::StandaloneContent (PluginInstance& pluginInstance)
    : instance (pluginInstance)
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
    auto* processor = instance.getProcessor();
    if (processor == nullptr)
        return;

    editor.reset (processor->hasEditor() ? processor->createEditorIfNeeded()
                                         : new juce::GenericAudioProcessorEditor (*processor));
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
    if (auto* processor = instance.getProcessor())
        processor->editorBeingDeleted (editor.get());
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
    // Same side margin as the editor's content, controls a little below the window edge
    strip.removeFromTop (4);
    windowControls.setBounds (strip.getX() + 12, strip.getY(), WindowControls::idealWidth(), strip.getHeight());
    const int optionsWidth = optionsButton.getIdealWidth();
    optionsButton.setBounds (strip.getRight() - 24 - optionsWidth, strip.getY(), optionsWidth, strip.getHeight());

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
    menu.addItem ("Audio/MIDI Settings...", [this]
    {
        AudioSettingsWindow::show (instance.getDeviceManager(), instance.getNumOutputChannels());
    });
    menu.addSeparator();
    menu.addItem ("Save current state...", [this] { instance.askToSaveState(); });
    menu.addItem ("Load a saved state...", [this] { instance.askToLoadState(); });
    menu.addSeparator();
    menu.addItem ("Reset to default state", [this] { resetToDefaultState(); });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (optionsButton));
}

void StandaloneContent::resetToDefaultState()
{
    deleteEditor();
    instance.resetPlugin();
    createEditor();
    resized();
}

//==============================================================================
StandaloneWindow::StandaloneWindow (const juce::String& title, std::unique_ptr<PluginInstance> pluginInstance)
    : juce::DocumentWindow (title, Theme::header, juce::DocumentWindow::allButtons),
      instance (std::move (pluginInstance))
{
    setUsingNativeTitleBar (true);

    auto* content = new StandaloneContent (*instance);
    content->onCloseRequested = [this] { closeButtonPressed(); };
    setContentOwned (content, true);
    setResizable (false, false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);

    // Native window, but its title bar draws nothing: the title strip takes over.
    // The content view now covers the old title bar: size the window to the content again.
    NativeWindow::hideTitleBar (*this);
    if (auto* standaloneContent = dynamic_cast<StandaloneContent*> (getContentComponent()))
        standaloneContent->fitToEditor();
}

StandaloneWindow::~StandaloneWindow()
{
    clearContentComponent();   // The editor goes before its plug-in
}

void StandaloneWindow::closeButtonPressed()
{
    if (onCloseRequested != nullptr)
        onCloseRequested();
}

PluginInstance& StandaloneWindow::getPluginInstance()
{
    return *instance;
}
