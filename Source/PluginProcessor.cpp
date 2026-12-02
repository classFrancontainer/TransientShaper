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

    // --- Globali ---
    addF ("attack",      "Attack",         { -100.f, 100.f, 0.1f }, 0.f, "%");
    addF ("sustain",     "Sustain",        { -100.f, 100.f, 0.1f }, 0.f, "%");
    addF ("attackTime",  "Attack Time",    { 0.1f, 20.f, 0.01f, 0.4f }, 0.5f, "ms");
    addF ("releaseTime", "Release Time",   { 10.f, 1000.f, 0.1f, 0.4f }, 150.f, "ms");
    addF ("threshold",   "Threshold",      { -80.f, 0.f, 0.1f }, -60.f, "dB");
    addF ("output",      "Output",         { -24.f, 12.f, 0.1f }, 0.f, "dB");
    addF ("xover1",      "Xover Low/Mid",  { 50.f, 1000.f, 1.f, 0.35f }, 150.f, "Hz");
    addF ("xover2",      "Xover Mid/High", { 500.f, 12000.f, 1.f, 0.35f }, 2500.f, "Hz");

    // Modalita': 0 = Bands (3 bande), 1 = Draw (due EQ attacco / release)
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "mode", 1 }, "Mode", juce::StringArray { "Bands", "Draw" }, 0));

    // --- Pagina DRAW: per ognuno dei due EQ (a = attacco, r = release) ---
    const float bellFreqDef[5] = { 100.f, 300.f, 1000.f, 3000.f, 9000.f };
    const juce::StringArray slopes { "6 dB/oct", "12 dB/oct", "24 dB/oct" };

    for (int w = 0; w < 2; ++w)
    {
        const juce::String eqName = (w == 0 ? "Attack EQ " : "Release EQ ");

        for (int b = 0; b < 5; ++b)
        {
            const juce::String pre = TransientShaperProcessor::eqId (w, "b" + juce::String (b + 1) + "_");
            const juce::String nm  = eqName + "Band " + juce::String (b + 1) + " ";

            addF (pre + "freq", nm + "Freq", { 20.f, 20000.f, 1.f, 0.3f }, bellFreqDef[b], "Hz");
            addF (pre + "gain", nm + "Gain", { -100.f, 100.f, 0.1f }, 0.f, "%");
            addF (pre + "q",    nm + "Q",    { 0.3f, 8.f, 0.01f, 0.5f }, 1.f);
        }

        addF (TransientShaperProcessor::eqId (w, "hp_freq"), eqName + "High-pass Freq", { 20.f, 5000.f, 1.f, 0.3f }, 20.f, "Hz");
        p.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { TransientShaperProcessor::eqId (w, "hp_slope"), 1 }, eqName + "High-pass Slope", slopes, 1));

        addF (TransientShaperProcessor::eqId (w, "lp_freq"), eqName + "Low-pass Freq", { 500.f, 20000.f, 1.f, 0.3f }, 20000.f, "Hz");
        p.push_back (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { TransientShaperProcessor::eqId (w, "lp_slope"), 1 }, eqName + "Low-pass Slope", slopes, 1));
    }

    // --- Per banda: gain di attacco/sustain (offset sommato al globale)
    //     e moltiplicatori dei tempi di attacco/release del detector ---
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

    return { p.begin(), p.end() };
}

TransientShaperProcessor::TransientShaperProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pAttack      = apvts.getRawParameterValue ("attack");
    pSustain     = apvts.getRawParameterValue ("sustain");
    pAttackTime  = apvts.getRawParameterValue ("attackTime");
    pReleaseTime = apvts.getRawParameterValue ("releaseTime");
    pThreshold   = apvts.getRawParameterValue ("threshold");
    pOutput      = apvts.getRawParameterValue ("output");
    pXover1      = apvts.getRawParameterValue ("xover1");
    pXover2      = apvts.getRawParameterValue ("xover2");
    pMode        = apvts.getRawParameterValue ("mode");

    for (int w = 0; w < 2; ++w)
    {
        auto& e = eq[(size_t) w];
        for (int b = 0; b < 5; ++b)
        {
            const juce::String pre = eqId (w, "b" + juce::String (b + 1) + "_");
            e.bellFreq[(size_t) b] = apvts.getRawParameterValue (pre + "freq");
            e.bellGain[(size_t) b] = apvts.getRawParameterValue (pre + "gain");
            e.bellQ[(size_t) b]    = apvts.getRawParameterValue (pre + "q");
        }
        e.hpFreq  = apvts.getRawParameterValue (eqId (w, "hp_freq"));
        e.hpSlope = apvts.getRawParameterValue (eqId (w, "hp_slope"));
        e.lpFreq  = apvts.getRawParameterValue (eqId (w, "lp_freq"));
        e.lpSlope = apvts.getRawParameterValue (eqId (w, "lp_slope"));
    }

    for (int b = 0; b < numBands; ++b)
    {
        const juce::String pre = "b" + juce::String (b) + "_";
        bp[(size_t) b].atk      = apvts.getRawParameterValue (pre + "attack");
        bp[(size_t) b].sus      = apvts.getRawParameterValue (pre + "sustain");
        bp[(size_t) b].atkSpeed = apvts.getRawParameterValue (pre + "atkSpeed");
        bp[(size_t) b].relSpeed = apvts.getRawParameterValue (pre + "relSpeed");
    }
}

bool TransientShaperProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in  = l.getMainInputChannelSet();
    const auto out = l.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void TransientShaperProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock, 2 };
    xo1.prepare (spec);  xo1.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    xo2.prepare (spec);  xo2.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    ap2.prepare (spec);  ap2.setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    xo1.reset(); xo2.reset(); ap2.reset();

    // Banco di filtri della pagina DRAW: passa-basso a 24 dB/ott. in parallelo
    for (int k = 0; k < numDrawBands - 1; ++k)
    {
        for (auto& f : drawLP[(size_t) k])
        {
            f.prepare (spec);
            f.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
            f.setResonance (0.70710678f);
            f.setCutoffFrequency (juce::jmin (drawCrossover (k), (float) (sr * 0.45)));
            f.reset();
        }
    }
    for (auto& d : drawDet)
        d.reset();
    wasDrawMode = false;

    for (auto& b : bands)
        b.reset();

    outGain.reset (sr, 0.02);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
}

void TransientShaperProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh      = juce::jmin (2, buffer.getNumChannels());
    const int numSamples = buffer.getNumSamples();

    // --- Parametri (una volta per blocco) ---
    const float f1 = pXover1->load();
    const float f2 = juce::jmax (pXover2->load(), f1 * 1.5f);   // garantisce f2 > f1
    xo1.setCutoffFrequency (f1);
    xo2.setCutoffFrequency (f2);
    ap2.setCutoffFrequency (f2);

    const float gAtk = pAttack->load()  * 0.01f;
    const float gSus = pSustain->load() * 0.01f;
    const float thr  = pThreshold->load();
    const float atkMs = pAttackTime->load();
    const float relMs = pReleaseTime->load();

    std::array<float, numBands> effAtk {}, effSus {};
    for (size_t b = 0; b < (size_t) numBands; ++b)
    {
        effAtk[b] = juce::jlimit (-1.0f, 1.0f, gAtk + bp[b].atk->load() * 0.01f);
        effSus[b] = juce::jlimit (-1.0f, 1.0f, gSus + bp[b].sus->load() * 0.01f);
        bands[b].setTimes (atkMs * bp[b].atkSpeed->load(),
                           relMs * bp[b].relSpeed->load(), sr);
    }

    outGain.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));

    // Cambio di modalita': riparte da stati puliti per evitare click
    const bool drawMode = pMode->load() > 0.5f;
    if (drawMode != wasDrawMode)
    {
        wasDrawMode = drawMode;
        for (auto& b : bands)   b.reset();
        for (auto& d : drawDet) d.reset();
        for (auto& f : drawLP)  for (auto& s : f) s.reset();
        xo1.reset(); xo2.reset(); ap2.reset();
    }

    if (drawMode)
    {
        processDraw (buffer, numCh, numSamples, thr, atkMs, relMs);
        for (auto& g : bandGainDb)
            g.store (0.0f, std::memory_order_relaxed);
        return;
    }

    // --- DSP ---
    for (int i = 0; i < numSamples; ++i)
    {
        std::array<std::array<float, 2>, numBands> s {};
        std::array<float, numBands> peak {};
        float preMono = 0.0f, postMono = 0.0f;

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float x = buffer.getReadPointer (ch)[i];
            preMono += x;

            float lo, hi1, mid, hi;
            xo1.processSample (ch, x, lo, hi1);
            xo2.processSample (ch, hi1, mid, hi);
            lo = ap2.processSample (ch, lo);   // compensazione di fase della banda bassa

            s[0][(size_t) ch] = lo;
            s[1][(size_t) ch] = mid;
            s[2][(size_t) ch] = hi;

            peak[0] = juce::jmax (peak[0], std::abs (lo));
            peak[1] = juce::jmax (peak[1], std::abs (mid));
            peak[2] = juce::jmax (peak[2], std::abs (hi));
        }

        std::array<float, numBands> g {};
        for (size_t b = 0; b < (size_t) numBands; ++b)
            g[b] = bands[b].process (peak[b], effAtk[b], effSus[b], thr);

        const float og = outGain.getNextValue();

        for (int ch = 0; ch < numCh; ++ch)
        {
            float sum = 0.0f;
            for (size_t b = 0; b < (size_t) numBands; ++b)
                sum += s[b][(size_t) ch] * g[b];

            const float out = sum * og;
            buffer.getWritePointer (ch)[i] = out;
            postMono += out;
        }

        const float inv = 1.0f / (float) juce::jmax (1, numCh);
        scope.push (preMono * inv, postMono * inv);
    }

    for (size_t b = 0; b < (size_t) numBands; ++b)
        bandGainDb[b].store (bands[b].gainDb, std::memory_order_relaxed);
}

float TransientShaperProcessor::evalEq (int which, float freq) const
{
    const auto& e = eq[(size_t) which];
    const float f = juce::jlimit (10.0f, 30000.0f, freq);

    // Campane: gaussiane in scala logaritmica. Le campane si sommano come in un EQ parametrico.
    float sum = 0.0f;
    for (size_t b = 0; b < 5; ++b)
    {
        const float g = e.bellGain[b]->load (std::memory_order_relaxed);
        if (g == 0.0f)
            continue;

        const float f0 = juce::jmax (10.0f, e.bellFreq[b]->load (std::memory_order_relaxed));
        const float q  = juce::jmax (0.1f, e.bellQ[b]->load (std::memory_order_relaxed));

        const float bwOct = (2.0f / std::log (2.0f)) * std::asinh (0.5f / q);   // larghezza a meta' altezza, in ottave
        const float sigma = juce::jmax (0.05f, bwOct * 0.4247f);
        const float x = std::log2 (f / f0);
        sum += g * std::exp (-(x * x) / (2.0f * sigma * sigma));
    }
    sum = juce::jlimit (-100.0f, 100.0f, sum);

    // Passa-alto / passa-basso: l'effetto agisce solo tra i due tagli
    auto order = [] (float slopeIndex) { return slopeIndex < 0.5f ? 1.0f : (slopeIndex < 1.5f ? 2.0f : 4.0f); };

    const float hpF = juce::jmax (1.0f, e.hpFreq->load (std::memory_order_relaxed));
    const float lpF = juce::jmax (1.0f, e.lpFreq->load (std::memory_order_relaxed));
    const float hpN = order (e.hpSlope->load (std::memory_order_relaxed));
    const float lpN = order (e.lpSlope->load (std::memory_order_relaxed));

    const float hp = 1.0f / std::sqrt (1.0f + std::pow (hpF / f, 2.0f * hpN));
    const float lp = 1.0f / std::sqrt (1.0f + std::pow (f / lpF, 2.0f * lpN));

    return sum * 0.01f * hp * lp;
}

void TransientShaperProcessor::processDraw (juce::AudioBuffer<float>& buffer, int numCh, int numSamples,
                                            float thr, float atkMs, float relMs)
{
    std::array<float, numDrawBands> effAtk {}, effSus {};
    std::array<bool, numDrawBands> active {};

    for (size_t k = 0; k < (size_t) numDrawBands; ++k)
    {
        const float fc = drawBandCentre ((int) k);
        effAtk[k] = evalEq (0, fc);   // EQ dell'attacco
        effSus[k] = evalEq (1, fc);   // EQ della release
        active[k] = std::abs (effAtk[k]) > 0.002f || std::abs (effSus[k]) > 0.002f;

        // detector piu' lenti sulle basse, piu' rapidi sulle alte
        const float speed = juce::jlimit (0.4f, 5.0f, std::sqrt (1000.0f / fc));
        drawDet[k].setTimes (atkMs * speed, relMs * speed, sr);
        if (! active[k])
            drawDet[k].reset();
    }

    float band[numDrawBands][2] = {};
    float g[numDrawBands];

    for (int i = 0; i < numSamples; ++i)
    {
        float preMono = 0.0f, postMono = 0.0f;

        // Scomposizione: banda k = LP(k) - LP(k-1). La somma ricostruisce esattamente l'ingresso.
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float x = buffer.getReadPointer (ch)[i];
            preMono += x;

            float prev = 0.0f;
            for (int k = 0; k < numDrawBands - 1; ++k)
            {
                float y = drawLP[(size_t) k][0].processSample (ch, x);
                y = drawLP[(size_t) k][1].processSample (ch, y);
                band[k][ch] = y - prev;
                prev = y;
            }
            band[numDrawBands - 1][ch] = x - prev;
        }

        // Un detector per ogni banda attiva (le altre passano invariate)
        for (int k = 0; k < numDrawBands; ++k)
        {
            g[k] = 1.0f;
            if (active[(size_t) k])
            {
                float peak = std::abs (band[k][0]);
                if (numCh > 1)
                    peak = juce::jmax (peak, std::abs (band[k][1]));
                g[k] = drawDet[(size_t) k].process (peak, effAtk[(size_t) k], effSus[(size_t) k], thr);
            }
        }

        const float og = outGain.getNextValue();

        for (int ch = 0; ch < numCh; ++ch)
        {
            float sum = 0.0f;
            for (int k = 0; k < numDrawBands; ++k)
                sum += band[k][ch] * g[k];

            const float out = sum * og;
            buffer.getWritePointer (ch)[i] = out;
            postMono += out;
        }

        const float inv = 1.0f / (float) juce::jmax (1, numCh);
        scope.push (preMono * inv, postMono * inv);
    }
}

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
