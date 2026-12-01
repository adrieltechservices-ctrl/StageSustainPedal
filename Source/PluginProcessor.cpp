#include "PluginProcessor.h"
#include "PluginEditor.h"

#if JUCE_MAC
#include <IOKit/hid/IOHIDKeys.h>
#include <IOKit/hid/IOHIDUsageTables.h>
#endif

StageSustainAudioProcessor::StageSustainAudioProcessor()
    : AudioProcessor (BusesProperties())
{
#if JUCE_MAC
    initMacHidManager();
#endif
    startTimer (250);
}

StageSustainAudioProcessor::~StageSustainAudioProcessor()
{
    stopTimer();
#if JUCE_MAC
    shutdownMacHidManager();
#endif
    const juce::ScopedLock sl (midiOutLock);
    externalMidiOut.reset();
}

void StageSustainAudioProcessor::prepareToPlay (double, int)
{
    pendingCCValue.store (currentCCValue.load());
}

void StageSustainAudioProcessor::releaseResources()
{
    // Safety reset CC64 = 0 when transport/engine stops
    pendingCCValue.store (0);
    sendExternalCC64 (0);
}

bool StageSustainAudioProcessor::isBusesLayoutSupported (const BusesLayout&) const
{
    return true;
}

void StageSustainAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    buffer.clear();

    // All incoming MIDI (notes, pitch bend, mod wheel, etc.) stays intact in midiMessages (MIDI Thru)
    const int ccToEmit = pendingCCValue.exchange (-1);
    if (ccToEmit >= 0 && ccToEmit <= 127)
    {
        midiMessages.addEvent (juce::MidiMessage::controllerEvent (1, 64, ccToEmit), 0);
    }
}

void StageSustainAudioProcessor::setSustainFromUI (int ccValue)
{
    const int clamped = juce::jlimit (0, 127, ccValue);
    currentCCValue.store (clamped);
    pendingCCValue.store (clamped);
    sendExternalCC64 (clamped);
}

void StageSustainAudioProcessor::sendExternalCC64 (int value)
{
    const juce::ScopedLock sl (midiOutLock);
    if (externalMidiOut != nullptr)
        externalMidiOut->sendMessageNow (juce::MidiMessage::controllerEvent (1, 64, juce::jlimit (0, 127, value)));
}

void StageSustainAudioProcessor::openExternalMidiOutput (const juce::String& midiOutputId)
{
    const juce::ScopedLock sl (midiOutLock);
    externalMidiOut.reset();
    selectedMidiOutId = midiOutputId;

    if (midiOutputId.isNotEmpty() && midiOutputId != "daw_thru")
    {
        externalMidiOut = juce::MidiOutput::openDevice (midiOutputId);
    }
}

juce::Array<juce::MidiDeviceInfo> StageSustainAudioProcessor::getAvailableMidiOutputs() const
{
    return juce::MidiOutput::getAvailableDevices();
}

std::vector<HidDeviceInfo> StageSustainAudioProcessor::getAvailableHidDevices() const
{
    std::vector<HidDeviceInfo> list;
    list.push_back ({ "window", "Window Focus (Spacebar)", 0, 0, 0 });

#if JUCE_MAC
    if (hidManager != nullptr)
    {
        CFSetRef deviceSet = IOHIDManagerCopyDevices (hidManager);
        if (deviceSet != nullptr)
        {
            const CFIndex count = CFSetGetCount (deviceSet);
            std::vector<const void*> devices (static_cast<size_t> (count));
            CFSetGetValues (deviceSet, devices.data());

            for (const void* rawPtr : devices)
            {
                auto dev = reinterpret_cast<IOHIDDeviceRef> (const_cast<void*> (rawPtr));
                if (dev == nullptr) continue;

                CFStringRef prodRef = static_cast<CFStringRef> (IOHIDDeviceGetProperty (dev, CFSTR (kIOHIDProductKey)));
                CFNumberRef vidRef  = static_cast<CFNumberRef> (IOHIDDeviceGetProperty (dev, CFSTR (kIOHIDVendorIDKey)));
                CFNumberRef pidRef  = static_cast<CFNumberRef> (IOHIDDeviceGetProperty (dev, CFSTR (kIOHIDProductIDKey)));
                CFNumberRef locRef  = static_cast<CFNumberRef> (IOHIDDeviceGetProperty (dev, CFSTR (kIOHIDLocationIDKey)));

                char nameBuf[256] = "USB HID Keyboard";
                if (prodRef != nullptr)
                    CFStringGetCString (prodRef, nameBuf, sizeof (nameBuf), kCFStringEncodingUTF8);

                int vid = 0, pid = 0, loc = 0;
                if (vidRef != nullptr) CFNumberGetValue (vidRef, kCFNumberIntType, &vid);
                if (pidRef != nullptr) CFNumberGetValue (pidRef, kCFNumberIntType, &pid);
                if (locRef != nullptr) CFNumberGetValue (locRef, kCFNumberIntType, &loc);

                juce::String idStr = juce::String (vid) + ":" + juce::String (pid) + ":" + juce::String (loc);
                list.push_back ({ idStr, juce::String (nameBuf), vid, pid, loc });
            }

            CFRelease (deviceSet);
        }
    }
#endif

    return list;
}

void StageSustainAudioProcessor::updateStatus (const juce::String& state, const juce::String& message)
{
    lastStatusState = state;
    lastStatusMessage = message;
    if (onStatusChanged)
        onStatusChanged (state, message);
}

void StageSustainAudioProcessor::connectDevices (const juce::String& hidDeviceId, const juce::String& midiOutputId)
{
    selectedHidId = hidDeviceId;
    openExternalMidiOutput (midiOutputId);

    if (selectedHidId == "window" || selectedHidId.isEmpty())
    {
        hidConnected = false;
        hidReconnectPending = false;
        lastHardwareSpaceDown = false;
        updateStatus ("connected", "DAW MIDI THRU");
        return;
    }

#if JUCE_MAC
    attachSelectedMacHidDevice();
#else
    updateStatus ("connected", "DAW MIDI THRU");
#endif
}

void StageSustainAudioProcessor::refreshDevices()
{
    if (onDeviceListChanged)
        onDeviceListChanged();
}

void StageSustainAudioProcessor::timerCallback()
{
#if JUCE_MAC
    // Auto-reconnect if loose USB cable slipped and plugged back in
    if (hidReconnectPending && selectedHidId != "window")
        attachSelectedMacHidDevice();
#endif
}

#if JUCE_MAC
void StageSustainAudioProcessor::initMacHidManager()
{
    hidManager = IOHIDManagerCreate (kCFAllocatorDefault, kIOHIDOptionsTypeNone);
    if (hidManager == nullptr)
        return;

    // Match USB HID Keyboards (Generic Desktop Page 0x01, Usage Keyboard 0x06)
    CFMutableDictionaryRef matchDict = CFDictionaryCreateMutable (
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    int page = kHIDPage_GenericDesktop;
    int usage = kHIDUsage_GD_Keyboard;
    CFNumberRef pageRef = CFNumberCreate (kCFAllocatorDefault, kCFNumberIntType, &page);
    CFNumberRef usageRef = CFNumberCreate (kCFAllocatorDefault, kCFNumberIntType, &usage);

    CFDictionarySetValue (matchDict, CFSTR (kIOHIDDeviceUsagePageKey), pageRef);
    CFDictionarySetValue (matchDict, CFSTR (kIOHIDDeviceUsageKey), usageRef);

    IOHIDManagerSetDeviceMatching (hidManager, matchDict);
    CFRelease (pageRef);
    CFRelease (usageRef);
    CFRelease (matchDict);

    IOHIDManagerRegisterDeviceMatchingCallback (hidManager, hidDeviceMatchingCallback, this);
    IOHIDManagerRegisterDeviceRemovalCallback (hidManager, hidDeviceRemovalCallback, this);
    IOHIDManagerRegisterInputValueCallback (hidManager, hidInputValueCallback, this);
    IOHIDManagerScheduleWithRunLoop (hidManager, CFRunLoopGetMain(), kCFRunLoopDefaultMode);

    const IOReturn openResult = IOHIDManagerOpen (hidManager, kIOHIDOptionsTypeNone);
    hidPermissionDenied = (openResult == kIOReturnNotPermitted);
}

void StageSustainAudioProcessor::shutdownMacHidManager()
{
    if (hidManager != nullptr)
    {
        IOHIDManagerUnscheduleFromRunLoop (hidManager, CFRunLoopGetMain(), kCFRunLoopDefaultMode);
        IOHIDManagerClose (hidManager, kIOHIDOptionsTypeNone);
        CFRelease (hidManager);
        hidManager = nullptr;
        activeHidDevice = nullptr;
        hidPermissionDenied = false;
    }
}

void StageSustainAudioProcessor::attachSelectedMacHidDevice()
{
    activeHidDevice = nullptr;
    hidConnected = false;

    if (hidManager == nullptr)
        return;

    if (hidPermissionDenied)
    {
        const IOReturn retryResult = IOHIDManagerOpen (hidManager, kIOHIDOptionsTypeNone);
        hidPermissionDenied = (retryResult == kIOReturnNotPermitted);
        if (hidPermissionDenied)
        {
            hidReconnectPending = true;
            updateStatus ("warning", "ALLOW INPUT MONITORING");
            return;
        }
    }

    CFSetRef deviceSet = IOHIDManagerCopyDevices (hidManager);
    if (deviceSet == nullptr)
    {
        hidReconnectPending = true;
        updateStatus ("warning", "WAITING FOR USB");
        return;
    }

    const CFIndex count = CFSetGetCount (deviceSet);
    std::vector<const void*> devices (static_cast<size_t> (count));
    CFSetGetValues (deviceSet, devices.data());

    for (const void* rawPtr : devices)
    {
        auto dev = reinterpret_cast<IOHIDDeviceRef> (const_cast<void*> (rawPtr));
        if (dev == nullptr) continue;

        CFNumberRef vidRef = static_cast<CFNumberRef> (IOHIDDeviceGetProperty (dev, CFSTR (kIOHIDVendorIDKey)));
        CFNumberRef pidRef = static_cast<CFNumberRef> (IOHIDDeviceGetProperty (dev, CFSTR (kIOHIDProductIDKey)));
        CFNumberRef locRef = static_cast<CFNumberRef> (IOHIDDeviceGetProperty (dev, CFSTR (kIOHIDLocationIDKey)));

        int vid = 0, pid = 0, loc = 0;
        if (vidRef != nullptr) CFNumberGetValue (vidRef, kCFNumberIntType, &vid);
        if (pidRef != nullptr) CFNumberGetValue (pidRef, kCFNumberIntType, &pid);
        if (locRef != nullptr) CFNumberGetValue (locRef, kCFNumberIntType, &loc);

        juce::String exactId = juce::String (vid) + ":" + juce::String (pid) + ":" + juce::String (loc);
        juce::String fallbackVidPid = juce::String (vid) + ":" + juce::String (pid) + ":";

        if (exactId == selectedHidId || selectedHidId.startsWith (fallbackVidPid))
        {
            activeHidDevice = dev;
            hidConnected = true;
            hidReconnectPending = false;
            lastHardwareSpaceDown = false;

            updateStatus ("connected", "HID CONNECTED");
            break;
        }
    }

    CFRelease (deviceSet);

    if (! hidConnected)
    {
        hidReconnectPending = true;
        updateStatus ("warning", "WAITING FOR USB");
    }
}

void StageSustainAudioProcessor::hidInputValueCallback (void* context, IOReturn, void*, IOHIDValueRef value)
{
    auto* self = static_cast<StageSustainAudioProcessor*> (context);
    if (self == nullptr || self->activeHidDevice == nullptr || value == nullptr)
        return;

    IOHIDElementRef elem = IOHIDValueGetElement (value);
    if (elem == nullptr || IOHIDElementGetDevice (elem) != self->activeHidDevice)
        return;

    const uint32_t usagePage = IOHIDElementGetUsagePage (elem);
    const uint32_t usage     = IOHIDElementGetUsage (elem);

    // Spacebar HID usage code 44 (0x2C) on Keyboard/Keypad page (0x07)
    if (usagePage == kHIDPage_KeyboardOrKeypad && usage == kHIDUsage_KeyboardSpacebar)
    {
        const bool isDown = (IOHIDValueGetIntegerValue (value) != 0);
        if (isDown != self->lastHardwareSpaceDown)
        {
            self->lastHardwareSpaceDown = isDown;

            if (! self->latched.load())
            {
                const int raw = isDown ? 127 : 0;
                const int cc = self->polarityInverted.load() ? (127 - raw) : raw;
                self->setSustainFromUI (cc);
            }

            if (self->onHardwarePedalChanged)
                self->onHardwarePedalChanged (isDown);
        }
    }
}

void StageSustainAudioProcessor::hidDeviceMatchingCallback (void* context, IOReturn, void*, IOHIDDeviceRef)
{
    auto* self = static_cast<StageSustainAudioProcessor*> (context);
    if (self == nullptr) return;

    if (self->onDeviceListChanged)
        self->onDeviceListChanged();

    if (self->hidReconnectPending && self->selectedHidId != "window")
        self->attachSelectedMacHidDevice();
}

void StageSustainAudioProcessor::hidDeviceRemovalCallback (void* context, IOReturn, void*, IOHIDDeviceRef device)
{
    auto* self = static_cast<StageSustainAudioProcessor*> (context);
    if (self == nullptr) return;

    if (device == self->activeHidDevice)
    {
        self->activeHidDevice = nullptr;
        self->hidConnected = false;
        self->hidReconnectPending = true;
        self->lastHardwareSpaceDown = false;

        // Immediately release sustain so loose USB slip never hangs notes
        self->latched.store (false);
        self->setSustainFromUI (0);

        self->updateStatus ("warning", "USB SLIP - RECONNECTING");
    }

    if (self->onDeviceListChanged)
        self->onDeviceListChanged();
}
#endif

void StageSustainAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("StageSustainState");
    state.setProperty ("hidId", selectedHidId, nullptr);
    state.setProperty ("midiOutId", selectedMidiOutId, nullptr);
    state.setProperty ("inverted", polarityInverted.load(), nullptr);
    state.setProperty ("latched", latched.load(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void StageSustainAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (state.isValid())
        {
            selectedHidId = state.getProperty ("hidId", "window").toString();
            selectedMidiOutId = state.getProperty ("midiOutId", "daw_thru").toString();
            polarityInverted.store (static_cast<bool> (state.getProperty ("inverted", false)));
            latched.store (static_cast<bool> (state.getProperty ("latched", false)));

            const int raw = latched.load() ? 127 : 0;
            const int cc = polarityInverted.load() ? (127 - raw) : raw;
            setSustainFromUI (cc);

            connectDevices (selectedHidId, selectedMidiOutId);
        }
    }
}

juce::AudioProcessorEditor* StageSustainAudioProcessor::createEditor()
{
    return new StageSustainAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StageSustainAudioProcessor();
}