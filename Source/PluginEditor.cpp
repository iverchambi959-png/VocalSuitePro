#include "PluginEditor.h"

namespace {
const juce::Rectangle<int> pitchScreen(225, 140, 370, 130), eqScreen(24, 540, 188, 135),
    meterArea(240, 540, 172, 105), revScreen(440, 540, 188, 105), echoScreen(648, 540, 188, 95);
const char* const presetNames[] = { "DEFAULT VOCAL - POP LEAD", "WARM BALLAD", "RAP FORWARD" };
constexpr juce::uint32 white = 0xffffffff, ink = 0xff222222, cyan = 0xff00a8e8;
float freqToX(float f) { return (float) eqScreen.getX() + (float) eqScreen.getWidth() * std::log(f / 20.0f) / std::log(1000.0f); }
float dbToY(float db) { return (float) eqScreen.getCentreY() - db / 20.0f * (float) eqScreen.getHeight() * 0.5f; }
}

VocalSuiteEditor::VocalSuiteEditor(VocalSuiteProcessor& p) : AudioProcessorEditor(p), proc(p)
{
    setLookAndFeel(&lnf);
    addAndMakeVisible(canvas);
    // Preamp
    knob(P::micGain, "MIC GAIN dB", { 48, 135, 105, 95 }, Stepped, 0xffc0392b, white);
    knob(P::outTrim, "OUTPUT TRIM", { 112, 222, 90, 82 }, Stepped, 0xff2d6fb5, white);
    knob(P::tone, "TONE", { 25, 300, 80, 80 }, Metal, 0xff8d949c, white);
    knob(P::drive, "DRIVE", { 115, 300, 80, 80 }, Metal, 0xff8d949c, white);
    toggle(P::phase, "PHASE", { 30, 388, 74, 24 }, false);
    toggle(P::phantom, "+48V", { 118, 388, 74, 24 }, false);
    toggle(P::preLowCut, "LOW CUT", { 30, 420, 74, 52 }, true);
    toggle(P::eqIn, "EQ IN/OUT", { 118, 420, 74, 52 }, true);
    // Pitch
    combo(P::key, { 225, 288, 80, 24 });
    combo(P::scale, { 312, 288, 140, 24 });
    toggle(P::tuneOn, "AUTO-TUNE ON", { 480, 286, 115, 28 }, false);
    const P::Id tune[] = { P::retune, P::humanize, P::detune, P::formant, P::vibrato, P::amount };
    const char* tuneNames[] = { "RETUNE SPEED", "HUMANIZE", "DETUNE", "FORMANT", "NATURAL VIBRATO", "CORRECTION" };
    for (int i = 0; i < 6; ++i)
        knob(tune[i], tuneNames[i], { 225 + (i % 3) * 128, 320 + (i / 3) * 80, 114, 78 }, Metal, 0xffaab1b9, white);
    // Air
    knob(P::airGain, "AIR GAIN", { 664, 135, 130, 140 }, Metal, 0xff1d63b8, white);
    combo(P::airFreq, { 626, 315, 100, 24 });
    knob(P::airWidth, "WIDTH", { 738, 285, 90, 90 }, Metal, 0xff1d63b8, white);
    knob(P::airTrim, "OUTPUT TRIM", { 684, 385, 90, 90 }, Metal, 0xff1d63b8, white);
    // EQ
    const P::Id eq[] = { P::eqFreq, P::eqGain, P::eqQ, P::hpf, P::lowCut, P::airBoost };
    const char* eqNames[] = { "FREQ", "GAIN", "Q", "HPF", "LOW CUT", "AIR BOOST" };
    for (int i = 0; i < 6; ++i)
        knob(eq[i], eqNames[i], { 26 + (i % 2) * 96, 684 + (i / 2) * 72, 88, 70 }, Ring, 0xff2a2f37, white);
    // Dynamics
    knob(P::compGain, "GAIN", { 229, 665, 96, 105 }, Bakelite, ink, ink);
    knob(P::peakRed, "PEAK REDUCTION", { 325, 665, 96, 105 }, Bakelite, ink, ink);
    toggle(P::limit, "COMP/LIMIT", { 232, 780, 90, 52 }, true, ink);
    toggle(P::dynOn, "POWER", { 330, 780, 90, 52 }, true, ink);
    combo(P::meter, { 276, 850, 100, 24 });
    // Reverb
    const P::Id rev[] = { P::revDecay, P::revSize, P::preDelay, P::damping, P::diffusion, P::revMix };
    const char* revNames[] = { "DECAY", "SIZE", "PRE-DELAY", "DAMPING", "DIFFUSION", "MIX" };
    for (int i = 0; i < 6; ++i)
        knob(rev[i], revNames[i], { 442 + (i % 2) * 96, 653 + (i / 2) * 70, 88, 68 }, Ring, 0xff203f57, white);
    combo(P::revMode, { 476, 868, 116, 22 });
    // Delay
    knob(P::dlyTime, "TIME", { 646, 645, 90, 80 }, Retro, ink, ink);
    toggle(P::sync, "SYNC", { 750, 660, 75, 52 }, true, ink);
    knob(P::feedback, "FEEDBACK", { 646, 725, 90, 80 }, Retro, ink, ink);
    combo(P::satType, { 736, 752, 98, 24 });
    knob(P::dlyTone, "TONE", { 646, 805, 90, 80 }, Retro, ink, ink);
    knob(P::dlyMix, "MIX", { 742, 805, 90, 80 }, Retro, ink, ink);
    // Global
    toggle(P::bypass, "BYPASS", { 24, 918, 90, 26 }, false);
    toggle(P::oversample, "OVERSAMPLING 2x", { 700, 918, 136, 26 }, false);
    for (auto* c : std::initializer_list<juce::Component*> { &presetName, &prev, &next, &save, &ab, &mix })
        canvas.addAndMakeVisible(c);
    presetName.setBounds(370, 34, 290, 30); presetName.setButtonText(presetNames[0]);
    prev.setBounds(664, 34, 30, 30); next.setBounds(696, 34, 30, 30); save.setBounds(740, 34, 70, 30);
    ab.setBounds(130, 918, 80, 26); mix.setBounds(480, 918, 200, 26);
    mix.setColour(juce::Slider::textBoxTextColourId, juce::Colour(ink));
    mixLink = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, P::ids[P::mix], mix);
    mix.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v)) + "%"; };
    mix.updateText();

    prev.onClick = [this] { loadPreset(preset + 2); };
    next.onClick = [this] { loadPreset(preset + 1); };
    save.onClick = [this] { chooseFile(true); };
    presetName.onClick = [this] { chooseFile(false); };
    ab.onClick = [this] {
        states[(size_t) slot] = proc.apvts.copyState();
        slot ^= 1;
        if (states[(size_t) slot].isValid()) proc.apvts.replaceState(states[(size_t) slot].createCopy());
        ab.setButtonText(slot == 0 ? "A/B: A" : "A/B: B");
    };

    setResizable(true, true);
    setResizeLimits(W / 2, H / 2, W * 3 / 2, H * 3 / 2);
    getConstrainer()->setFixedAspectRatio((double) W / H);
    setSize(W * 4 / 5, H * 4 / 5);
    startTimerHz(30);
}

VocalSuiteEditor::~VocalSuiteEditor() { stopTimer(); setLookAndFeel(nullptr); }

void VocalSuiteEditor::resized()
{
    canvas.setBounds(0, 0, W, H);
    canvas.setTransform(juce::AffineTransform::scale((float) getWidth() / (float) W));
}

void VocalSuiteEditor::knob(P::Id id, const juce::String& text, juce::Rectangle<int> r, KnobStyle style,
                            juce::uint32 cap, juce::uint32 textColour)
{
    auto* k = knobs.add(new Knob());
    k->label.setText(text, juce::dontSendNotification);
    k->label.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    k->label.setJustificationType(juce::Justification::centred);
    k->label.setColour(juce::Label::textColourId, juce::Colour(textColour));
    k->slider.getProperties().set("style", (int) style);
    k->slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(cap));
    k->slider.setPopupDisplayEnabled(true, false, this);
    k->link = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, P::ids[id], k->slider);
    canvas.addAndMakeVisible(k->slider);
    canvas.addAndMakeVisible(k->label);
    k->label.setBounds(r.removeFromBottom(14));
    k->slider.setBounds(r);
}

void VocalSuiteEditor::toggle(P::Id id, const juce::String& text, juce::Rectangle<int> r, bool lever, juce::uint32 colour)
{
    auto* b = toggles.add(new juce::ToggleButton(text));
    b->getProperties().set("lever", lever);
    b->setColour(juce::ToggleButton::textColourId, juce::Colour(colour));
    b->setBounds(r);
    canvas.addAndMakeVisible(b);
    buttonLinks.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, P::ids[id], *b));
}

void VocalSuiteEditor::combo(P::Id id, juce::Rectangle<int> r)
{
    auto* c = combos.add(new juce::ComboBox());
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(proc.apvts.getParameter(P::ids[id])))
        c->addItemList(choice->choices, 1);
    c->setBounds(r);
    canvas.addAndMakeVisible(c);
    comboLinks.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc.apvts, P::ids[id], *c));
}

void VocalSuiteEditor::loadPreset(int index)
{
    preset = index % 3;
    proc.applyPreset(preset);
    presetName.setButtonText(presetNames[preset]);
}

void VocalSuiteEditor::chooseFile(bool saving)
{
    chooser = std::make_unique<juce::FileChooser>(saving ? "Save preset" : "Load preset",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.vsp");
    const int flags = juce::FileBrowserComponent::canSelectFiles
        | (saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                  : juce::FileBrowserComponent::openMode);
    chooser->launchAsync(flags, [this, saving](const juce::FileChooser& fc) {
        auto file = fc.getResult();
        if (file == juce::File()) return;
        if (saving) {
            file = file.withFileExtension("vsp");
            if (auto xml = proc.apvts.copyState().createXml())
                if (! xml->writeTo(file)) return;
        } else {
            auto xml = juce::XmlDocument::parse(file);
            if (xml == nullptr || ! xml->hasTagName("STATE")) return;
            proc.apvts.replaceState(juce::ValueTree::fromXml(*xml));
        }
        presetName.setButtonText(file.getFileNameWithoutExtension());
    });
}

void VocalSuiteEditor::eqMouse(const juce::MouseEvent& m, int stage)
{
    if (! eqScreen.contains(m.getMouseDownPosition())) return;
    auto* f = proc.apvts.getParameter(P::ids[P::eqFreq]);
    auto* g = proc.apvts.getParameter(P::ids[P::eqGain]);
    if (stage == 0) { f->beginChangeGesture(); g->beginChangeGesture(); }
    if (stage == 2) { f->endChangeGesture(); g->endChangeGesture(); return; }
    const float x = juce::jlimit(0.0f, 1.0f, (float) (m.x - eqScreen.getX()) / (float) eqScreen.getWidth());
    const float db = (float) (eqScreen.getCentreY() - m.y) / ((float) eqScreen.getHeight() * 0.5f) * 20.0f;
    f->setValueNotifyingHost(f->convertTo0to1(juce::jlimit(100.0f, 12000.0f, 20.0f * std::pow(1000.0f, x))));
    g->setValueNotifyingHost(g->convertTo0to1(juce::jlimit(-18.0f, 18.0f, db)));
}

void VocalSuiteEditor::timerCallback()
{
    {
        const auto scope = proc.fifo.read(proc.fifo.getNumReady());
        scope.forEach([this](int i) {
            std::move(samples.begin() + 1, samples.end(), samples.begin());
            samples.back() = proc.fifoData[(size_t) i];
        });
    }
    spectrum.fill(0);
    std::copy(samples.begin(), samples.end(), spectrum.begin());
    window.multiplyWithWindowingTable(spectrum.data(), 2048);
    fft.performFrequencyOnlyForwardTransform(spectrum.data());
    for (size_t i = 0; i < smoothed.size(); ++i)
        smoothed[i] = juce::jmax(spectrum[i] / 512.0f, smoothed[i] * 0.82f);

    const auto push = [](std::array<float, 185>& h, float v) { std::move(h.begin() + 1, h.end(), h.begin()); h.back() = v; };
    push(inHist, proc.inNote.load());
    push(outHist, proc.outNote.load());
    push(echoHist, proc.delayPeak.load());

    const int mode = (int) proc.apvts.getRawParameterValue(P::ids[P::meter])->load();
    const float level = proc.outDb.load() + (mode == 1 ? 18.0f : 12.0f);
    const float target = mode == 0 ? 1.0f - proc.grDb.load() / 20.0f : (level + 20.0f) / 23.0f;
    needle += (juce::jlimit(0.0f, 1.0f, target) - needle) * 0.3f;

    for (auto r : { pitchScreen, eqScreen, meterArea, revScreen, echoScreen })
        canvas.repaint(r);
}

void VocalSuiteEditor::paintRack(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xfff4f5f7));
    g.setColour(juce::Colour(ink));
    g.setFont(juce::FontOptions(28.0f, juce::Font::bold));
    g.drawText("VocalSuite Pro", 24, 24, 300, 32, juce::Justification::left);
    g.setFont(juce::FontOptions(11.0f));
    g.drawText("ALL-IN-ONE VOCAL PROCESSOR", 24, 58, 300, 16, juce::Justification::left);
    g.drawText("MIX", 440, 918, 40, 26, juce::Justification::left);

    const auto panel = [&g](int x, int y, int w, int h, juce::uint32 colour, const char* title, juce::uint32 text) {
        const auto r = juce::Rectangle<int>(x, y, w, h).toFloat();
        const juce::Colour c(colour);
        g.setGradientFill({ c.brighter(0.08f), r.getX(), r.getY(), c.darker(0.12f), r.getX(), r.getBottom(), false });
        g.fillRoundedRectangle(r, 7.0f);
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        for (int line = y + 3; line < y + h - 3; line += 3) g.drawHorizontalLine(line, r.getX() + 2, r.getRight() - 2);
        g.setColour(juce::Colour(text));
        g.setFont(juce::FontOptions(17.0f, juce::Font::bold));
        g.drawText(title, x, y + 6, w, 24, juce::Justification::centred);
        g.setColour(juce::Colour(0xff9aa0a6));
        for (int sx : { x + 6, x + w - 16 })
            for (int sy : { y + 8, y + h - 16 }) g.fillEllipse((float) sx, (float) sy, 10.0f, 10.0f);
    };
    panel(16, 100, 190, 390, 0xff2e3842, "PREAMP", white);
    panel(210, 100, 400, 390, 0xff1e2229, "AUTO-TUNE", white);
    panel(614, 100, 230, 390, 0xff1d63b8, "AIR", white);
    panel(16, 500, 204, 404, 0xff24222b, "VOX EQ", white);
    panel(224, 500, 204, 404, 0xffb8bcc2, "DYN", ink);
    panel(432, 500, 204, 404, 0xff162a3a, "REVERB", white);
    panel(640, 500, 204, 404, 0xff4a3728, "DELAY", white);
    g.setColour(juce::Colour(0xffc9b79c));
    g.fillRoundedRectangle(646.0f, 536.0f, 192.0f, 362.0f, 5.0f);
    g.setColour(juce::Colours::white);
    g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    g.drawText("AIR BAND FREQ", 626, 340, 100, 16, juce::Justification::centred);
    paintScreens(g);
}

void VocalSuiteEditor::paintScreens(juce::Graphics& g)
{
    const auto value = [this](P::Id id) { return proc.apvts.getRawParameterValue(P::ids[id])->load(); };
    for (auto r : { pitchScreen, eqScreen, revScreen, echoScreen }) {
        g.setColour(juce::Colour(0xff0b1117));
        g.fillRoundedRectangle(r.toFloat(), 4.0f);
    }

    // Pitch graph: grey = detected, cyan = corrected (2 octaves, C3 to C5)
    g.setColour(juce::Colours::white.withAlpha(0.08f));
    for (int i = 1; i < 12; ++i)
        g.drawHorizontalLine(pitchScreen.getY() + i * pitchScreen.getHeight() / 12, 225.0f, 595.0f);
    for (auto* h : { &inHist, &outHist }) {
        g.setColour(h == &inHist ? juce::Colours::grey : juce::Colour(cyan));
        for (size_t i = 1; i < h->size(); ++i)
            if ((*h)[i] > 0 && (*h)[i - 1] > 0) {
                const auto y = [](float n) { return 270.0f - juce::jlimit(0.0f, 1.0f, (n - 48.0f) / 24.0f) * 130.0f; };
                g.drawLine(223.0f + (float) i * 2, y((*h)[i - 1]), 225.0f + (float) i * 2, y((*h)[i]), 1.8f);
            }
    }

    // Spectrum and EQ curve
    const double sr = proc.sampleRate.load();
    using C = juce::dsp::IIR::Coefficients<float>;
    const auto gain = [](float db) { return juce::Decibels::decibelsToGain(db); };
    const C::Ptr filters[] = {
        C::makeHighPass(sr, value(P::hpf)),
        C::makeLowShelf(sr, 200.0f, 0.707f, gain(-value(P::lowCut))),
        C::makePeakFilter(sr, value(P::eqFreq), value(P::eqQ), gain(value(P::eqGain))),
        C::makeHighShelf(sr, 10000.0f, 0.707f, gain(value(P::airBoost))) };
    juce::Path curve, spec;
    spec.startNewSubPath((float) eqScreen.getX(), (float) eqScreen.getBottom());
    for (int x = 0; x <= eqScreen.getWidth(); x += 2) {
        const double f = 20.0 * std::pow(1000.0, (double) x / eqScreen.getWidth());
        double mag = 1.0;
        for (auto& c : filters) mag *= c->getMagnitudeForFrequency(f, sr);
        const float px = (float) (eqScreen.getX() + x);
        const float y = juce::jlimit((float) eqScreen.getY(), (float) eqScreen.getBottom(),
                                     dbToY(juce::Decibels::gainToDecibels((float) mag)));
        if (x == 0) curve.startNewSubPath(px, y); else curve.lineTo(px, y);
        const int bin = juce::jlimit(0, 1023, (int) (f * 2048.0 / sr));
        const float level = juce::jlimit(0.0f, 1.0f, (juce::Decibels::gainToDecibels(smoothed[(size_t) bin]) + 80.0f) / 80.0f);
        spec.lineTo(px, (float) eqScreen.getBottom() - level * (float) eqScreen.getHeight());
    }
    spec.lineTo((float) eqScreen.getRight(), (float) eqScreen.getBottom());
    spec.closeSubPath();
    g.setColour(juce::Colour(cyan).withAlpha(0.25f));
    g.fillPath(spec);
    g.setColour(juce::Colour(cyan));
    g.strokePath(curve, juce::PathStrokeType(2.0f));
    g.setColour(juce::Colours::orange);
    g.fillEllipse(juce::Rectangle<float>(10, 10).withCentre({ freqToX(value(P::eqFreq)), dbToY(value(P::eqGain)) }));

    // Vintage-style meter
    g.setGradientFill({ juce::Colour(0xffffe2a0), 326.0f, 640.0f, juce::Colour(0xffc98a35), 240.0f, 540.0f, true });
    g.fillRoundedRectangle(meterArea.toFloat(), 6.0f);
    const juce::Point<float> pivot(326.0f, 638.0f);
    g.setColour(juce::Colour(ink));
    for (int i = 0; i <= 10; ++i) {
        const float a = -0.8f + 0.16f * (float) i;
        g.drawLine({ pivot.getPointOnCircumference(70, a), pivot.getPointOnCircumference(78, a) }, 1.5f);
    }
    g.drawLine({ pivot, pivot.getPointOnCircumference(74, -0.8f + 1.6f * needle) }, 2.0f);
    g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    g.drawText(value(P::meter) < 0.5f ? "GR" : "VU", 300, 602, 52, 18, juce::Justification::centred);

    // Reverb readout and tail (illustration driven by the parameters)
    g.setColour(juce::Colour(0xff6fd3ff));
    g.setFont(juce::FontOptions(11.0f));
    g.drawText("DECAY " + juce::String(juce::roundToInt(value(P::revDecay))) + "   SIZE "
                 + juce::String(juce::roundToInt(value(P::revSize))) + "   PRE "
                 + juce::String(juce::roundToInt(value(P::preDelay))) + " ms",
               revScreen.reduced(6).removeFromTop(14), juce::Justification::left);
    const int startX = revScreen.getX() + (int) (value(P::preDelay) * 0.2f);
    for (int x = startX; x < revScreen.getRight() - 2; x += 2) {
        const float t = (float) (x - startX) / (20.0f + value(P::revDecay) * 1.2f);
        const float h = 70.0f * std::exp(-t) * (0.7f + 0.3f * std::sin((float) x * 1.7f));
        g.drawVerticalLine(x, 640.0f - h, 640.0f);
    }

    // Echo level history and pilot light
    g.setColour(juce::Colour(0xffe8c07a));
    for (size_t i = 0; i < echoHist.size(); ++i) {
        const float h = juce::jmin(45.0f, 1.0f + echoHist[i] * 90.0f);
        g.drawVerticalLine(echoScreen.getX() + 2 + (int) i, 587.0f - h, 587.0f + h);
    }
    g.setColour(juce::Colour(0xffff3b30));
    g.fillEllipse(822.0f, 640.0f, 11.0f, 11.0f);
}
