#pragma once

// Motore audio del transient shaper. Nessuna dipendenza da JUCE: si puo' provare da solo.
//
// Principi (SPL Differential Envelope, Sonnox Envolution, letteratura sui processori di dinamica):
//  * rilevazione indipendente dal livello: differenza in dB tra due inseguitori di inviluppo,
//    una per l'attacco e una (separata) per il sustain;
//  * look-ahead: l'audio e' ritardato di un tempo fisso, il rilevatore vede il segnale in anticipo,
//    cosi' il guadagno e' gia' al suo posto quando il transiente arriva (niente "pacca" che sfugge);
//  * elaborazione ADDITIVA: uscita = ingresso + (guadagno - 1) x componente di banda.
//    A guadagno 1 (comandi a zero) l'uscita e' identica all'ingresso, bit per bit, senza
//    rotazioni di fase da crossover; il segnale non viene mai "diviso e ricomposto".

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace tdsp
{
    constexpr int   maxChannels    = 2;
    constexpr float attackRangeDb  = 15.0f;   // come lo SPL Transient Designer
    constexpr float sustainRangeDb = 24.0f;
    constexpr float lookaheadMs    = 1.0f;
    constexpr float levelFloor     = 1.0e-5f; // -100 dB

    inline int lookaheadSamples (double sampleRate)
    {
        return (int) std::lround (sampleRate * 0.001 * (double) lookaheadMs);
    }

    inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

    // coefficiente del filtro a un polo: y += (x - y) * coef
    inline float onePoleCoef (double sampleRate, float ms)
    {
        ms = std::max (ms, 0.005f);
        return 1.0f - std::exp (-1.0f / (0.001f * ms * (float) sampleRate));
    }

    //==========================================================================
    // Linea di ritardo (nessuna allocazione durante l'elaborazione)
    class Delay
    {
    public:
        void prepare (int delaySamples)
        {
            len = std::max (0, delaySamples);
            int size = 1;
            while (size < len + 2)
                size <<= 1;
            buf.assign ((size_t) size, 0.0f);
            mask = size - 1;
            w = 0;
        }

        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }

        float push (float x)
        {
            buf[(size_t) w] = x;
            const float y = buf[(size_t) ((w - len) & mask)];
            w = (w + 1) & mask;
            return y;
        }

    private:
        std::vector<float> buf;
        int mask = 0, w = 0, len = 0;
    };

    //==========================================================================
    // Biquad in forma trasposta II, stati in doppia precisione
    class Biquad
    {
    public:
        void reset() { z1.fill (0.0); z2.fill (0.0); }

        // passa-banda a guadagno 0 dB al centro
        void setBandpass (double sr, double f, double q)
        {
            f = std::clamp (f, 10.0, sr * 0.45);
            q = std::max (q, 0.1);
            const double w0 = 6.283185307179586 * f / sr;
            const double alpha = std::sin (w0) / (2.0 * q);
            const double a0 = 1.0 + alpha;
            b0 = alpha / a0;  b1 = 0.0;  b2 = -alpha / a0;
            a1 = -2.0 * std::cos (w0) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setLowpass (double sr, double f, double q = 0.70710678118)
        {
            f = std::clamp (f, 10.0, sr * 0.45);
            const double w0 = 6.283185307179586 * f / sr;
            const double cw = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * q);
            const double a0 = 1.0 + alpha;
            b0 = (1.0 - cw) * 0.5 / a0;  b1 = (1.0 - cw) / a0;  b2 = b0;
            a1 = -2.0 * cw / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setHighpass (double sr, double f, double q = 0.70710678118)
        {
            f = std::clamp (f, 10.0, sr * 0.45);
            const double w0 = 6.283185307179586 * f / sr;
            const double cw = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * q);
            const double a0 = 1.0 + alpha;
            b0 = (1.0 + cw) * 0.5 / a0;  b1 = -(1.0 + cw) / a0;  b2 = b0;
            a1 = -2.0 * cw / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setAllpass (double sr, double f, double q = 0.70710678118)
        {
            f = std::clamp (f, 10.0, sr * 0.45);
            const double w0 = 6.283185307179586 * f / sr;
            const double cw = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * q);
            const double a0 = 1.0 + alpha;
            b0 = (1.0 - alpha) / a0;  b1 = -2.0 * cw / a0;  b2 = (1.0 + alpha) / a0;
            a1 = b1;
            a2 = b0;
        }

        float process (int ch, float x)
        {
            const double in = (double) x;
            const double y = b0 * in + z1[(size_t) ch];
            z1[(size_t) ch] = b1 * in - a1 * y + z2[(size_t) ch];
            z2[(size_t) ch] = b2 * in - a2 * y;
            return (float) y;
        }

    private:
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        std::array<double, maxChannels> z1 {}, z2 {};
    };

    //==========================================================================
    // Rilevatore: produce due segnali 0..1, "attivita' di attacco" e "attivita' di sustain".
    //
    //  Attacco : inseguitore veloce contro inseguitore con attacco piu' lento (stesso rilascio).
    //            La differenza in dB e' positiva solo mentre il livello SALE.
    //            Il tempo di attacco e' la durata della finestra considerata "attacco".
    //  Sustain : inseguitore veloce contro inseguitore che "tiene" il picco (rilascio lungo).
    //            La differenza in dB e' positiva solo mentre il livello SCENDE.
    //            Il tempo di rilascio e' per quanto tempo si ricorda il picco.
    //  I due circuiti sono indipendenti, come nel Transient Designer.
    class Detector
    {
    public:
        void prepare (double sr)
        {
            sampleRate = sr;
            cARise = onePoleCoef (sr, 0.12f);
            cAFall = onePoleCoef (sr, 1.0f);
            cSRise = onePoleCoef (sr, 2.0f);
            cSFall = onePoleCoef (sr, 1.5f);
            setTimes (5.0f, 150.0f);
            reset();
        }

        void reset()
        {
            fa = sa = hs = levelFloor;
            pw = levelFloor * levelFloor;
            aEnv = sEnv = 0.0f;
        }

        void setTimes (float attackMs, float releaseMs)
        {
            const float a = std::clamp (attackMs, 0.05f, 200.0f);
            const float r = std::clamp (releaseMs, 5.0f, 3000.0f);
            const float relA = std::clamp (8.0f * a, 20.0f, 120.0f);

            cFaAtt = onePoleCoef (sampleRate, 0.05f);
            cFaRel = onePoleCoef (sampleRate, relA);
            cSaAtt = onePoleCoef (sampleRate, a);
            cSaRel = cFaRel;

            // sustain: la potenza media (RMS) non "ondeggia" sui bassi come un inseguitore di picco
            cPw    = onePoleCoef (sampleRate, std::clamp (r * 0.05f, 4.0f, 15.0f));
            cHsRel = onePoleCoef (sampleRate, r);
        }

        // level: livello lineare del segnale di controllo
        void process (float level, float thresholdDb, bool wantAttack, bool wantSustain,
                      float& attackEnv, float& sustainEnv)
        {
            const float x = std::max (level, levelFloor);

            float lvMax = 0.0f;

            if (wantAttack)
            {
                fa += (x - fa) * (x > fa ? cFaAtt : cFaRel);
                sa += (x - sa) * (x > sa ? cSaAtt : cSaRel);
                const float dA = 6.0206f * std::log2 (fa / sa);
                const float aT = shape ((dA - thrA) / (satA - thrA));
                aEnv += (aT - aEnv) * (aT > aEnv ? cARise : cAFall);
                lvMax = std::max (lvMax, fa);
            }
            else aEnv = 0.0f;

            if (wantSustain)
            {
                pw += (x * x - pw) * cPw;
                const float rms = std::max (std::sqrt (pw), levelFloor);
                hs += (rms - hs) * (rms > hs ? 1.0f : cHsRel);      // picco tenuto: sale subito, scende piano
                const float dS = 6.0206f * std::log2 (hs / rms);
                const float sT = shape ((dS - thrS) / (satS - thrS));
                sEnv += (sT - sEnv) * (sT > sEnv ? cSRise : cSFall);
                lvMax = std::max (lvMax, hs);
            }
            else sEnv = 0.0f;

            // sotto la soglia di livello l'effetto sfuma (evita di alzare il rumore di fondo)
            float w = 1.0f;
            if (thresholdDb > -79.5f)
            {
                const float lvDb = 6.0206f * std::log2 (std::max (lvMax, levelFloor));
                w = std::clamp ((lvDb - (thresholdDb - 6.0f)) / 6.0f, 0.0f, 1.0f);
            }

            attackEnv  = aEnv * w;
            sustainEnv = sEnv * w;
        }

    private:
        static float shape (float t)
        {
            t = std::clamp (t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);   // transizione morbida
        }

        // sensibilita': differenza minima e differenza di saturazione, in dB
        static constexpr float thrA = 3.0f, satA = 12.0f;
        static constexpr float thrS = 1.0f, satS = 6.0f;

        double sampleRate = 44100.0;
        float fa = levelFloor, sa = levelFloor, hs = levelFloor;
        float pw = levelFloor * levelFloor;
        float aEnv = 0.0f, sEnv = 0.0f;
        float cFaAtt = 0.f, cFaRel = 0.f, cSaAtt = 0.f, cSaRel = 0.f;
        float cPw = 0.f, cHsRel = 0.f;
        float cARise = 0.f, cAFall = 0.f, cSRise = 0.f, cSFall = 0.f;
    };

    //==========================================================================
    // GLOBAL: un solo shaper su tutto il segnale
    class GlobalEngine
    {
    public:
        void prepare (double sr)
        {
            det.prepare (sr);
            for (auto& d : delay)
                d.prepare (lookaheadSamples (sr));
            reset();
        }

        void reset()
        {
            det.reset();
            for (auto& d : delay)
                d.reset();
            gainDb = 0.0f;
        }

        // attack / sustain: -1..+1
        void setParams (float attack, float sustain, float attackMs, float releaseMs, float thresholdDb)
        {
            attackAmountDb  = attack  * attackRangeDb;
            sustainAmountDb = sustain * sustainRangeDb;
            thr = thresholdDb;
            det.setTimes (attackMs, releaseMs);
        }

        void processSample (const float* in, float* out, int numCh)
        {
            float level = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
                level = std::max (level, std::abs (in[ch]));

            float aEnv, sEnv;
            det.process (level, thr, attackAmountDb != 0.0f, sustainAmountDb != 0.0f, aEnv, sEnv);

            gainDb = attackAmountDb * aEnv + sustainAmountDb * sEnv;
            const float g = dbToGain (gainDb);

            for (int ch = 0; ch < numCh; ++ch)
                out[ch] = delay[(size_t) ch].push (in[ch]) * g;
        }

        float gainDb = 0.0f;   // guadagno applicato, per il display

    private:
        Detector det;
        std::array<Delay, maxChannels> delay;
        float attackAmountDb = 0.0f, sustainAmountDb = 0.0f, thr = -60.0f;
    };

    //==========================================================================
    // BANDS: tre bande con crossover Linkwitz-Riley a 24 dB/ottava (low compensata in fase).
    //
    // Uscita = g_min * ingresso + somma (g_k - g_min) * banda_k
    //  * a comandi neutri (tutti i guadagni = 1) l'uscita e' identica all'ingresso;
    //  * se tutte le bande hanno lo stesso guadagno l'uscita e' g * ingresso, senza buchi
    //    nelle zone dei crossover;
    //  * se i guadagni sono diversi le bande restano separate con pendenza di 24 dB/ottava.
    class BandsEngine
    {
    public:
        static constexpr int numBands = 3;

        void prepare (double sr)
        {
            sampleRate = sr;
            for (auto& d : det)
                d.prepare (sr);
            for (auto& d : delayX)
                d.prepare (lookaheadSamples (sr));
            for (auto& band : delayB)
                for (auto& d : band)
                    d.prepare (lookaheadSamples (sr));
            lastF1 = lastF2 = -1.0f;
            setCrossovers (150.0f, 2500.0f);
            reset();
        }

        void reset()
        {
            for (auto& d : det) d.reset();
            for (auto& d : delayX) d.reset();
            for (auto& band : delayB) for (auto& d : band) d.reset();
            for (auto& f : lp1) f.reset();
            for (auto& f : hp1) f.reset();
            for (auto& f : lp2) f.reset();
            for (auto& f : hp2) f.reset();
            ap2.reset();
            gainDb.fill (0.0f);
        }

        void setCrossovers (float f1, float f2)
        {
            f2 = std::max (f2, f1 * 1.5f);
            if (f1 == lastF1 && f2 == lastF2)
                return;
            lastF1 = f1;
            lastF2 = f2;
            for (auto& f : lp1) f.setLowpass (sampleRate, f1);
            for (auto& f : hp1) f.setHighpass (sampleRate, f1);
            for (auto& f : lp2) f.setLowpass (sampleRate, f2);
            for (auto& f : hp2) f.setHighpass (sampleRate, f2);
            ap2.setAllpass (sampleRate, f2);
        }

        // attack / sustain: -1..+1; i tempi sono quelli della banda (gia' moltiplicati per la velocita')
        void setBand (int b, float attack, float sustain, float attackMs, float releaseMs)
        {
            attackAmountDb[(size_t) b]  = attack  * attackRangeDb;
            sustainAmountDb[(size_t) b] = sustain * sustainRangeDb;
            det[(size_t) b].setTimes (attackMs, releaseMs);
        }

        void setThreshold (float thresholdDb) { thr = thresholdDb; }

        void processSample (const float* in, float* out, int numCh)
        {
            std::array<std::array<float, maxChannels>, numBands> band {};
            std::array<float, numBands> level {};

            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = in[ch];

                float l1 = lp1[0].process (ch, x);  l1 = lp1[1].process (ch, l1);
                float h1 = hp1[0].process (ch, x);  h1 = hp1[1].process (ch, h1);
                float m  = lp2[0].process (ch, h1); m  = lp2[1].process (ch, m);
                float h  = hp2[0].process (ch, h1); h  = hp2[1].process (ch, h);

                band[0][(size_t) ch] = ap2.process (ch, l1);   // compensazione di fase della banda bassa
                band[1][(size_t) ch] = m;
                band[2][(size_t) ch] = h;

                for (size_t b = 0; b < (size_t) numBands; ++b)
                    level[b] = std::max (level[b], std::abs (band[b][(size_t) ch]));
            }

            std::array<float, numBands> g {};
            float gMin = 1.0e9f;
            for (size_t b = 0; b < (size_t) numBands; ++b)
            {
                float aEnv, sEnv;
                det[b].process (level[b], thr, attackAmountDb[b] != 0.0f, sustainAmountDb[b] != 0.0f, aEnv, sEnv);
                gainDb[b] = attackAmountDb[b] * aEnv + sustainAmountDb[b] * sEnv;
                g[b] = dbToGain (gainDb[b]);
                gMin = std::min (gMin, g[b]);
            }

            for (int ch = 0; ch < numCh; ++ch)
            {
                float y = gMin * delayX[(size_t) ch].push (in[ch]);
                for (size_t b = 0; b < (size_t) numBands; ++b)
                {
                    const float bd = delayB[b][(size_t) ch].push (band[b][(size_t) ch]);
                    y += (g[b] - gMin) * bd;
                }
                out[ch] = y;
            }
        }

        std::array<float, numBands> gainDb {};   // per il display

    private:
        double sampleRate = 44100.0;
        float lastF1 = -1.0f, lastF2 = -1.0f;
        std::array<Biquad, 2> lp1, hp1, lp2, hp2;
        Biquad ap2;
        std::array<Detector, numBands> det;
        std::array<Delay, maxChannels> delayX;
        std::array<std::array<Delay, maxChannels>, numBands> delayB;
        std::array<float, numBands> attackAmountDb {}, sustainAmountDb {};
        float thr = -60.0f;
    };

    //==========================================================================
    // DRAW: due EQ (0 = attacco, 1 = release), 5 campane ciascuno.
    // Ogni campana e' un passa-banda (Q = larghezza) con il suo rilevatore: il guadagno
    // di attacco o di sustain agisce solo su quella banda di frequenze.
    class DrawEngine
    {
    public:
        static constexpr int numEq = 2, numNodes = 5;

        void prepare (double sr)
        {
            sampleRate = sr;
            for (auto& eq : nodes)
                for (auto& n : eq)
                {
                    n.det.prepare (sr);
                    for (auto& d : n.delay)
                        d.prepare (lookaheadSamples (sr));
                    n.freq = n.q = -1.0f;
                }
            for (auto& d : delayX)
                d.prepare (lookaheadSamples (sr));
            reset();
        }

        void reset()
        {
            for (auto& eq : nodes)
                for (auto& n : eq)
                {
                    n.det.reset();
                    n.bp.reset();
                    for (auto& d : n.delay) d.reset();
                }
            for (auto& d : delayX) d.reset();
        }

        // amount: -1..+1 (il gain della campana / 100)
        void setNode (int eq, int node, float freq, float q, float amount)
        {
            auto& n = nodes[(size_t) eq][(size_t) node];
            if (freq != n.freq || q != n.q)
            {
                n.freq = freq;
                n.q = q;
                n.bp.setBandpass (sampleRate, freq, q);
            }
            n.amountDb = amount * (eq == 0 ? attackRangeDb : sustainRangeDb);
            n.active = std::abs (amount) > 0.002f;

            // detector piu' lenti sulle basse, piu' rapidi sulle alte
            const float speed = std::clamp (std::sqrt (1000.0f / std::max (freq, 20.0f)), 0.4f, 5.0f);
            n.det.setTimes (attackMs * speed, releaseMs * speed);
        }

        void setTimes (float attackMsIn, float releaseMsIn) { attackMs = attackMsIn; releaseMs = releaseMsIn; }
        void setThreshold (float thresholdDb) { thr = thresholdDb; }

        void processSample (const float* in, float* out, int numCh)
        {
            std::array<float, maxChannels> y {};
            for (int ch = 0; ch < numCh; ++ch)
                y[(size_t) ch] = delayX[(size_t) ch].push (in[ch]);

            for (size_t e = 0; e < (size_t) numEq; ++e)
            {
                for (auto& n : nodes[e])
                {
                    std::array<float, maxChannels> b {};
                    float level = 0.0f;
                    for (int ch = 0; ch < numCh; ++ch)
                    {
                        b[(size_t) ch] = n.bp.process (ch, in[ch]);
                        level = std::max (level, std::abs (b[(size_t) ch]));
                    }

                    float g = 1.0f;
                    if (n.active)
                    {
                        float aEnv, sEnv;
                        n.det.process (level, thr, e == 0, e == 1, aEnv, sEnv);
                        g = dbToGain (n.amountDb * (e == 0 ? aEnv : sEnv));
                    }
                    else n.det.reset();

                    for (int ch = 0; ch < numCh; ++ch)
                    {
                        const float bd = n.delay[(size_t) ch].push (b[(size_t) ch]);
                        y[(size_t) ch] += (g - 1.0f) * bd;
                    }
                }
            }

            for (int ch = 0; ch < numCh; ++ch)
                out[ch] = y[(size_t) ch];
        }

    private:
        struct Node
        {
            Biquad bp;
            Detector det;
            std::array<Delay, maxChannels> delay;
            float freq = -1.0f, q = -1.0f, amountDb = 0.0f;
            bool active = false;
        };

        double sampleRate = 44100.0;
        std::array<std::array<Node, numNodes>, numEq> nodes;
        std::array<Delay, maxChannels> delayX;
        float attackMs = 5.0f, releaseMs = 150.0f, thr = -60.0f;
    };
}
