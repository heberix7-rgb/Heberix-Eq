// Pruebas del motor de audio (sin JUCE).
#include "DSP/EqEngine.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <random>
#include <vector>

using namespace heberix;

static std::atomic<long> allocations { 0 };
void* operator new (std::size_t n) { ++allocations; if (void* p = std::malloc (n)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "OK   " : "FALLO", what);
    if (! ok) ++failures;
}

static EngineSettings flat()
{
    EngineSettings s;
    for (int i = 0; i < numBands; ++i)
        s.bands[size_t (i)].freq = 50.0 * std::pow (2.0, i);
    return s;
}

static void run (EqEngine& e, std::vector<float>& l, std::vector<float>& r, const EngineSettings& s, int block)
{
    for (size_t pos = 0; pos < l.size(); pos += size_t (block))
    {
        float* data[] { l.data() + pos, r.data() + pos };
        e.process (data, 2, int (std::min (size_t (block), l.size() - pos)), s);
    }
}

static double measureDb (const EngineSettings& s, double freq, double fs)
{
    EqEngine e;
    e.prepare (fs, s);
    std::vector<float> l (size_t (fs), 0.0f);
    for (size_t i = 0; i < l.size(); ++i) l[i] = float (0.1 * std::sin (2.0 * pi * freq * double (i) / fs));
    auto r = l;
    run (e, l, r, s, 480);

    double sum = 0.0;
    for (size_t i = l.size() / 2; i < l.size(); ++i) sum += double (l[i]) * l[i];
    return 20.0 * std::log10 (std::sqrt (sum / double (l.size() / 2)) / (0.1 / std::sqrt (2.0)));
}

int main()
{
    std::mt19937 rng (1234);
    std::uniform_real_distribution<float> noise (-0.5f, 0.5f);
    std::uniform_real_distribution<double> unit (0.0, 1.0);

    auto makeNoise = [&] (size_t n) { std::vector<float> v (n); for (auto& x : v) x = noise (rng); return v; };

    // 1. Plano = identidad.
    {
        EqEngine e; const auto s = flat(); e.prepare (48000, s);
        auto l = makeNoise (48000), r = l; const auto ref = l;
        run (e, l, r, s, 512);
        float err = 0; for (size_t i = 0; i < l.size(); ++i) err = std::max (err, std::abs (l[i] - ref[i]));
        check (err < 1.0e-6f, "EQ plano no altera la señal");
    }

    // 2. La respuesta medida coincide con la curva calculada, por tipo y frecuencia de muestreo.
    {
        double worst = 0.0;
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
            for (int t = 0; t < numFilterTypes; ++t)
                for (double f : { 100.0, 1000.0, 6000.0 })
                {
                    auto s = flat();
                    s.bands[3] = { true, FilterType (t), 1000.0, 9.0, 1.3 };
                    const auto c = SvfCoeffs::make (FilterType (t), 1000.0, 9.0, 1.3, fs);
                    const double expected = 20.0 * std::log10 (c.magnitude (f, fs));
                    if (expected > -50.0) worst = std::max (worst, std::abs (measureDb (s, f, fs) - expected));
                }
        std::printf ("      error máximo: %.4f dB\n", worst);
        check (worst < 0.05, "audio y curva coinciden (5 tipos, 44.1-192 kHz)");
    }

    // 3. Ganancias de referencia.
    {
        auto s = flat();
        s.bands[2] = { true, FilterType::Bell, 1000.0, 6.0, 1.0 };
        check (std::abs (measureDb (s, 1000.0, 48000) - 6.0) < 0.05, "campana +6 dB en su centro");
        s.bands[2] = { true, FilterType::LowShelf, 500.0, -9.0, 0.707 };
        check (std::abs (measureDb (s, 30.0, 48000) + 9.0) < 0.1, "low shelf -9 dB en graves");
        s.bands[2] = { true, FilterType::HighShelf, 2000.0, 4.0, 0.707 };
        check (std::abs (measureDb (s, 18000.0, 48000) - 4.0) < 0.1, "high shelf +4 dB en agudos");
        s.bands[2] = { false, FilterType::Bell, 1000.0, 12.0, 1.0 };
        check (std::abs (measureDb (s, 1000.0, 48000)) < 0.01, "banda apagada no actúa");
    }

    // 4. Automatización agresiva, bloques variables y entradas no finitas.
    {
        EqEngine e; auto s = flat(); e.prepare (44100, s);
        bool finite = true; float peak = 0; long before = 0, after = 0;
        std::vector<float> l (2048), r (2048);

        for (int block = 0; block < 4000; ++block)
        {
            for (auto& b : s.bands)
                if (unit (rng) < 0.1)
                    b = { unit (rng) < 0.8, FilterType (int (unit (rng) * 4.999)),
                          20.0 * std::pow (1000.0, unit (rng)), unit (rng) * 24.0 - 12.0, 0.1 * std::pow (180.0, unit (rng)) };
            s.bypass = unit (rng) < 0.05;

            const int n = 1 + int (unit (rng) * 2047);
            for (int i = 0; i < n; ++i) { l[size_t (i)] = noise (rng) * 0.1f; r[size_t (i)] = l[size_t (i)]; }
            if (block == 100) { l[0] = std::numeric_limits<float>::quiet_NaN(); r[0] = std::numeric_limits<float>::infinity(); }
            if (block == 200) { s.bands[0].freq = std::nan (""); s.bands[1].q = -5.0; s.bands[2].gainDb = 1.0e9; }

            float* data[] { l.data(), r.data() };
            before = allocations.load();
            e.process (data, 2, n, s);
            after += allocations.load() - before;

            for (int i = 0; i < n; ++i)
            {
                finite = finite && std::isfinite (l[size_t (i)]) && std::isfinite (r[size_t (i)]);
                peak = std::max (peak, std::abs (l[size_t (i)]));
            }
        }
        std::printf ("      pico máximo: %.2f\n", double (peak));
        check (finite, "sin NaN/Inf con automatización aleatoria");
        check (peak < 100.0f, "salida acotada con automatización aleatoria");
        check (after == 0, "process() no asigna memoria");
    }

    // 5. Estéreo: canales idénticos producen salidas idénticas.
    {
        EqEngine e; auto s = flat(); s.bands[1].gainDb = 8.0; e.prepare (48000, s);
        auto l = makeNoise (9000), r = l;
        run (e, l, r, s, 97);
        check (l == r, "procesamiento estéreo consistente");
    }

    // 6. Sin clics: el mayor salto entre muestras no crece mucho al conmutar.
    {
        auto maxStep = [] (const std::vector<float>& v, size_t from)
        {
            float m = 0; for (size_t i = from; i < v.size(); ++i) m = std::max (m, std::abs (v[i] - v[i - 1])); return m;
        };
        auto switching = [&] (const char* what, EngineSettings a, EngineSettings b)
        {
            EqEngine e; e.prepare (48000, a);
            std::vector<float> l (24000);
            for (size_t i = 0; i < l.size(); ++i) l[i] = float (0.2 * std::sin (2.0 * pi * 220.0 * double (i) / 48000.0));
            auto r = l;
            std::vector<float> l1 (l.begin(), l.begin() + 12000), r1 = l1, l2 (l.begin() + 12000, l.end()), r2 = l2;
            run (e, l1, r1, a, 256);
            run (e, l2, r2, b, 256);
            l1.insert (l1.end(), l2.begin(), l2.end());
            const float steady = std::max (maxStep (std::vector<float> (l1.begin() + 6000, l1.begin() + 12000), 1),
                                           maxStep (l1, 20000));
            const float change = maxStep (std::vector<float> (l1.begin() + 11999, l1.begin() + 16000), 1);
            std::printf ("      %s: salto %.4f (estable %.4f)\n", what, double (change), double (steady));
            check (change < steady * 1.5f, what);
        };

        auto a = flat(); a.bands[2] = { true, FilterType::Bell, 220.0, 12.0, 2.0 };
        auto b = a; b.bypass = true;                        switching ("bypass sin clic", a, b);
        b = a; b.bands[2].enabled = false;                  switching ("apagar banda sin clic", a, b);
        b = a; b.bands[2].type = FilterType::HighPass;      switching ("cambio de tipo sin clic", a, b);
        b = a; b.bands[2].gainDb = -12.0;                   switching ("salto de ganancia sin clic", a, b);
        b = a; b.bands[2].freq = 5000.0;                    switching ("salto de frecuencia sin clic", a, b);
    }

    std::printf ("\n%d fallo(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
