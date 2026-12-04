#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "TransientDSP.h"

class TransientShaperProcessor : public juce::AudioProcessor
{
public:
    // Le tre pagine sono tre modalita' indipendenti: ne lavora una sola alla volta,
    // gli altri parametri restano memorizzati (utile per il confronto A/B).
    enum Mode { modeGlobal = 0, modeBands = 1, modeDraw = 2 };

    TransientShaperProcessor();
    ~TransientShaperProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Jimmy Transient"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Id dei parametri che ogni modalita' ha per conto suo: tempi, soglia, uscita
    // (name = attackTime / releaseTime / threshold / output)
    static juce::String modeParamId (int mode, const juce::String& name)
    {
        if (mode == modeGlobal)
            return name;
        return (mode == modeBands ? "bands_" : "draw_") + name;
    }

    //==========================================================================
    // Dati per i display
    static constexpr int numBands = 3;
    std::array<std::atomic<float>, numBands> bandGainDb {};   // modalita' Bands
    std::atomic<float> globalGainDb { 0.0f };                 // modalita' Global

    // Dati pre/post: scritti dal thread audio, letti dalla GUI
    struct ScopeData
    {
        static constexpr int sampleRing = 1 << 14;   // campioni grezzi (per lo spettro)
        static constexpr int peakRing   = 1 << 11;   // colonne di picco (per la forma d'onda)
        static constexpr int chunk      = 256;       // campioni per colonna

        std::array<float, sampleRing> pre {}, post {};
        std::array<float, peakRing> prePeak {}, postPeak {};
        std::atomic<int> sampleWrite { 0 };
        std::atomic<int> peakWrite { 0 };
        float accPre = 0.0f, accPost = 0.0f;
        int accCount = 0;

        void push (float a, float b) noexcept
        {
            const int w = sampleWrite.load (std::memory_order_relaxed);
            pre[(size_t) w]  = a;
            post[(size_t) w] = b;
            sampleWrite.store ((w + 1) & (sampleRing - 1), std::memory_order_release);

            accPre  = std::max (accPre,  std::abs (a));
            accPost = std::max (accPost, std::abs (b));

            if (++accCount >= chunk)
            {
                const int pw = peakWrite.load (std::memory_order_relaxed);
                prePeak[(size_t) pw]  = accPre;
                postPeak[(size_t) pw] = accPost;
                peakWrite.store ((pw + 1) & (peakRing - 1), std::memory_order_release);
                accPre = accPost = 0.0f;
                accCount = 0;
            }
        }
    };

    ScopeData scope;

    //==========================================================================
    // Modalita' Draw: due EQ (0 = attacco, 1 = release) con 5 campane ciascuno.
    // Il gain di una campana (-100..+100 %) e' la quantita' di attacco (o release)
    // aggiunta o tolta a quella frequenza.
    static constexpr int numEqNodes = 5;

    static juce::String eqId (int which, const juce::String& name) { return (which == 0 ? "a_" : "r_") + name; }

    // Risposta dell'EQ alla frequenza data: -1 .. +1
    float evalEq (int which, float freq) const;

private:
    struct BandParams
    {
        std::atomic<float>* atk = nullptr;
        std::atomic<float>* sus = nullptr;
        std::atomic<float>* atkSpeed = nullptr;
        std::atomic<float>* relSpeed = nullptr;
    };

    struct ModeParams
    {
        std::atomic<float>* attackTime  = nullptr;
        std::atomic<float>* releaseTime = nullptr;
        std::atomic<float>* threshold   = nullptr;
        std::atomic<float>* output      = nullptr;
    };

    struct EqRefs
    {
        std::array<std::atomic<float>*, numEqNodes> freq {}, gain {}, q {};
    };

    void resetDsp();
    void processGlobal (juce::AudioBuffer<float>&, int numCh, int numSamples, float atkMs, float relMs, float thr);
    void processBands  (juce::AudioBuffer<float>&, int numCh, int numSamples, float atkMs, float relMs, float thr);
    void processDraw   (juce::AudioBuffer<float>&, int numCh, int numSamples, float atkMs, float relMs, float thr);

    double sr = 44100.0;
    int lastMode = -1;

    // Motori audio (vedi TransientDSP.h)
    tdsp::GlobalEngine globalEng;
    tdsp::BandsEngine  bandsEng;
    tdsp::DrawEngine   drawEng;

    std::array<BandParams, numBands> bp;
    std::array<EqRefs, 2> eq;

    juce::SmoothedValue<float> outGain;

    std::array<ModeParams, 3> pm;
    std::atomic<float>* pMode    = nullptr;
    std::atomic<float>* pAttack  = nullptr;
    std::atomic<float>* pSustain = nullptr;
    std::atomic<float>* pXover1  = nullptr;
    std::atomic<float>* pXover2  = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransientShaperProcessor)
};
