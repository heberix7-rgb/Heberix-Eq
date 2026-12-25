#pragma once
// Cadena de 8 bandas en serie + bypass + ajuste de salida.
// Apta para el hilo de audio: sin asignaciones, bloqueos ni acceso a la interfaz.

#include "Svf.h"
#include <array>

namespace heberix
{
constexpr int numBands = 8;
constexpr int maxChannels = 2;

struct BandSettings
{
    bool enabled = true;
    FilterType type = FilterType::Bell;
    double freq = 1000.0, gainDb = 0.0, q = 1.0;
};

struct EngineSettings
{
    std::array<BandSettings, numBands> bands;
    double outputGainDb = 0.0;
    bool bypass = false;
};

/** Rampa lineal hacia un objetivo. */
class Ramp
{
public:
    void prepare (double sampleRate, double seconds) { length = std::max (1, int (sampleRate * seconds)); }
    void snap (double v) { current = target = v; remaining = 0; }

    void setTarget (double v)
    {
        if (std::abs (v - target) < 1.0e-12) return;
        target = v;
        remaining = length;
        step = (target - current) / double (length);
    }

    double advance (int samples)
    {
        if (remaining > 0)
        {
            const int n = std::min (samples, remaining);
            current += step * n;
            remaining -= n;
            if (remaining == 0) current = target;
        }
        return current;
    }

    double next() { return advance (1); }
    double value() const { return current; }
    double goal() const { return target; }
    bool moving() const { return remaining > 0; }

private:
    double current = 0.0, target = 0.0, step = 0.0;
    int remaining = 0, length = 1;
};

class EqEngine
{
public:
    static constexpr int controlInterval = 16;   // muestras entre recálculos de coeficientes

    void prepare (double newSampleRate, const EngineSettings& s)
    {
        sampleRate = (std::isfinite (newSampleRate) && newSampleRate > 0.0) ? newSampleRate : 44100.0;

        for (auto& b : bands)
        {
            b.logFreq.prepare (sampleRate, 0.03);
            b.gain.prepare (sampleRate, 0.03);
            b.logQ.prepare (sampleRate, 0.03);
            b.mix.prepare (sampleRate, 0.01);
        }

        outputGain.prepare (sampleRate, 0.02);
        wet.prepare (sampleRate, 0.02);
        snapTo (s);
    }

    /** Aplica los ajustes sin rampas y limpia la memoria de los filtros. */
    void snapTo (const EngineSettings& s)
    {
        for (int i = 0; i < numBands; ++i)
        {
            auto& b = bands[size_t (i)];
            const auto& in = s.bands[size_t (i)];
            b.type = b.wantedType = in.type;
            b.logFreq.snap (std::log (safeClamp (in.freq, minFreq, maxFreq, 1000.0)));
            b.gain.snap (safeClamp (in.gainDb, minGainDb, maxGainDb, 0.0));
            b.logQ.snap (std::log (safeClamp (in.q, minQ, maxQ, 0.707)));
            b.mix.snap (in.enabled ? 1.0 : 0.0);
            b.update (sampleRate);
        }

        outputGain.snap (dbToGain (s.outputGainDb));
        wet.snap (s.bypass ? 0.0 : 1.0);
        reset();
    }

    void reset()
    {
        for (auto& b : bands)
            for (auto& st : b.state)
                st.reset();
    }

    void process (float* const* data, int numChannels, int numSamples, const EngineSettings& s)
    {
        numChannels = std::min (numChannels, maxChannels);
        if (numChannels <= 0 || numSamples <= 0) return;

        setTargets (s);

        for (int start = 0; start < numSamples; start += controlInterval)
            processChunk (data, numChannels, start, std::min (controlInterval, numSamples - start));
    }

private:
    struct Band
    {
        Ramp logFreq, gain, logQ, mix;
        FilterType type = FilterType::Bell, wantedType = FilterType::Bell;
        bool wantedEnabled = true;
        SvfCoeffs coeffs;
        std::array<SvfState, maxChannels> state;

        void update (double fs)
        {
            coeffs = SvfCoeffs::make (type, std::exp (logFreq.value()), gain.value(), std::exp (logQ.value()), fs);
        }
    };

    static double dbToGain (double db) { return std::pow (10.0, safeClamp (db, -24.0, 12.0, 0.0) / 20.0); }

    void setTargets (const EngineSettings& s)
    {
        for (int i = 0; i < numBands; ++i)
        {
            auto& b = bands[size_t (i)];
            const auto& in = s.bands[size_t (i)];
            b.logFreq.setTarget (std::log (safeClamp (in.freq, minFreq, maxFreq, 1000.0)));
            b.gain.setTarget (safeClamp (in.gainDb, minGainDb, maxGainDb, 0.0));
            b.logQ.setTarget (std::log (safeClamp (in.q, minQ, maxQ, 0.707)));
            b.wantedType = in.type;
            b.wantedEnabled = in.enabled;
        }

        outputGain.setTarget (dbToGain (s.outputGainDb));
        wet.setTarget (s.bypass ? 0.0 : 1.0);
    }

    void processChunk (float* const* data, int numChannels, int start, int n)
    {
        double dry[maxChannels][controlInterval];
        double sig[maxChannels][controlInterval];

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < n; ++i)
            {
                const double x = data[ch][start + i];
                dry[ch][i] = sig[ch][i] = std::isfinite (x) ? x : 0.0;
            }

        for (auto& b : bands)
            processBand (b, sig, numChannels, n);

        for (int i = 0; i < n; ++i)
        {
            const double g = outputGain.next();
            const double w = wet.next();

            for (int ch = 0; ch < numChannels; ++ch)
            {
                // Con bypass completo la salida es exactamente la entrada.
                const double y = w <= 0.0 ? dry[ch][i] : dry[ch][i] + w * (sig[ch][i] * g - dry[ch][i]);
                data[ch][start + i] = float (y);
            }
        }
    }

    void processBand (Band& b, double (&sig)[maxChannels][controlInterval], int numChannels, int n)
    {
        // Un cambio de tipo se hace en silencio: fundido a seco, cambio y fundido de vuelta.
        if (b.type != b.wantedType && b.mix.value() <= 0.0)
        {
            b.type = b.wantedType;
            for (auto& st : b.state) st.reset();
            b.update (sampleRate);
        }

        b.mix.setTarget (b.wantedEnabled && b.type == b.wantedType ? 1.0 : 0.0);

        const bool smoothing = b.logFreq.moving() || b.gain.moving() || b.logQ.moving();
        b.logFreq.advance (n);
        b.gain.advance (n);
        b.logQ.advance (n);
        if (smoothing) b.update (sampleRate);

        if (b.mix.value() <= 0.0 && ! b.mix.moving())
        {
            for (auto& st : b.state) st.reset();
            return;
        }

        for (int i = 0; i < n; ++i)
        {
            const double m = b.mix.next();

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const double x = sig[ch][i];
                auto& st = b.state[size_t (ch)];
                double y = st.process (b.coeffs, x);

                if (! std::isfinite (y)) { st.reset(); y = x; }

                sig[ch][i] = x + m * (y - x);
            }
        }
    }

    double sampleRate = 44100.0;
    std::array<Band, numBands> bands;
    Ramp outputGain, wet;
};
} // namespace heberix
