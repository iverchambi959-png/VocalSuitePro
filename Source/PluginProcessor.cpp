#include "PluginProcessor.h"
#include "PluginEditor.h"

using Coeffs = juce::dsp::IIR::ArrayCoefficients<float>;
static float dbToGain(float db) { return juce::Decibels::decibelsToGain(db); }

juce::AudioProcessorValueTreeState::ParameterLayout VocalSuiteProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
#define ADD_F(i,n,lo,hi,d) { juce::NormalisableRange<float> r((float) lo, (float) hi); \
    if (P::i == P::eqFreq || P::i == P::dlyTone || P::i == P::hpf) r.setSkewForCentre(std::sqrt((float) lo * (float) hi)); \
    if (P::i == P::micGain) r.interval = 5.0f; \
    l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { #i, 1 }, n, r, (float) d)); }
#define ADD_B(i,n,d) l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { #i, 1 }, n, d));
#define ADD_C(i,n,c,d) l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { #i, 1 }, n, juce::StringArray::fromTokens(c, ",", ""), d));
    VSP_FLOATS(ADD_F) VSP_BOOLS(ADD_B) VSP_CHOICES(ADD_C)
    return l;
}

VocalSuiteProcessor::VocalSuiteProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                      .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "STATE", createLayout())
{
    for (int i = 0; i < P::count; ++i)
        raw[(size_t) i] = apvts.getRawParameterValue(P::ids[i]);
}

bool VocalSuiteProcessor::isBusesLayoutSupported(const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void VocalSuiteProcessor::prepareToPlay(double newRate, int block)
{
    fs = newRate; sampleRate = newRate; maxBlock = juce::jmax(1, block);
    const auto ch = (juce::uint32) juce::jmax(1, getTotalNumOutputChannels());
    const juce::dsp::ProcessSpec spec { fs, (juce::uint32) maxBlock, ch };

    os = std::make_unique<juce::dsp::Oversampling<float>>((size_t) ch, (size_t) 1,
            juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    os->initProcessing((size_t) maxBlock);

    updateFilters(); // set the filter order before prepare
    for (auto* f : { &preHp, &preTone, &formantF, &hpfF, &lowF, &bellF, &boostF, &airF })
        f->prepare(spec);
    for (auto* g : { &micGain, &outTrim, &airTrim }) { g->prepare(spec); g->setRampDurationSeconds(0.02); }

    for (auto& r : ring) r.assign(ringSize, 0.0f);
    decim = juce::jmax(1, juce::roundToInt(fs / 48000.0));
    const int maxLag = (int) (fs / decim / 70.0) + 2;
    ana.assign((size_t) (anaWindow + maxLag), 0.0f);
    frame = ana;
    diff.assign((size_t) maxLag, 0.0f);
    pitchLatency = juce::roundToInt(fs * 0.015);
    grain = grainTarget = (float) pitchLatency * 1.6f;
    ringPos = anaPos = anaCount = decimCount = 0;
    detectedHz = shift = targetShift = slowNote = held = grainPhase = env = slowEnv = 0;

    reverb.prepare(spec); reverb.reset();
    preLine.prepare(spec); preLine.setMaximumDelayInSamples((int) (fs * 0.25) + 4);
    echoLine.prepare(spec); echoLine.setMaximumDelayInSamples((int) (fs * 4.0) + 4);
    preLine.reset(); echoLine.reset();
    for (int s = 0; s < 2; ++s)
        for (int c = 0; c < 2; ++c)
            diffusers[(size_t) s][(size_t) c].prepare((int) (fs * (s == 0 ? 0.0131 : 0.0089)) + c * 23);
    wetBuffer.setSize((int) ch, maxBlock);
    echoTime.reset(fs, 0.15);
    echoTime.setCurrentAndTargetValue(v(P::dlyTime) * 0.001f * (float) fs);
    toneState = {};

    dryWet.prepare(spec);
    osWasOn = v(P::oversample) > 0.5f;
    latency = pitchLatency + (osWasOn ? juce::roundToInt(os->getLatencyInSamples()) : 0);
    dryWet.setWetLatency((float) latency.load());
    setLatencySamples(latency.load());
}

void VocalSuiteProcessor::updateFilters()
{
    const auto safe = [this](float f) { return juce::jmin(f, (float) fs * 0.45f); };
    *preHp.state = Coeffs::makeHighPass(fs, v(P::preLowCut) > 0.5f ? 80.0f : 10.0f, 0.707f);
    *preTone.state = Coeffs::makePeakFilter(fs, 1600.0f, 0.6f, dbToGain(v(P::eqIn) > 0.5f ? v(P::tone) : 0.0f));
    *formantF.state = Coeffs::makePeakFilter(fs, safe(1200.0f * std::pow(2.0f, v(P::formant) / 12.0f)), 1.2f,
                                             dbToGain(std::abs(v(P::formant)) * 0.5f));
    *hpfF.state = Coeffs::makeHighPass(fs, v(P::hpf), 0.707f);
    *lowF.state = Coeffs::makeLowShelf(fs, 200.0f, 0.707f, dbToGain(-v(P::lowCut)));
    *bellF.state = Coeffs::makePeakFilter(fs, safe(v(P::eqFreq)), v(P::eqQ), dbToGain(v(P::eqGain)));
    *boostF.state = Coeffs::makeHighShelf(fs, safe(10000.0f), 0.707f, dbToGain(v(P::airBoost)));

    static const float airHz[] = { 60.0f, 2500.0f, 5000.0f, 10000.0f, 20000.0f, 40000.0f };
    const int band = (int) v(P::airFreq);
    const float q = 1.1f - v(P::airWidth) * 0.08f, gain = dbToGain(v(P::airGain) * (band == 0 ? 0.8f : 1.5f));
    if (band == 0) *airF.state = Coeffs::makeLowShelf(fs, airHz[0], q, gain);
    else           *airF.state = Coeffs::makeHighShelf(fs, safe(airHz[band]), q, gain);
}

void VocalSuiteProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    juce::dsp::AudioBlock<float> full(buffer);
    for (size_t pos = 0; pos < full.getNumSamples(); pos += (size_t) maxBlock)
    {
        auto chunk = full.getSubBlock(pos, juce::jmin((size_t) maxBlock, full.getNumSamples() - pos));
        processChunk(chunk);
    }
}

void VocalSuiteProcessor::processChunk(juce::dsp::AudioBlock<float>& block)
{
    updateFilters();
    const bool osOn = v(P::oversample) > 0.5f;
    if (osOn != osWasOn)
    {
        osWasOn = osOn;
        os->reset();
        latency = pitchLatency + (osOn ? juce::roundToInt(os->getLatencyInSamples()) : 0);
        dryWet.setWetLatency((float) latency.load());
        triggerAsyncUpdate();
    }
    dryWet.setWetMixProportion(v(P::bypass) > 0.5f ? 0.0f : v(P::mix) * 0.01f);
    dryWet.pushDrySamples(block);

    juce::dsp::ProcessContextReplacing<float> ctx(block);
    preamp(block);
    pitch(block);
    for (auto* f : { &formantF, &hpfF, &lowF, &bellF, &boostF }) f->process(ctx);

    { // analyser feed
        const auto scope = fifo.write(juce::jmin((int) block.getNumSamples(), fifo.getFreeSpace()));
        int n = 0;
        scope.forEach([&](int i) { fifoData[(size_t) i] = block.getSample(0, n++); });
    }

    compressor(block);
    reverbStage(block);
    delayStage(block);
    airF.process(ctx);
    airTrim.setGainDecibels(v(P::airTrim));
    airTrim.process(ctx);

    float peak = 0;
    for (size_t c = 0; c < block.getNumChannels(); ++c)
        for (size_t i = 0; i < block.getNumSamples(); ++i)
            peak = juce::jmax(peak, std::abs(block.getSample((int) c, (int) i)));
    outDb = juce::Decibels::gainToDecibels(peak, -60.0f);
    dryWet.mixWetSamples(block);
}

void VocalSuiteProcessor::preamp(juce::dsp::AudioBlock<float>& block)
{
    juce::dsp::ProcessContextReplacing<float> ctx(block);
    micGain.setGainDecibels(v(P::micGain));
    micGain.process(ctx);

    const float k = 1.0f + v(P::drive) * 0.7f, bias = 0.12f, offset = std::tanh(bias);
    const float norm = std::pow(k, -0.7f), sign = v(P::phase) > 0.5f ? -1.0f : 1.0f;
    const auto saturate = [=](juce::dsp::AudioBlock<float>& b) {
        for (size_t c = 0; c < b.getNumChannels(); ++c) {
            auto* d = b.getChannelPointer(c);
            for (size_t i = 0; i < b.getNumSamples(); ++i)
                d[i] = sign * norm * (std::tanh(k * d[i] + bias) - offset);
        }
    };
    if (osWasOn) { auto up = os->processSamplesUp(block); saturate(up); os->processSamplesDown(block); }
    else saturate(block);

    preHp.process(ctx);
    preTone.process(ctx);
    outTrim.setGainDecibels(v(P::outTrim));
    outTrim.process(ctx);
}

// YIN, then scale quantisation
void VocalSuiteProcessor::detectPitch()
{
    const int size = (int) ana.size(), maxLag = (int) diff.size();
    const double rate = fs / decim;
    for (int i = 0; i < size; ++i) frame[(size_t) i] = ana[(size_t) ((anaPos + i) % size)];

    float energy = 0;
    for (int i = 0; i < anaWindow; ++i) energy += frame[(size_t) i] * frame[(size_t) i];
    detectedHz = 0;
    if (energy / anaWindow > 2.5e-5f)
    {
        float running = 0;
        diff[0] = 1.0f;
        for (int lag = 1; lag < maxLag; ++lag) {
            float sum = 0;
            for (int i = 0; i < anaWindow; ++i) {
                const float d = frame[(size_t) i] - frame[(size_t) (i + lag)];
                sum += d * d;
            }
            running += sum;
            diff[(size_t) lag] = running > 0 ? sum * (float) lag / running : 1.0f;
        }
        for (int lag = juce::jmax(2, (int) (rate / 1000.0)); lag < maxLag - 1; ++lag) {
            if (diff[(size_t) lag] >= 0.15f) continue;
            while (lag < maxLag - 2 && diff[(size_t) lag + 1] < diff[(size_t) lag]) ++lag;
            const float a = diff[(size_t) lag - 1], b = diff[(size_t) lag], c = diff[(size_t) lag + 1];
            const float den = a - 2 * b + c;
            const float exact = (float) lag + (std::abs(den) > 1e-9f ? 0.5f * (a - c) / den : 0.0f);
            detectedHz = (float) rate / exact;
            break;
        }
    }

    if (detectedHz <= 0) { targetShift = 0; held = 0; inNote = 0; outNote = 0; return; }

    const float note = 69.0f + 12.0f * std::log2(detectedHz / 440.0f);
    const float dt = (float) (hop / rate);
    if (std::abs(note - slowNote) > 1.5f) { slowNote = note; held = 0; }
    else { slowNote += (note - slowNote) * (1.0f - std::exp(-dt / 0.15f)); held += dt; }

    static const int masks[] = { 0xAB5, 0x5AD, 0xFFF }; // major, natural minor, chromatic
    const int key = (int) v(P::key), mask = masks[(int) v(P::scale)];
    float best = std::round(slowNote), bestDist = 100.0f;
    for (int n = (int) slowNote - 2; n <= (int) slowNote + 3; ++n)
        if ((mask & (1 << (((n - key) % 12 + 12) % 12))) != 0 && std::abs((float) n - slowNote) < bestDist) {
            best = (float) n;
            bestDist = std::abs((float) n - slowNote);
        }

    const float target = best + (note - slowNote) * v(P::vibrato) * 0.01f + v(P::detune) * 0.01f;
    targetShift = (target - note) * v(P::amount) * 0.01f;
    inNote = note;
    outNote = note + (v(P::tuneOn) > 0.5f ? shift : 0.0f);

    const float period = (float) fs / detectedHz;
    const float half = period * juce::jmax(1.0f, std::round((float) pitchLatency * 0.8f / period));
    grainTarget = juce::jmin(2.0f * half, (float) pitchLatency * 1.95f);
}

void VocalSuiteProcessor::pitch(juce::dsp::AudioBlock<float>& block)
{
    const int channels = (int) block.getNumChannels();
    const bool on = v(P::tuneOn) > 0.5f;
    for (int i = 0; i < (int) block.getNumSamples(); ++i)
    {
        float mono = 0;
        for (int c = 0; c < channels; ++c) {
            const float x = block.getSample(c, i);
            ring[(size_t) c][(size_t) ringPos] = x;
            mono += x / (float) channels;
        }
        if (++decimCount >= decim) {
            decimCount = 0;
            ana[(size_t) anaPos] = mono;
            anaPos = (anaPos + 1) % (int) ana.size();
            if (++anaCount >= hop) { anaCount = 0; detectPitch(); }
        }

        const float tau = (v(P::retune) + v(P::humanize) * 2.0f * juce::jmin(1.0f, held)) * 0.001f;
        shift += (targetShift - shift) * (tau > 0.001f ? 1.0f - std::exp(-1.0f / (tau * (float) fs)) : 1.0f);
        grain += (grainTarget - grain) * 0.001f;
        const float ratio = std::pow(2.0f, shift / 12.0f);
        grainPhase += (1.0f - ratio) / grain;
        grainPhase -= std::floor(grainPhase);

        const auto read = [this](int c, float delay) {
            float p = (float) ringPos - delay;
            if (p < 0) p += (float) ringSize;
            const int a = (int) p;
            const float f = p - (float) a;
            return ring[(size_t) c][(size_t) (a % ringSize)] * (1 - f) + ring[(size_t) c][(size_t) ((a + 1) % ringSize)] * f;
        };
        for (int c = 0; c < channels; ++c)
        {
            float y = 0;
            if (on)
                for (int head = 0; head < 2; ++head) {
                    float ph = grainPhase + 0.5f * (float) head;
                    ph -= std::floor(ph);
                    const float s = std::sin(juce::MathConstants<float>::pi * ph);
                    y += s * s * read(c, (float) pitchLatency + (ph - 0.5f) * grain);
                }
            else y = read(c, (float) pitchLatency);
            block.setSample(c, i, y);
        }
        ringPos = (ringPos + 1) % ringSize;
    }
}

// Optical-style levelling: 10 ms attack, two-stage release that slows after long reduction
void VocalSuiteProcessor::compressor(juce::dsp::AudioBlock<float>& block)
{
    const bool on = v(P::dynOn) > 0.5f;
    const float threshold = -v(P::peakRed) * 0.45f;
    const float slope = 1.0f - 1.0f / (v(P::limit) > 0.5f ? 20.0f : 3.0f);
    const float makeup = dbToGain(v(P::compGain));
    const auto coef = [this](float s) { return std::exp(-1.0f / (s * (float) fs)); };
    const float att = coef(0.01f), fast = coef(0.06f), memUp = coef(0.4f), memDown = coef(2.0f);
    float last = 0;
    for (int i = 0; i < (int) block.getNumSamples(); ++i)
    {
        float level = 0;
        for (int c = 0; c < (int) block.getNumChannels(); ++c) level = juce::jmax(level, std::abs(block.getSample(c, i)));
        const float over = juce::Decibels::gainToDecibels(level, -100.0f) - threshold;
        const float want = on && over > 0 ? over * slope : 0.0f;
        slowEnv = want + (slowEnv - want) * (want > slowEnv ? memUp : memDown);
        if (want > env) env = want + (env - want) * att;
        else {
            const float floorDb = juce::jmax(want, slowEnv * 0.5f);
            env = floorDb + (env - floorDb) * (env > slowEnv ? fast : coef(0.5f + slowEnv * 0.2f));
        }
        last = env;
        const float g = on ? dbToGain(-env) * makeup : 1.0f;
        for (int c = 0; c < (int) block.getNumChannels(); ++c) block.setSample(c, i, block.getSample(c, i) * g);
    }
    grDb = last;
}

void VocalSuiteProcessor::reverbStage(juce::dsp::AudioBlock<float>& block)
{
    const int channels = (int) block.getNumChannels(), n = (int) block.getNumSamples();
    const int mode = (int) v(P::revMode);
    const float size = v(P::revSize) * 0.01f, decay = v(P::revDecay) * 0.01f;
    const float g = v(P::diffusion) * 0.007f;
    const float pre = juce::jmax(1.0f, v(P::preDelay) * 0.001f * (float) fs);

    juce::Reverb::Parameters p;
    p.roomSize = juce::jlimit(0.0f, 0.98f, decay * 0.75f + size * 0.25f - (mode == 2 ? 0.2f : 0.0f));
    p.damping = juce::jlimit(0.0f, 1.0f, v(P::damping) * 0.01f * (mode == 1 ? 0.5f : 1.0f));
    p.width = mode == 2 ? 0.6f : 1.0f;
    p.wetLevel = 0.33f;
    p.dryLevel = 0.0f;
    reverb.setParameters(p);

    for (int s = 0; s < 2; ++s)
        for (int c = 0; c < channels; ++c) {
            auto& a = diffusers[(size_t) s][(size_t) c];
            a.n = juce::jmax(1, (int) ((float) a.b.size() * (0.3f + 0.7f * size)));
        }
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i) {
            preLine.pushSample(c, block.getSample(c, i));
            float x = preLine.popSample(c, pre);
            for (auto& stage : diffusers) x = stage[(size_t) c].process(x, g);
            wetBuffer.setSample(c, i, x);
        }

    juce::dsp::AudioBlock<float> wetAll(wetBuffer);
    auto wet = wetAll.getSubsetChannelBlock(0, (size_t) channels).getSubBlock(0, (size_t) n);
    juce::dsp::ProcessContextReplacing<float> ctx(wet);
    reverb.process(ctx);

    const float mix = v(P::revMix) * 0.01f;
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < n; ++i)
            block.setSample(c, i, block.getSample(c, i) * (1 - mix) + wet.getSample(c, i) * mix);
}

void VocalSuiteProcessor::delayStage(juce::dsp::AudioBlock<float>& block)
{
    float ms = v(P::dlyTime);
    if (v(P::sync) > 0.5f) // snap the Time knob to the nearest note division
    {
        double bpm = 120.0;
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition())
                if (auto t = pos->getBpm()) bpm = juce::jmax(40.0, *t);
        const float beat = (float) (60000.0 / bpm);
        float best = beat;
        for (float div : { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f })
            if (std::abs(beat * div - v(P::dlyTime)) < std::abs(best - v(P::dlyTime))) best = beat * div;
        ms = best;
    }
    echoTime.setTargetValue(ms * 0.001f * (float) fs);

    const int type = (int) v(P::satType);
    const float fb = v(P::feedback) * 0.01f, mix = v(P::dlyMix) * 0.01f;
    const float cutoff = type == 1 ? juce::jmin(v(P::dlyTone), 3000.0f) : v(P::dlyTone);
    const float lp = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * cutoff / (float) fs);
    float peak = 0;
    for (int i = 0; i < (int) block.getNumSamples(); ++i)
    {
        const float time = echoTime.getNextValue();
        for (int c = 0; c < (int) block.getNumChannels(); ++c)
        {
            const float x = block.getSample(c, i);
            const float tap = echoLine.popSample(c, time);
            auto& z = toneState[(size_t) c];
            z += lp * (tap - z);
            float back = x + z * fb;
            if (type == 0)      back = std::tanh(back * 1.2f) / 1.2f;
            else if (type == 1) back = back / (1.0f + 0.3f * std::abs(back));
            else                back = std::tanh(back * 1.6f + 0.15f) / 1.6f - std::tanh(0.15f) / 1.6f;
            echoLine.pushSample(c, back);
            block.setSample(c, i, x + z * mix);
            peak = juce::jmax(peak, std::abs(z));
        }
    }
    delayPeak = peak;
}

void VocalSuiteProcessor::applyPreset(int index)
{
    for (int i = 0; i < P::count; ++i)
        if (auto* p = apvts.getParameter(P::ids[i])) p->setValueNotifyingHost(p->getDefaultValue());
    const auto set = [this](P::Id id, float value) {
        auto* p = apvts.getParameter(P::ids[id]);
        p->setValueNotifyingHost(p->convertTo0to1(value));
    };
    if (index == 1) { set(P::retune, 120); set(P::revMix, 28); set(P::revDecay, 70); set(P::tone, -1); set(P::airGain, 2); }
    if (index == 2) { set(P::retune, 10); set(P::peakRed, 60); set(P::compGain, 6); set(P::revMix, 6); set(P::drive, 5); }
}

void VocalSuiteProcessor::getStateInformation(juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, data);
}

void VocalSuiteProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName("STATE")) apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* VocalSuiteProcessor::createEditor() { return new VocalSuiteEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalSuiteProcessor(); }
