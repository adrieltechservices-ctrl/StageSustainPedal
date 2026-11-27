#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

class StageSustainAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit StageSustainAudioProcessorEditor (StageSustainAudioProcessor&);
    ~StageSustainAudioProcessorEditor() override;

    void resized() override;

private:
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);
    void pushDeviceListsToWebUI();

    StageSustainAudioProcessor& audioProcessor;
    std::unique_ptr<juce::WebBrowserComponent> webView;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StageSustainAudioProcessorEditor)
};