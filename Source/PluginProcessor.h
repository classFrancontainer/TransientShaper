#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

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
    static constexpr int numEqNodes   = 5;
    static constexpr int numDrawBands = 48;   // banco di filtri interno (~1/5 di ottava)

    static float drawCrossover (int i) { return 40.0f * std::pow (1.13911f, (float) i); }   // i = 0..46: 40 Hz .. 16 kHz

    static float drawBandCentre (int k)
    {
        if (k <= 0)                return 28.0f;
        if (k >= numDrawBands - 1) return 18000.0f;
        return std::sqrt (drawCrossover (k - 1) * drawCrossover (k));
    }

    static juce::String eqId (int which, const juce::String& name) { return (which == 0 ? "a_" : "r_") + name; }

    // Risposta dell'EQ alla frequenza data: -1 .. +1
    float evalEq (int which, float freq) const;

private:
    // Detector differenziale + gain computer
    struct BandDetector
    {
        float fast = 0.f, slow = 0.f, gainDb = 0.f;
        float fA = 0.f, fR = 0.f, sA = 0.f, sR = 0.f, gS = 0.f;

        void reset() { fast = slow = gainDb = 0.f; }

        void setTimes (float attMs, float relMs, double sampleRateHz)
        {
            auto c = [sampleRateHz] (float ms)
            {
                ms = juce::jmax (0.01f, ms);
                return std::exp (-1.0f / (0.001f * ms * (float) sampleRateHz));
            };
            fA = c (attMs);            // envelope veloce: attacco
            sA = c (attMs * 50.0f);    // envelope lento: attacco
            fR = c (relMs * 0.133f);   // envelope veloce: release
            sR = c (relMs);            // envelope lento: release
            gS = c (juce::jlimit (0.2f, 2.0f, attMs * 2.0f)); // smoothing del gain
        }

        // ritorna il gain lineare da applicare
        float process (float peak, float atk, float sus, float thrDb)
        {
            constexpr float maxDiffDb = 12.0f, maxGainDb = 18.0f, depth = 1.5f;

            fast = (peak > fast) ? fA * fast + (1.0f - fA) * peak : fR * fast + (1.0f - fR) * peak;
            slow = (peak > slow) ? sA * slow + (1.0f - sA) * peak : sR * slow + (1.0f - sR) * peak;

            const float fDb = juce::Decibels::gainToDecibels (fast, -100.0f);
            const float sDb = juce::Decibels::gainToDecibels (slow, -100.0f);
            const float diff = fDb - sDb;

            const float level = juce::jmax (fDb, sDb);
            const float w = juce::jlimit (0.0f, 1.0f, (level - (thrDb - 6.0f)) / 6.0f);

            const float aDb = atk * depth * juce::jlimit (0.0f, maxDiffDb,  diff);
            const float sDbG = sus * depth * juce::jlimit (0.0f, maxDiffDb, -diff);
            const float target = juce::jlimit (-maxGainDb, maxGainDb, (aDb + sDbG) * w);

            gainDb = gS * gainDb + (1.0f - gS) * target;
            return juce::Decibels::decibelsToGain (gainDb);
        }
    };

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

    // Global
    BandDetector globalDet;

    // Bands
    std::array<BandDetector, numBands> bands;
    std::array<BandParams, numBands> bp;
    juce::dsp::LinkwitzRileyFilter<float> xo1, xo2, ap2;

    // Draw
    std::array<BandDetector, numDrawBands> drawDet;
    std::array<std::array<juce::dsp::StateVariableTPTFilter<float>, 2>, numDrawBands - 1> drawLP;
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
