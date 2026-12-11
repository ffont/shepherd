/*
  ==============================================================================

    PushUIDisplayList.cpp

  ==============================================================================
*/

#include "PushUIDisplayList.h"
#include "../PushPage.h"

namespace pu = shepherd::pushui;

namespace
{
    juce::Path pathFrom (const pu::Bytes& bytes)
    {
        juce::Path p;
        if (! bytes.empty())
            p.loadPathFromData (bytes.data(), bytes.size());
        return p;
    }

    juce::Rectangle<float> areaOf (const pu::Object& o)
    {
        return { o.getFloat (pu::fX), o.getFloat (pu::fY), o.getFloat (pu::fW), o.getFloat (pu::fH) };
    }

    juce::AffineTransform transformOf (const pu::Object& o)
    {
        const auto t = o.getList (pu::fTransform);
        if (t.size() < 6)
            return {};
        return { (float) t[0].getNumber(), (float) t[1].getNumber(), (float) t[2].getNumber(),
                 (float) t[3].getNumber(), (float) t[4].getNumber(), (float) t[5].getNumber() };
    }
}

void PushUIDisplayList::reset()
{
    commands.clear();
    layout = {};
    glyphs.clear();
    images.clear();
    revision = 0;
    frameReceived = false;
}

void PushUIDisplayList::applyFrame (const pu::Object& frame)
{
    revision = (uint32_t) frame.getInt (pu::fRevision);
    layout = pu::Layout::fromObject (frame.getObject (pu::fLayout));
    commands = frame.getList (pu::fCommands);
    for (const auto& glyph : frame.getList (pu::fGlyphs))
        glyphs[glyph.getObject().getInt (pu::fId)] = pathFrom (glyph.getObject().getBytes (pu::fPath));
    for (const auto& image : frame.getList (pu::fImages))
    {
        const auto data = image.getObject().getBytes (pu::fData);
        images[image.getObject().getInt (pu::fId)] = juce::ImageFileFormat::loadFrom (data.data(), data.size());
    }
    for (const auto& released : frame.getList (pu::fReleasedImages))
        images.erase (released.getInt());
    frameReceived = true;
}

juce::Colour PushUIDisplayList::resolve (uint32_t colour, juce::Colour trackColour, juce::Colour fallback)
{
    if (colour == 0)
        return fallback;
    if (! pu::isStyleRole (colour))
        return juce::Colour ((juce::uint32) colour);
    switch ((pu::StyleRole) (colour & 0xff))
    {
        case pu::roleBackground: return ShepherdColours::black;
        case pu::roleText: return ShepherdColours::white;
        case pu::roleDimText: return ShepherdColours::grayLight;
        case pu::roleAccent: return ShepherdColours::orange;
        case pu::roleTrack: return trackColour;
        case pu::roleControl: return ShepherdColours::control;
        case pu::roleHighlight: return ShepherdColours::white;
        default: return fallback;
    }
}

pu::Style PushUIDisplayList::makeStyle (juce::Colour trackColour)
{
    pu::Style style;
    for (uint32_t role = 0; role < 8; ++role)
        style.colours[role] = resolve (pu::styleColour ((pu::StyleRole) role), trackColour, ShepherdColours::black).getARGB();
    style.partWidth = PushDrawing::partWidth;
    style.upperRowHeight = PushDrawing::upperRowHeight;
    style.lowerRowTop = PushDrawing::lowerRowTop;
    return style;
}

void PushUIDisplayList::draw (juce::Graphics& g, juce::Colour trackColour, const std::function<void (juce::Graphics&, int)>& drawList) const
{
    // The fill and opacity stay until the next set; save/restore keep them too (with the clip)
    // (the fill's opacity is its colour's alpha, as in JUCE's renderers)
    struct FillState { juce::FillType fill { juce::Colours::black }; };
    std::vector<FillState> stack { FillState() };
    juce::Graphics::ScopedSaveState saved (g);
    auto applyFill = [&] { g.setFillType (stack.back().fill); };
    for (const auto& item : commands)
    {
        const auto& c = item.getObject();
        const auto command = (pu::Command) c.getInt (pu::fCommand);
        switch (command)
        {
            case pu::Command::save: g.saveState(); stack.push_back (stack.back()); break;
            case pu::Command::restore:
                if (stack.size() > 1)
                {
                    g.restoreState();
                    stack.pop_back();
                }
                break;
            case pu::Command::beginLayer: g.beginTransparencyLayer (c.getFloat (pu::fOpacity, 1.0f)); break;
            case pu::Command::endLayer: g.endTransparencyLayer(); break;
            case pu::Command::clipRect: g.reduceClipRegion (areaOf (c).getSmallestIntegerContainer()); break;
            case pu::Command::excludeClipRect: g.excludeClipRegion (areaOf (c).getSmallestIntegerContainer()); break;
            case pu::Command::clipPath: g.reduceClipRegion (pathFrom (c.getBytes (pu::fPath))); break;
            case pu::Command::setColour:
                stack.back().fill = juce::FillType (resolve ((uint32_t) c.getInt (pu::fColour), trackColour, juce::Colours::transparentBlack));
                break;
            case pu::Command::setGradient:
            {
                juce::ColourGradient gradient;
                gradient.point1 = { c.getFloat (pu::fX), c.getFloat (pu::fY) };
                gradient.point2 = { c.getFloat (pu::fX2), c.getFloat (pu::fY2) };
                gradient.isRadial = c.getBool (pu::fRadial);
                const auto colours = c.getList (pu::fColours);
                for (size_t i = 0; i + 1 < colours.size(); i += 2)
                    gradient.addColour (colours[i].getNumber(), resolve ((uint32_t) colours[i + 1].getInt(), trackColour, juce::Colours::transparentBlack));
                stack.back().fill = juce::FillType (gradient);
                stack.back().fill.setOpacity (c.getFloat (pu::fOpacity, 1.0f));
                break;
            }
            case pu::Command::setOpacity: stack.back().fill.setOpacity (c.getFloat (pu::fOpacity, 1.0f)); break;
            case pu::Command::fillRect: applyFill(); g.fillRect (areaOf (c)); break;
            case pu::Command::fillPath: applyFill(); g.fillPath (pathFrom (c.getBytes (pu::fPath))); break;
            case pu::Command::drawLine: applyFill(); g.drawLine (c.getFloat (pu::fX), c.getFloat (pu::fY), c.getFloat (pu::fX2), c.getFloat (pu::fY2), c.getFloat (pu::fThickness, 1.0f)); break;
            case pu::Command::glyphRun:
            {
                applyFill();
                const auto ids = c.getList (pu::fGlyphIds);
                const auto positions = c.getList (pu::fPositions);
                const auto transform = transformOf (c);
                const float scaleX = c.getFloat (pu::fScaleX, 12.0f), scaleY = c.getFloat (pu::fScaleY, 12.0f);
                juce::Path run;
                for (size_t i = 0; i < ids.size() && 2 * i + 1 < positions.size(); ++i)
                {
                    const auto it = glyphs.find (ids[i].getInt());
                    if (it == glyphs.end())
                        continue;
                    run.addPath (it->second, juce::AffineTransform::scale (scaleX, scaleY)
                                                 .translated ((float) positions[2 * i].getNumber(), (float) positions[2 * i + 1].getNumber())
                                                 .followedBy (transform));
                }
                g.fillPath (run);
                break;
            }
            case pu::Command::drawImage:
            {
                const auto it = images.find (c.getInt (pu::fId));
                if (it != images.end())
                {
                    g.setOpacity (stack.back().fill.getOpacity());
                    g.drawImageTransformed (it->second, transformOf (c));
                }
                break;
            }
            case pu::Command::list:
                if (drawList != nullptr)
                {
                    juce::Graphics::ScopedSaveState listState (g);
                    drawList (g, (int) c.getInt (pu::fId));
                }
                break;
            default:
                drawWidget (g, c, trackColour);
                break;
        }
    }
    while (stack.size() > 1)
    {
        g.restoreState();
        stack.pop_back();
    }
}

void PushUIDisplayList::drawWidget (juce::Graphics& g, const pu::Object& c, juce::Colour trackColour) const
{
    const auto area = areaOf (c);
    const auto colour = resolve ((uint32_t) c.getInt (pu::fColour), trackColour, trackColour);
    juce::Graphics::ScopedSaveState saved (g);
    g.setOpacity (1.0f);
    switch ((pu::Command) c.getInt (pu::fCommand))
    {
        case pu::Command::knob:
        {
            PushDisplay::KnobInfo knob;
            knob.title = juce::String (c.getString (pu::fTitle));
            knob.value = juce::String (c.getString (pu::fValueText));
            knob.colour = colour;
            knob.position = c.getFloat (pu::fValue, -1.0f);
            knob.round = c.getBool (pu::fRound, true);
            knob.bipolar = c.getBool (pu::fBipolar);
            knob.modulation = pu::floatsOf (c.getList (pu::fModulation));
            PushDrawing::knob (g, area, knob);
            break;
        }
        case pu::Command::slider:
            PushDrawing::slider (g, area, c.getFloat (pu::fValue), c.getBool (pu::fVertical), colour, c.getBool (pu::fBipolar),
                                 juce::String (c.getString (pu::fLabel)), juce::String (c.getString (pu::fValueText)),
                                 pu::floatsOf (c.getList (pu::fModulation)));
            break;
        case pu::Command::upperLabel:
        case pu::Command::lowerLabel:
        {
            PushButtonInfo button;
            button.label = juce::String (c.getString (pu::fLabel));
            button.colour = resolve ((uint32_t) c.getInt (pu::fColour), trackColour, ShepherdColours::white);
            button.highlighted = c.getBool (pu::fHighlighted);
            if ((pu::Command) c.getInt (pu::fCommand) == pu::Command::upperLabel)
                PushDrawing::upperLabel (g, area, button);
            else
                PushDrawing::lowerLabel (g, area, button);
            break;
        }
        case pu::Command::text:
            PushDrawing::text (g, juce::String (c.getString (pu::fText)), area, c.getFloat (pu::fSize, 13.0f),
                               resolve ((uint32_t) c.getInt (pu::fColour), trackColour, ShepherdColours::white),
                               juce::Justification ((int) c.getInt (pu::fJustification, juce::Justification::centredLeft)), c.getBool (pu::fBold));
            break;
        case pu::Command::waveform:
        {
            std::vector<float> peaks;
            for (const auto& p : c.getList (pu::fPeaks))
                peaks.push_back ((float) p.getNumber());
            PushDrawing::waveform (g, peaks, area, colour, { c.getFloat (pu::fLitStart, 0.0f), c.getFloat (pu::fLitEnd, 1.0f) },
                                   resolve ((uint32_t) c.getInt (pu::fDimColour), trackColour, ShepherdColours::grayDark));
            break;
        }
        case pu::Command::meter:
            PushDrawing::meter (g, area, c.getFloat (pu::fLevel), c.getBool (pu::fVertical, true));
            break;
        case pu::Command::listRow:
            PushDrawing::listRow (g, area, juce::String (c.getString (pu::fText)), c.getBool (pu::fSelected), c.getBool (pu::fChecked), c.getBool (pu::fHeader));
            break;
        default:
            break;  // Unknown commands (newer protocol versions) are left out
    }
}
