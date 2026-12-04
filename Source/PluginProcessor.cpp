#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout TransientShaperProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    auto addF = [&p] (const juce::String& id, const juce::String& name,
                      juce::NormalisableRange<float> range, float def,
                      const juce::String& unit = {})
    {
        p.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes().withLabel (unit)));
    };

    // Modalita' attiva = pagina visibile
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 }, "Mode", juce::StringArray { "Global", "Bands", "Draw" }, 0));

    // --- Global ---
    addF ("attack",  "Global Attack",  { -100.f, 100.f, 0.1f }, 0.f, "%");
    addF ("sustain", "Global Sustain", { -100.f, 100.f, 0.1f }, 0.f, "%");

    // --- Tempi, soglia e uscita: ogni modalita' ha i suoi ---
    const char* modeName[] = { "Global", "Bands", "Draw" };
    for (int m = 0; m < 3; ++m)
    {
        const juce::String nm = juce::String (modeName[m]) + " ";
        addF (modeParamId (m, "attackTime"),  nm + "Attack Time",  { 0.5f, 40.f, 0.01f, 0.4f }, 5.f,    "ms");
        addF (modeParamId (m, "releaseTime"), nm + "Release Time", { 20.f, 1000.f, 0.1f, 0.4f }, 150.f, "ms");
        addF (modeParamId (m, "threshold"),   nm + "Threshold",    { -80.f, 0.f, 0.1f }, -60.f, "dB");
        addF (modeParamId (m, "output"),      nm + "Output",       { -24.f, 12.f, 0.1f }, 0.f, "dB");
    }

    // --- Bands ---
    addF ("xover1", "Xover Low/Mid",  { 50.f, 1000.f, 1.f, 0.35f }, 150.f,  "Hz");
    addF ("xover2", "Xover Mid/High", { 500.f, 12000.f, 1.f, 0.35f }, 2500.f, "Hz");

    const char* bandName[] = { "Low", "Mid", "High" };
    const float atkSpeedDef[] = { 3.0f, 1.0f, 0.5f };   // le basse hanno bisogno di detector piu' lenti
    const float relSpeedDef[] = { 2.0f, 1.0f, 0.5f };

    for (int b = 0; b < numBands; ++b)
    {
        const juce::String pre = "b" + juce::String (b) + "_";
        const juce::String nm  = bandName[b];

        addF (pre + "attack",   nm + " Attack",    { -100.f, 100.f, 0.1f }, 0.f, "%");
        addF (pre + "sustain",  nm + " Sustain",   { -100.f, 100.f, 0.1f }, 0.f, "%");
        addF (pre + "atkSpeed", nm + " Atk Speed", { 0.25f, 8.f, 0.01f, 0.5f }, atkSpeedDef[b], "x");
        addF (pre + "relSpeed", nm + " Rel Speed", { 0.25f, 8.f, 0.01f, 0.5f }, relSpeedDef[b], "x");
    }

    // --- Draw: per ognuno dei due EQ (a = attacco, r = release) ---
    const float bellFreqDef[numEqNodes] = { 100.f, 300.f, 1000.f, 3000.f, 9000.f };

    for (int w = 0; w < 2; ++w)
    {
        const juce::String eqName = (w == 0 ? "Attack EQ " : "Release EQ ");

        for (int b = 0; b < numEqNodes; ++b)
        {
            const juce::String pre = eqId (w, "b" + juce::String (b + 1) + "_");
            const juce::String nm  = eqName + "Band " + juce::String (b + 1) + " ";

            addF (pre + "freq", nm + "Freq", { 20.f, 20000.f, 1.f, 0.3f }, bellFreqDef[b], "Hz");
            addF (pre + "gain", nm + "Gain", { -100.f, 100.f, 0.1f }, 0.f, "%");
            addF (pre + "q",    nm + "Q",    { 0.3f, 8.f, 0.01f, 0.5f }, 1.f);
        }
    }

    return { p.begin(), p.end() };
}

TransientShaperProcessor::TransientShaperProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pMode    = apvts.getRawParameterValue ("mode");
    pAttack  = apvts.getRawParameterValue ("attack");
    pSustain = apvts.getRawParameterValue ("sustain");
    pXover1  = apvts.getRawParameterValue ("xover1");
    pXover2  = apvts.getRawParameterValue ("xover2");

    for (int m = 0; m < 3; ++m)
    {
        auto& mp = pm[(size_t) m];
        mp.attackTime  = apvts.getRawParameterValue (modeParamId (m, "attackTime"));
        mp.releaseTime = apvts.getRawParameterValue (modeParamId (m, "releaseTime"));
        mp.threshold   = apvts.getRawParameterValue (modeParamId (m, "threshold"));
        mp.output      = apvts.getRawParameterValue (modeParamId (m, "output"));
    }

    for (int b = 0; b < numBands; ++b)
    {
        const juce::String pre = "b" + juce::String (b) + "_";
        bp[(size_t) b].atk      = apvts.getRawParameterValue (pre + "attack");
        bp[(size_t) b].sus      = apvts.getRawParameterValue (pre + "sustain");
        bp[(size_t) b].atkSpeed = apvts.getRawParameterValue (pre + "atkSpeed");
        bp[(size_t) b].relSpeed = apvts.getRawParameterValue (pre + "relSpeed");
    }

    for (int w = 0; w < 2; ++w)
    {
        auto& e = eq[(size_t) w];
        for (int b = 0; b < numEqNodes; ++b)
        {
            const juce::String pre = eqId (w, "b" + juce::String (b + 1) + "_");
            e.freq[(size_t) b] = apvts.getRawParameterValue (pre + "freq");
            e.gain[(size_t) b] = apvts.getRawParameterValue (pre + "gain");
            e.q[(size_t) b]    = apvts.getRawParameterValue (pre + "q");
        }
    }
}

bool TransientShaperProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in  = l.getMainInputChannelSet();
    const auto out = l.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void TransientShaperProcessor::resetDsp()
{
    globalEng.reset();
    bandsEng.reset();
    drawEng.reset();
}

void TransientShaperProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;

    globalEng.prepare (sr);
    bandsEng.prepare (sr);
    drawEng.prepare (sr);
    resetDsp();
    lastMode = -1;

    // Look-ahead fisso (uguale in tutte le modalita'): il DAW lo compensa da solo
    setLatencySamples (tdsp::lookaheadSamples (sr));

    const int mode = juce::jlimit (0, 2, (int) std::round (pMode->load()));
    outGain.reset (sr, 0.02);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pm[(size_t) mode].output->load()));
}

void TransientShaperProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh      = juce::jmin (2, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();
    const int mode       = juce::jlimit (0, 2, (int) std::round (pMode->load()));

    // Cambio di pagina: la nuova modalita' parte da stati puliti (niente click)
    if (mode != lastMode)
    {
        resetDsp();
        lastMode = mode;
    }

    const auto& mp = pm[(size_t) mode];
    const float atkMs = mp.attackTime->load();
    const float relMs = mp.releaseTime->load();
    const float thr   = mp.threshold->load();
    outGain.setTargetValue (juce::Decibels::decibelsToGain (mp.output->load()));

    switch (mode)
    {
        case modeGlobal: processGlobal (buffer, numCh, numSamples, atkMs, relMs, thr); break;
        case modeBands:  processBands  (buffer, numCh, numSamples, atkMs, relMs, thr); break;
        default:         processDraw   (buffer, numCh, numSamples, atkMs, relMs, thr); break;
    }
}

//==============================================================================
// Ciclo comune: legge un campione per canale, lo passa al motore, applica l'uscita e alimenta i display
template <class Engine>
static void runEngine (Engine& engine, juce::AudioBuffer<float>& buffer, int numCh, int numSamples,
                       juce::SmoothedValue<float>& outGain, TransientShaperProcessor::ScopeData& scope)
{
    float in[tdsp::maxChannels] = {}, out[tdsp::maxChannels] = {};
    const float inv = 1.0f / (float) juce::jmax (1, numCh);

    for (int i = 0; i < numSamples; ++i)
    {
        float preMono = 0.0f, postMono = 0.0f;

        for (int ch = 0; ch < numCh; ++ch)
        {
            in[ch] = buffer.getReadPointer (ch)[i];
            preMono += in[ch];
        }

        engine.processSample (in, out, numCh);

        const float og = outGain.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float y = out[ch] * og;
            buffer.getWritePointer (ch)[i] = y;
            postMono += y;
        }

        scope.push (preMono * inv, postMono * inv);
    }
}

// Global: un solo shaper su tutto il segnale
void TransientShaperProcessor::processGlobal (juce::AudioBuffer<float>& buffer, int numCh, int numSamples,
                                              float atkMs, float relMs, float thr)
{
    globalEng.setParams (pAttack->load() * 0.01f, pSustain->load() * 0.01f, atkMs, relMs, thr);
    runEngine (globalEng, buffer, numCh, numSamples, outGain, scope);
    globalGainDb.store (globalEng.gainDb, std::memory_order_relaxed);
}

// Bands: 3 bande con crossover
void TransientShaperProcessor::processBands (juce::AudioBuffer<float>& buffer, int numCh, int numSamples,
                                             float atkMs, float relMs, float thr)
{
    bandsEng.setCrossovers (pXover1->load(), pXover2->load());
    bandsEng.setThreshold (thr);

    for (int b = 0; b < numBands; ++b)
    {
        const auto& p = bp[(size_t) b];
        bandsEng.setBand (b, p.atk->load() * 0.01f, p.sus->load() * 0.01f,
                          atkMs * p.atkSpeed->load(), relMs * p.relSpeed->load());
    }

    runEngine (bandsEng, buffer, numCh, numSamples, outGain, scope);

    for (size_t b = 0; b < (size_t) numBands; ++b)
        bandGainDb[b].store (bandsEng.gainDb[b], std::memory_order_relaxed);
}

// Draw: i due EQ decidono quanto attacco / release aggiungere a ogni frequenza
float TransientShaperProcessor::evalEq (int which, float freq) const
{
    const auto& e = eq[(size_t) which];
    const float f = juce::jlimit (10.0f, 30000.0f, freq);

    // Ogni campana e' un filtro passa-banda: ampiezza 1 al centro, 0,71 a f0/Q di larghezza.
    // I contributi si sommano come in un EQ parametrico.
    float sum = 0.0f;
    for (size_t b = 0; b < (size_t) numEqNodes; ++b)
    {
        const float a = e.gain[b]->load (std::memory_order_relaxed) * 0.01f;
        if (a == 0.0f)
            continue;

        const float f0 = juce::jmax (10.0f, e.freq[b]->load (std::memory_order_relaxed));
        const float q  = juce::jmax (0.1f, e.q[b]->load (std::memory_order_relaxed));
        const float r  = f / f0 - f0 / f;
        sum += a / std::sqrt (1.0f + q * q * r * r);
    }

    return juce::jlimit (-1.0f, 1.0f, sum);
}

void TransientShaperProcessor::processDraw (juce::AudioBuffer<float>& buffer, int numCh, int numSamples,
                                            float atkMs, float relMs, float thr)
{
    drawEng.setTimes (atkMs, relMs);
    drawEng.setThreshold (thr);

    for (int w = 0; w < 2; ++w)
        for (int n = 0; n < numEqNodes; ++n)
        {
            const auto& e = eq[(size_t) w];
            drawEng.setNode (w, n, e.freq[(size_t) n]->load(), e.q[(size_t) n]->load(),
                             e.gain[(size_t) n]->load() * 0.01f);
        }

    runEngine (drawEng, buffer, numCh, numSamples, outGain, scope);
}

//==============================================================================
juce::AudioProcessorEditor* TransientShaperProcessor::createEditor()
{
    return new TransientShaperEditor (*this);
}

void TransientShaperProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void TransientShaperProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TransientShaperProcessor();
}
