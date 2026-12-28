#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

// X(id, name, min, max, default)
#define VSP_FLOATS(X) \
 X(micGain,"Mic Gain",0,40,0) X(outTrim,"Output Trim",-24,12,0) X(tone,"Tone",-6,6,0) X(drive,"Drive",0,10,2) \
 X(retune,"Retune Speed ms",0,400,40) X(humanize,"Humanize",0,100,20) X(detune,"Detune ct",-100,100,0) \
 X(formant,"Formant",-12,12,0) X(vibrato,"Natural Vibrato",0,200,100) X(amount,"Correction Amount",0,100,100) \
 X(eqFreq,"EQ Freq",100,12000,2500) X(eqGain,"EQ Gain",-18,18,0) X(eqQ,"EQ Q",0.2f,8,1) \
 X(hpf,"HPF",20,400,80) X(lowCut,"Low Shelf Cut",0,12,0) X(airBoost,"Air Boost",0,12,0) \
 X(compGain,"Comp Gain",0,30,0) X(peakRed,"Peak Reduction",0,100,35) \
 X(revDecay,"Reverb Decay",0,100,50) X(revSize,"Reverb Size",0,100,50) X(preDelay,"Pre-Delay ms",0,200,20) \
 X(damping,"Damping",0,100,50) X(diffusion,"Diffusion",0,100,60) X(revMix,"Reverb Mix",0,100,15) \
 X(dlyTime,"Delay Time ms",20,1500,350) X(feedback,"Feedback",0,95,25) X(dlyTone,"Delay Tone",500,12000,4000) X(dlyMix,"Delay Mix",0,100,12) \
 X(airGain,"Air Gain",0,10,3) X(airWidth,"Air Width",0,10,5) X(airTrim,"Air Output Trim",-12,12,0) \
 X(mix,"Global Mix",0,100,100)
// X(id, name, default)
#define VSP_BOOLS(X) \
 X(phase,"Phase Invert",false) X(phantom,"+48V",false) X(preLowCut,"Preamp Low Cut",false) X(eqIn,"Preamp EQ In",true) \
 X(tuneOn,"Auto-Tune On",true) X(limit,"Limit Mode",false) X(dynOn,"Comp Power",true) X(sync,"Delay Sync",false) \
 X(bypass,"Bypass",false) X(oversample,"Oversampling 2x",false)
// X(id, name, choices, default)
#define VSP_CHOICES(X) \
 X(key,"Key","C,C#,D,D#,E,F,F#,G,G#,A,A#,B",0) X(scale,"Scale","Major,Natural Minor,Chromatic",0) \
 X(meter,"Meter","GR,+4,+10",0) X(revMode,"Reverb Mode","1980s Hall,Plate,Room",0) \
 X(satType,"Saturation","Studio Tape,BBD,Tube",0) X(airFreq,"Air Band","Sub,2.5 kHz,5 kHz,10 kHz,20 kHz,40 kHz",3)

namespace P {
#define ID3(i,...) i,
    enum Id { VSP_FLOATS(ID3) VSP_BOOLS(ID3) VSP_CHOICES(ID3) count };
#define ID4(i,...) #i,
    inline const char* const ids[] = { VSP_FLOATS(ID4) VSP_BOOLS(ID4) VSP_CHOICES(ID4) };
#undef ID3
#undef ID4
}

struct Allpass {
    std::vector<float> b; int i = 0, n = 1;
    void prepare(int max) { b.assign((size_t) max, 0.0f); i = 0; n = max; }
    float process(float x, float g) {
        if (i >= n) i = 0;
        const float d = b[(size_t) i], y = d - g * x;
        b[(size_t) i++] = x + g * y;
        return y;
    }
};

class VocalSuiteProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    VocalSuiteProcessor();
    ~VocalSuiteProcessor() override { cancelPendingUpdate(); }
    void prepareToPlay(double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "VocalSuite Pro"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void applyPreset(int);
    juce::AudioProcessorValueTreeState apvts;

    // Data for the GUI
    std::atomic<float> grDb { 0 }, outDb { -60 }, delayPeak { 0 }, inNote { 0 }, outNote { 0 };
    std::atomic<double> sampleRate { 44100.0 };
    juce::AbstractFifo fifo { 8192 };
    std::array<float, 8192> fifoData {};

private:
    using Filter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;
    float v(P::Id i) const { return raw[(size_t) i]->load(); }
    void handleAsyncUpdate() override { setLatencySamples(latency.load()); }
    void updateFilters();
    void processChunk(juce::dsp::AudioBlock<float>&);
    void preamp(juce::dsp::AudioBlock<float>&);
    void pitch(juce::dsp::AudioBlock<float>&);
    void detectPitch();
    void compressor(juce::dsp::AudioBlock<float>&);
    void reverbStage(juce::dsp::AudioBlock<float>&);
    void delayStage(juce::dsp::AudioBlock<float>&);

    std::array<std::atomic<float>*, P::count> raw {};
    double fs = 44100.0;
    int maxBlock = 512;
    std::atomic<int> latency { 0 };

    juce::dsp::DryWetMixer<float> dryWet { 16384 };
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    bool osWasOn = false;
    juce::dsp::Gain<float> micGain, outTrim, airTrim;
    Filter preHp, preTone, formantF, hpfF, lowF, bellF, boostF, airF;

    // Pitch
    static constexpr int ringSize = 16384, anaWindow = 1024, hop = 512;
    std::array<std::vector<float>, 2> ring;
    std::vector<float> ana, frame, diff;
    int ringPos = 0, anaPos = 0, anaCount = 0, decim = 1, decimCount = 0, pitchLatency = 0;
    float detectedHz = 0, shift = 0, targetShift = 0, slowNote = 0, held = 0;
    float grainPhase = 0, grain = 1000, grainTarget = 1000;

    float env = 0, slowEnv = 0;
    juce::dsp::Reverb reverb;
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> preLine, echoLine;
    std::array<std::array<Allpass, 2>, 2> diffusers;
    juce::AudioBuffer<float> wetBuffer;
    juce::SmoothedValue<float> echoTime;
    std::array<float, 2> toneState {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VocalSuiteProcessor)
};
