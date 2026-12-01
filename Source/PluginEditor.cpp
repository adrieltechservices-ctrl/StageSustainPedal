#include "PluginEditor.h"
#include "BinaryData.h"
#include <cstring>

StageSustainAudioProcessorEditor::StageSustainAudioProcessorEditor (StageSustainAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    juce::WebBrowserComponent::Options options;

   #if JUCE_MAC
    // JUCE 8: WebKit (WKWebView) is the default backend on Apple platforms,
    // so no explicit backend selection is required here.
   #elif JUCE_WINDOWS
    // JUCE 8: use the Chromium-based WebView2 backend on Windows.
    options = options.withBackend (juce::WebBrowserComponent::Options::Backend::webview2);
   #endif

    options = options
        .withNativeIntegrationEnabled()
        .withResourceProvider ([this] (const auto& url) { return getResource (url); })
        .withEventListener ("sustainChanged", [this] (const juce::var& payload)
        {
            if (payload.hasProperty ("inverted"))
                audioProcessor.setPolarityInverted (static_cast<bool> (payload["inverted"]));
            if (payload.hasProperty ("latched"))
                audioProcessor.setLatched (static_cast<bool> (payload["latched"]));
            if (payload.hasProperty ("value"))
                audioProcessor.setSustainFromUI (static_cast<int> (payload["value"]));
        })
        .withEventListener ("connectDevices", [this] (const juce::var& payload)
        {
            const auto hidId  = payload.getProperty ("hidDeviceId", "window").toString();
            const auto midiId = payload.getProperty ("midiOutputId", "daw_thru").toString();
            audioProcessor.connectDevices (hidId, midiId);
        })
        .withEventListener ("refreshDevices", [this] (const juce::var&)
        {
            pushDeviceListsToWebUI();
        });

    webView = std::make_unique<juce::WebBrowserComponent> (options);
    addAndMakeVisible (*webView);

    audioProcessor.onStatusChanged = [this] (const juce::String& state, const juce::String& message)
    {
        juce::MessageManager::callAsync ([this, state, message]
        {
            if (webView != nullptr)
            {
                auto js = "window.updateHostStatus("
                          + juce::JSON::toString (state) + ", "
                          + juce::JSON::toString (message) + ");";
                webView->evaluateJavascript (js);
            }
        });
    };

    audioProcessor.onHardwarePedalChanged = [this] (bool isDown)
    {
        juce::MessageManager::callAsync ([this, isDown]
        {
            if (webView != nullptr)
            {
                webView->evaluateJavascript (isDown ? "window.onHardwarePedalEvent(true);"
                                                    : "window.onHardwarePedalEvent(false);");
            }
        });
    };

    audioProcessor.onDeviceListChanged = [this]
    {
        juce::MessageManager::callAsync ([this]
        {
            pushDeviceListsToWebUI();
        });
    };

    setSize (420, 470);
    webView->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
}

StageSustainAudioProcessorEditor::~StageSustainAudioProcessorEditor()
{
    audioProcessor.onStatusChanged = nullptr;
    audioProcessor.onHardwarePedalChanged = nullptr;
    audioProcessor.onDeviceListChanged = nullptr;
}

void StageSustainAudioProcessorEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds (getLocalBounds());
}

std::optional<juce::WebBrowserComponent::Resource> StageSustainAudioProcessorEditor::getResource (const juce::String& url)
{
    auto path = url.fromFirstOccurrenceOf (juce::WebBrowserComponent::getResourceProviderRoot(), false, false);
    if (path.isEmpty() || path == "/")
        path = "/index.html";

    const char* data = nullptr;
    int size = 0;
    juce::String mime = "text/html";

    if (path == "/index.html")
    {
        data = BinaryData::index_html;
        size = BinaryData::index_htmlSize;
        mime = "text/html";
    }
    else if (path == "/styles.css")
    {
        data = BinaryData::styles_css;
        size = BinaryData::styles_cssSize;
        mime = "text/css";
    }
    else if (path == "/app.js")
    {
        data = BinaryData::app_js;
        size = BinaryData::app_jsSize;
        mime = "application/javascript";
    }

    if (data != nullptr && size > 0)
    {
        std::vector<std::byte> bytes (static_cast<size_t> (size));
        std::memcpy (bytes.data(), data, static_cast<size_t> (size));
        return juce::WebBrowserComponent::Resource { std::move (bytes), mime };
    }

    return std::nullopt;
}

void StageSustainAudioProcessorEditor::pushDeviceListsToWebUI()
{
    if (webView == nullptr)
        return;

    juce::Array<juce::var> hidArray;
    for (const auto& dev : audioProcessor.getAvailableHidDevices())
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("id", dev.id);
        obj->setProperty ("name", dev.name);
        hidArray.add (juce::var (obj));
    }

    juce::Array<juce::var> midiArray;
    {
        auto* dawObj = new juce::DynamicObject();
        dawObj->setProperty ("id", "daw_thru");
        dawObj->setProperty ("name", "DAW MIDI FX Out (Ch 1)");
        midiArray.add (juce::var (dawObj));
    }
    for (const auto& out : audioProcessor.getAvailableMidiOutputs())
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("id", out.identifier);
        obj->setProperty ("name", out.name);
        midiArray.add (juce::var (obj));
    }

    auto* stateObj = new juce::DynamicObject();
    stateObj->setProperty ("hidId", audioProcessor.getSelectedHidId());
    stateObj->setProperty ("midiOutId", audioProcessor.getSelectedMidiOutId());
    stateObj->setProperty ("ccValue", audioProcessor.getCurrentCCValue());
    stateObj->setProperty ("inverted", audioProcessor.isPolarityInverted());
    stateObj->setProperty ("latched", audioProcessor.isLatched());
    stateObj->setProperty ("hardwareDown", audioProcessor.isHardwarePedalDown());
    stateObj->setProperty ("statusState", audioProcessor.getStatusState());
    stateObj->setProperty ("statusMessage", audioProcessor.getStatusMessage());

    auto js = "window.updateDeviceLists("
              + juce::JSON::toString (juce::var (hidArray)) + ", "
              + juce::JSON::toString (juce::var (midiArray)) + ");"
              + "window.syncHostState("
              + juce::JSON::toString (juce::var (stateObj)) + ");";
    webView->evaluateJavascript (js);
}