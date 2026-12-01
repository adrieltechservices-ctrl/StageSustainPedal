#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <vector>

#if JUCE_MAC
#include <IOKit/hid/IOHIDManager.h>
#endif

struct HidDeviceInfo
{
    juce::String id;
    juce::String name;
    int vendorId = 0;
    int productId = 0;
    int locationId = 0;
};

class StageSustainAudioProcessor : public juce::AudioProcessor,
                                   private juce::Timer
{
public:
    StageSustainAudioProcessor();
    ~StageSustainAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // UI <-> Processor Bridge
    void setSustainFromUI (int ccValue);
    void setPolarityInverted (bool isInverted) noexcept { polarityInverted.store (isInverted); }
    void setLatched (bool isLatched) noexcept { latched.store (isLatched); }

    int getCurrentCCValue() const noexcept { return currentCCValue.load(); }
    bool isPolarityInverted() const noexcept { return polarityInverted.load(); }
    bool isLatched() const noexcept { return latched.load(); }
    bool isHardwarePedalDown() const noexcept { return lastHardwareSpaceDown; }
    const juce::String& getSelectedHidId() const noexcept { return selectedHidId; }
    const juce::String& getSelectedMidiOutId() const noexcept { return selectedMidiOutId; }
    const juce::String& getStatusState() const noexcept { return lastStatusState; }
    const juce::String& getStatusMessage() const noexcept { return lastStatusMessage; }

    std::vector<HidDeviceInfo> getAvailableHidDevices() const;
    juce::Array<juce::MidiDeviceInfo> getAvailableMidiOutputs() const;

    void connectDevices (const juce::String& hidDeviceId, const juce::String& midiOutputId);
    void refreshDevices();

    // Callbacks consumed by PluginEditor
    std::function<void (const juce::String& state, const juce::String& message)> onStatusChanged;
    std::function<void (bool isDown)> onHardwarePedalChanged;
    std::function<void ()> onDeviceListChanged;

private:
    void timerCallback() override;
    void openExternalMidiOutput (const juce::String& midiOutputId);
    void sendExternalCC64 (int value);
    void updateStatus (const juce::String& state, const juce::String& message);

    std::atomic<int> currentCCValue { 0 };
    std::atomic<int> pendingCCValue { -1 };
    std::atomic<bool> polarityInverted { false };
    std::atomic<bool> latched { false };

    juce::String selectedHidId { "window" };
    juce::String selectedMidiOutId { "daw_thru" };
    juce::String lastStatusState { "connected" };
    juce::String lastStatusMessage { "DAW MIDI THRU" };
    bool hidConnected = false;
    bool hidReconnectPending = false;
    bool hidPermissionDenied = false;
    bool lastHardwareSpaceDown = false;

    std::unique_ptr<juce::MidiOutput> externalMidiOut;
    juce::CriticalSection midiOutLock;

#if JUCE_MAC
    void initMacHidManager();
    void shutdownMacHidManager();
    void attachSelectedMacHidDevice();

    IOHIDManagerRef hidManager = nullptr;
    IOHIDDeviceRef activeHidDevice = nullptr;

    static void hidInputValueCallback (void* context, IOReturn result, void* sender, IOHIDValueRef value);
    static void hidDeviceMatchingCallback (void* context, IOReturn result, void* sender, IOHIDDeviceRef device);
    static void hidDeviceRemovalCallback (void* context, IOReturn result, void* sender, IOHIDDeviceRef device);
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StageSustainAudioProcessor)
};