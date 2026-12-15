/*
  ==============================================================================

    AboutPanel.h

    About Shepherd, in a panel over the UI (opened from the Rita & Aurora logo
    at the top of the left column): who develops it (with a link to Rita &
    Aurora's page), its license (MIT, with a link to the source code) and the
    licenses of the software it includes (JUCE and the libraries JUCE bundles,
    Signalsmith Stretch, Simple-WebSocket-Server, Asio), and of the sounds from Freesound. It also shows the
    address to control this instance from Python (pyshepherd), the port of its WebSocket server, with a button to
    allow other devices to connect (from the network: the address is then this machine's IP address).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "ShepherdWidgets.h"

class AboutPanel : public juce::Component,
                   private juce::Timer
{
public:
    std::function<void()> onClose;

    /** The WebSocket server for external controllers: its port (-1 if it isn't listening), and whether other devices
        can connect. */
    struct RemoteControl
    {
        std::function<int()> getPort;
        std::function<bool()> getAllowOtherDevices;
        std::function<void (bool)> setAllowOtherDevices;
    };

    explicit AboutPanel (RemoteControl remoteControlToUse) : remoteControl (std::move (remoteControlToUse))
    {
        otherDevicesButton.onTap = [this]
        {
            if (remoteControl.setAllowOtherDevices && remoteControl.getAllowOtherDevices)
                remoteControl.setAllowOtherDevices (! remoteControl.getAllowOtherDevices());
            updateRemoteControl();
        };
        addAndMakeVisible (otherDevicesButton);
        remoteAddress.setReadOnly (true);  // Selectable, to copy it
        remoteAddress.setCaretVisible (false);
        remoteAddress.setFont (juce::Font (juce::FontOptions (15.0f)));
        remoteAddress.setIndents (0, 0);
        remoteAddress.setJustification (juce::Justification::centredLeft);
        remoteAddress.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        remoteAddress.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        remoteAddress.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        remoteAddress.setColour (juce::TextEditor::textColourId, ShepherdColours::white.withAlpha (0.9f));
        addAndMakeVisible (remoteAddress);
        updateRemoteControl();
        startTimer (500);  // The port changes when the server restarts

        logo = juce::ImageCache::getFromMemory (BinaryData::rita_aurora_hens_png, BinaryData::rita_aurora_hens_pngSize);
        for (auto* link : { &ritaAndAuroraLink, &sourceLink })
        {
            link->setFont (juce::Font (juce::FontOptions (15.0f)), false, juce::Justification::centredLeft);
            link->setColour (juce::HyperlinkButton::textColourId, ShepherdColours::white.withAlpha (0.9f));
            addAndMakeVisible (link);
        }
        closeButton.onTap = [this] { if (onClose) onClose(); };
        addAndMakeVisible (closeButton);

        licensesView.setText (licensesText(), juce::Font (juce::FontOptions (16.0f)), ShepherdColours::dimText);
        licenses.setViewedComponent (&licensesView, false);
        licenses.setScrollBarsShown (true, false);
        licenses.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::nonHover);
        addAndMakeVisible (licenses);
    }

    /** This machine's IP address in the local network (empty if it has none). */
    static juce::String getNetworkAddress()
    {
        for (const auto& address : juce::IPAddress::getAllAddresses (false))
        {
            const auto text = address.toString();
            if (address != juce::IPAddress::local() && ! text.startsWith ("169.254."))
                return text;
        }
        return {};
    }

    static juce::String licensesText()
    {
        auto text = juce::String (
            "Shepherd is open source software, released under the MIT license. Copyright (c) 2021-2026 Frederic Font.\n\n"
            "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND. See the LICENSE file in the source code for "
            "the full terms.\n\n"
            "It includes:\n\n"
            "JUCE (juce.com), used under the JUCE licence. Copyright Raw Material Software Limited. JUCE includes: zlib "
            "(zlib license), HarfBuzz (MIT), SheenBidi (Apache 2.0), LunaSVG and PlutoVG (MIT), libpng (libpng license "
            "2.0), the Independent JPEG Group's JPEG library (IJG license: \"this software is based in part on the work "
            "of the Independent JPEG Group\"), libwebp, FLAC, libogg, libvorbis and Opus (BSD 3-clause), the Chromium "
            "cubic bezier code (BSD 3-clause), the VST3 SDK (MIT), the Audio Unit SDK (Apache 2.0), and LV2, lilv, serd, "
            "sord, sratom and CHOC (ISC).\n\n"
            "Signalsmith Stretch (MIT license). Copyright (c) 2022 Geraint Luff / Signalsmith Audio Ltd.\n\n"
            "Simple-WebSocket-Server (MIT license). Copyright (c) 2014-2020 Ole Christian Eidheim.\n\n"
            "Asio (Boost Software License 1.0). Copyright (c) 2003-2022 Christopher M. Kohlhoff.\n\n"
            "Sounds from Freesound (freesound.org) are licensed by their authors under Creative Commons licenses: the "
            "license of each sound is shown in the search panel (attribution required for CC BY and CC BY-NC sounds, "
            "and no commercial use of CC BY-NC sounds).\n\n"
            "The full texts of these licenses are in the source code (3rdParty folder, and JUCE's JUCE.spdx.json).");
       #if SHEPHERD_AIRWINDOWS
        text += "\n\nAirwindows built-in effects\n\n";
        text += juce::String::fromUTF8 (BinaryData::AirwindowsLicense_txt, BinaryData::AirwindowsLicense_txtSize);
       #endif
       #if SHEPHERD_CA72
        text += "\n\nLadder Synth is based on the CA-72 circuit DSP by Idle Foundry (not affiliated with or endorsed by Idle Foundry). Copyright © 2026 Idle Foundry Ltd.\n\n";
        text += juce::String::fromUTF8 (BinaryData::CA72License_txt, BinaryData::CA72License_txtSize);
        text += "\n\nCA-72 DSP dependency: libm\n\n";
        text += juce::String::fromUTF8 (BinaryData::CA72LibmLicense_txt, BinaryData::CA72LibmLicense_txtSize);
       #endif
       #if SHEPHERD_PLAITS
        text += "\n\nMacro Oscillator, Macro Drums and FM Six use Mutable Instruments Plaits and stmlib (not affiliated with Mutable Instruments). Macro Oscillator and Macro Drums also use the PlaitsVST desktop wrapper\n\n";
        text += juce::String::fromUTF8 (BinaryData::PlaitsLicense_txt, BinaryData::PlaitsLicense_txtSize);
       #endif
       #if SHEPHERD_SOUNDFONT
        text += "\n\nSoundFont Player uses TinySoundFont\n\n";
        text += juce::String::fromUTF8 (BinaryData::TinySoundFontLicense_txt, BinaryData::TinySoundFontLicense_txtSize);
        text += "\n\nSoundFont Player's bundled SoundFonts (Upright Piano KW, Finger Bass YR, Spanish Classical Guitar) are from the "
                "FreePats project (https://freepats.zenvoid.org), published under the Creative Commons CC0 public domain dedication.";
       #endif
       #if SHEPHERD_SPECTRAL_STRETCH
        text += "\n\nSpectral Stretch uses the Synthux Academy pstretch FFT and the PaulStretch algorithm\n\n";
        text += juce::String::fromUTF8 (BinaryData::SpectralStretchLicense_txt, BinaryData::SpectralStretchLicense_txtSize);
       #endif
        return text;
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (ShepherdColours::black.withAlpha (0.97f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        g.setColour (ShepherdColours::control);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10.0f, 1.0f);
        if (logo.isValid())
            g.drawImage (logo, logoArea.toFloat(), juce::RectanglePlacement::centred);
        g.setColour (ShepherdColours::white);
        g.setFont (juce::Font (juce::FontOptions (24.0f, juce::Font::bold)));
        auto title = titleArea;
        g.drawText ("Shepherd", title.removeFromTop (30), juce::Justification::centredLeft);
        g.setColour (ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawText ("Version " + juce::String (JUCE_APPLICATION_VERSION_STRING), title, juce::Justification::topLeft);
        g.setColour (ShepherdColours::white.withAlpha (0.85f));
        g.setFont (juce::Font (juce::FontOptions (15.0f)));
        g.drawText (developedText, developedArea, juce::Justification::centredLeft);
        g.drawText (sourceText, sourceArea, juce::Justification::centredLeft);
        g.drawText (remoteText, remoteArea, juce::Justification::centredLeft);
        g.setColour (ShepherdColours::dimText);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText ("LICENSES", licensesLabelArea, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (20, 16);
        auto top = b.removeFromTop (100);
        closeButton.setBounds (top.removeFromRight (90).removeFromTop (40));
        logoArea = top.removeFromLeft (124);
        top.removeFromLeft (16);
        titleArea = top.withSizeKeepingCentre (top.getWidth(), 54);
        b.removeFromTop (12);
        auto row = b.removeFromTop (28);
        const auto font = juce::Font (juce::FontOptions (15.0f));
        developedArea = row.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (font, developedText) + 6);
        ritaAndAuroraLink.setBounds (row.withWidth (juce::jmin (row.getWidth(), 260)));
        row = b.removeFromTop (28);
        sourceArea = row.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (font, sourceText) + 6);
        sourceLink.setBounds (row.withWidth (juce::jmin (row.getWidth(), 260)));
        row = b.removeFromTop (28);
        remoteArea = row.removeFromLeft (juce::GlyphArrangement::getStringWidthInt (font, remoteText) + 6);
        remoteAddress.setBounds (row.reduced (0, 2));
        b.removeFromTop (4);
        row = b.removeFromTop (28);
        otherDevicesButton.setBounds (row.withWidth (juce::jmin (row.getWidth(), 340)).reduced (0, 1));
        b.removeFromTop (12);
        licensesLabelArea = b.removeFromTop (22);
        licenses.setBounds (b);
        licensesView.setSize (b.getWidth() - licenses.getScrollBarThickness() - 4, 0);
        licensesView.setSize (licensesView.getWidth(), licensesView.getTextHeight());
    }

private:
    void timerCallback() override { updateRemoteControl(); }

    void updateRemoteControl()
    {
        const int port = remoteControl.getPort ? remoteControl.getPort() : -1;
        const bool otherDevices = remoteControl.getAllowOtherDevices && remoteControl.getAllowOtherDevices();
        const auto host = otherDevices && getNetworkAddress().isNotEmpty() ? getNetworkAddress() : juce::String ("localhost");
        const auto text = port > 0 ? "ws://" + host + ":" + juce::String (port) + "/shepherd_coms/" : juce::String ("not available");
        if (remoteAddress.getText() != text)
            remoteAddress.setText (text, false);
        otherDevicesButton.setLabel (otherDevices ? "Allow connections from external devices: on" : "Allow connections from external devices: off");
        otherDevicesButton.setLed (otherDevices ? ShepherdColours::green.darker (0.3f) : ShepherdColours::control);
    }

    RemoteControl remoteControl;
    LedButton otherDevicesButton;
    const juce::String developedText { "Developed by Rita & Aurora:" }, sourceText { "Open source (MIT license), source code:" },
                       remoteText { "Control it from Python (pyshepherd) at:" };
    juce::Image logo;
    juce::HyperlinkButton ritaAndAuroraLink { "ritaandaurora.github.io", juce::URL ("https://ritaandaurora.github.io/") };
    juce::HyperlinkButton sourceLink { "github.com/ffont/shepherd", juce::URL ("https://github.com/ffont/shepherd") };
    LedButton closeButton { "Close" };
    /** Read-only, non-selectable text that wraps to its width (the licenses, in a viewport). */
    struct WrappedText : public juce::Component
    {
        void setText (const juce::String& text, const juce::Font& font, juce::Colour colour)
        {
            attributed.clear();
            attributed.append (text, font, colour);
            attributed.setWordWrap (juce::AttributedString::byWord);
        }
        int getTextHeight() const
        {
            juce::TextLayout layout;
            layout.createLayout (attributed, (float) juce::jmax (1, getWidth()));
            return (int) std::ceil (layout.getHeight()) + 4;
        }
        void paint (juce::Graphics& g) override { attributed.draw (g, getLocalBounds().toFloat()); }
        juce::AttributedString attributed;
    };

    juce::TextEditor remoteAddress;
    WrappedText licensesView;
    SmoothViewport licenses;
    juce::Rectangle<int> logoArea, titleArea, developedArea, sourceArea, remoteArea, licensesLabelArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AboutPanel)
};
