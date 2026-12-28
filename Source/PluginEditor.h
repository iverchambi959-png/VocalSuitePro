#pragma once
#include "PluginProcessor.h"
#include "CustomLookAndFeel.h"

class VocalSuiteEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int W = 860, H = 956;
    explicit VocalSuiteEditor(VocalSuiteProcessor&);
    ~VocalSuiteEditor() override;
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xfff4f5f7)); }
    void resized() override;

private:
    // Fixed-size canvas, scaled as a whole when the window is resized
    struct Canvas : juce::Component {
        VocalSuiteEditor& e;
        explicit Canvas(VocalSuiteEditor& owner) : e(owner) {}
        void paint(juce::Graphics& g) override { e.paintRack(g); }
        void mouseDown(const juce::MouseEvent& m) override { e.eqMouse(m, 0); }
        void mouseDrag(const juce::MouseEvent& m) override { e.eqMouse(m, 1); }
        void mouseUp(const juce::MouseEvent& m) override { e.eqMouse(m, 2); }
    };
    struct Knob {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> link;
    };

    void timerCallback() override;
    void paintRack(juce::Graphics&);
    void paintScreens(juce::Graphics&);
    void eqMouse(const juce::MouseEvent&, int);
    void knob(P::Id, const juce::String&, juce::Rectangle<int>, KnobStyle, juce::uint32 cap, juce::uint32 text);
    void toggle(P::Id, const juce::String&, juce::Rectangle<int>, bool lever, juce::uint32 text = 0xffffffff);
    void combo(P::Id, juce::Rectangle<int>);
    void loadPreset(int);
    void chooseFile(bool save);

    VocalSuiteProcessor& proc;
    RackLookAndFeel lnf;
    Canvas canvas { *this };
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<juce::ToggleButton> toggles;
    juce::OwnedArray<juce::ComboBox> combos;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonLinks;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboLinks;

    juce::TextButton presetName, prev { "<" }, next { ">" }, save { "SAVE" }, ab { "A/B: A" };
    juce::Slider mix { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixLink;
    std::unique_ptr<juce::FileChooser> chooser;
    int preset = 0, slot = 0;
    std::array<juce::ValueTree, 2> states;

    juce::dsp::FFT fft { 11 };
    juce::dsp::WindowingFunction<float> window { 2048, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, 2048> samples {};
    std::array<float, 4096> spectrum {};
    std::array<float, 1024> smoothed {};
    std::array<float, 185> inHist {}, outHist {}, echoHist {};
    float needle = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VocalSuiteEditor)
};
