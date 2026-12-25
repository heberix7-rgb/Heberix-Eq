#pragma once
// Filtro de estado variable TPT (formulación de A. Simper). Es estable al modular
// los coeficientes y su respuesta digital se calcula de forma exacta, así que el
// audio y la curva de la interfaz comparten las mismas matemáticas. Sin JUCE.

#include <algorithm>
#include <cmath>
#include <complex>

namespace heberix
{
enum class FilterType { LowShelf = 0, Bell, HighShelf, HighPass, LowPass };
constexpr int numFilterTypes = 5;

constexpr double minFreq = 20.0, maxFreq = 20000.0;
constexpr double minGainDb = -12.0, maxGainDb = 12.0;
constexpr double minQ = 0.1, maxQ = 18.0;
constexpr double pi = 3.14159265358979323846;

inline bool hasGain (FilterType t) { return t != FilterType::HighPass && t != FilterType::LowPass; }

/** Devuelve v si es finito (limitado al rango) o el valor de reserva. */
inline double safeClamp (double v, double lo, double hi, double fallback)
{
    return std::isfinite (v) ? std::clamp (v, lo, hi) : fallback;
}

struct SvfCoeffs
{
    double g = 0.1, k = 1.0;                  // prototipo
    double a1 = 0.0, a2 = 0.0, a3 = 0.0;      // recursión
    double m0 = 1.0, m1 = 0.0, m2 = 0.0;      // mezcla de salida

    static SvfCoeffs make (FilterType type, double freq, double gainDb, double q, double sampleRate)
    {
        freq   = safeClamp (freq, minFreq, maxFreq, 1000.0);
        freq   = std::min (freq, sampleRate * 0.49);          // nunca por encima de Nyquist
        gainDb = safeClamp (gainDb, minGainDb, maxGainDb, 0.0);
        q      = safeClamp (q, minQ, maxQ, 0.707);

        const double A = std::pow (10.0, gainDb / 40.0);
        SvfCoeffs c;
        c.g = std::tan (pi * freq / sampleRate);
        c.k = 1.0 / q;

        switch (type)
        {
            case FilterType::Bell:
                c.k = 1.0 / (q * A);
                c.m1 = c.k * (A * A - 1.0);
                break;
            case FilterType::LowShelf:
                c.g /= std::sqrt (A);
                c.m1 = c.k * (A - 1.0);
                c.m2 = A * A - 1.0;
                break;
            case FilterType::HighShelf:
                c.g *= std::sqrt (A);
                c.m0 = A * A;
                c.m1 = c.k * (1.0 - A) * A;
                c.m2 = 1.0 - A * A;
                break;
            case FilterType::HighPass:
                c.m1 = -c.k;
                c.m2 = -1.0;
                break;
            case FilterType::LowPass:
                c.m0 = 0.0;
                c.m2 = 1.0;
                break;
        }

        c.a1 = 1.0 / (1.0 + c.g * (c.g + c.k));
        c.a2 = c.g * c.a1;
        c.a3 = c.g * c.a2;
        return c;
    }

    /** Magnitud lineal de la respuesta digital a la frecuencia dada. */
    double magnitude (double freq, double sampleRate) const
    {
        freq = std::min (freq, sampleRate * 0.4999);
        const std::complex<double> s (0.0, std::tan (pi * freq / sampleRate) / g);
        const auto den = s * s + k * s + 1.0;
        return std::abs (m0 + (m1 * s + m2) / den);
    }
};

struct SvfState
{
    double ic1 = 0.0, ic2 = 0.0;

    void reset() { ic1 = ic2 = 0.0; }

    double process (const SvfCoeffs& c, double v0)
    {
        const double v3 = v0 - ic2;
        const double v1 = c.a1 * ic1 + c.a2 * v3;
        const double v2 = ic2 + c.a2 * ic1 + c.a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        return c.m0 * v0 + c.m1 * v1 + c.m2 * v2;
    }
};
} // namespace heberix
