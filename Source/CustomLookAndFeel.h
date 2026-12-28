#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

enum KnobStyle { Stepped, Metal, Bakelite, Ring, Retro };

class RackLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RackLookAndFeel()
    {
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff11151a));
        setColour(juce::ComboBox::textColourId, juce::Colours::white);
        setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff4a525c));
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff1e2229));
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos,
                          float start, float end, juce::Slider& s) override
    {
        const int style = (int) s.getProperties().getWithDefault("style", Metal);
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat();
        const float r = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 8.0f;
        const auto c = area.getCentre();
        const float angle = start + pos * (end - start);
        const auto colour = s.findColour(juce::Slider::rotarySliderFillColourId);
        const auto circle = [&](float radius) { return juce::Rectangle<float>(radius * 2, radius * 2).withCentre(c); };

        if (style == Ring)
        {
            juce::Path arc;
            arc.addCentredArc(c.x, c.y, r + 4, r + 4, 0, start, angle, true);
            g.setColour(juce::Colour(0xff00a8e8));
            g.strokePath(arc, juce::PathStrokeType(3.0f));
        }
        else
        {
            g.setColour((style == Retro || style == Bakelite) ? juce::Colour(0xff222222) : juce::Colours::white.withAlpha(0.7f));
            for (int i = 0; i <= 10; ++i) {
                const float a = start + (end - start) * (float) i / 10.0f;
                g.drawLine({ c.getPointOnCircumference(r + 3, a), c.getPointOnCircumference(r + 7, a) }, 1.2f);
            }
        }
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillEllipse(circle(r).translated(0, 3));

        const auto body = style == Bakelite || style == Retro ? juce::Colour(0xff17171a)
                        : style == Ring ? juce::Colour(0xff2a2f37) : juce::Colour(0xffc9ced4);
        g.setGradientFill({ body.brighter(0.35f), c.x, c.y - r, body.darker(0.4f), c.x, c.y + r, false });
        g.fillEllipse(circle(r));
        if (style == Stepped)
            for (int i = 0; i < 18; ++i) {
                const float a = angle + (float) i * juce::MathConstants<float>::twoPi / 18.0f;
                g.setColour(colour.darker(0.6f));
                g.drawLine({ c.getPointOnCircumference(r * 0.72f, a), c.getPointOnCircumference(r, a) }, 2.5f);
            }
        const float cap = r * (style == Bakelite ? 0.55f : 0.68f);
        const auto top = style == Bakelite ? body.brighter(0.1f) : style == Retro ? juce::Colour(0xffe8e1d0) : colour;
        g.setGradientFill({ top.brighter(0.3f), c.x, c.y - cap, top.darker(0.3f), c.x, c.y + cap, false });
        g.fillEllipse(circle(cap));
        g.setColour(style == Retro ? juce::Colours::black : juce::Colours::white);
        g.drawLine({ c.getPointOnCircumference(cap * 0.2f, angle), c.getPointOnCircumference(cap * 0.95f, angle) }, 2.5f);
    }

    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        const bool on = b.getToggleState();
        auto area = b.getLocalBounds().toFloat().reduced(2);
        if ((bool) b.getProperties().getWithDefault("lever", false))
        {
            auto text = area.removeFromBottom(13);
            const auto c = area.getCentre();
            g.setColour(juce::Colour(0xff777d84));
            g.fillEllipse(juce::Rectangle<float>(16, 16).withCentre(c));
            g.setColour(juce::Colour(0xffe4e7ea));
            g.drawLine(c.x, c.y, c.x, c.y + (on ? -11.0f : 11.0f), 5.0f);
            g.setColour(b.findColour(juce::ToggleButton::textColourId));
            g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
            g.drawText(b.getButtonText(), text, juce::Justification::centred);
            return;
        }
        g.setColour(on ? juce::Colour(0xff4fd8ff) : juce::Colour(0xff4a525c));
        g.fillRoundedRectangle(area, 4.0f);
        g.setColour(on ? juce::Colours::black : juce::Colours::white);
        g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
        g.drawText(b.getButtonText(), area, juce::Justification::centred);
    }
};
