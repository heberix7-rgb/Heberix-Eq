// Pruebas del procesador y del editor. Necesitan un servidor gráfico (en Linux sin pantalla: xvfb-run).
// Uso: PluginTests [captura.png]
#include "PluginEditor.h"
#include "Presets.h"
#include <cstdio>

using namespace heberix;

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "OK   " : "FALLO", what);
    if (! ok) ++failures;
}

static float real (HeberixEqProcessor& p, const juce::String& id)
{
    auto* param = p.getState().getParameter (id);
    return param->convertFrom0to1 (param->getValue());
}

static void set (HeberixEqProcessor& p, const juce::String& id, float value)
{
    auto* param = p.getState().getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}


static juce::MouseEvent mouse (juce::Component& c, juce::Point<float> pos, juce::Point<float> down, bool dragged)
{
    const auto now = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys::leftButtonModifier,
             1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, down, now, 1, dragged };
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    HeberixEqProcessor proc;

    check (proc.getParameters().size() == 42, "42 parámetros expuestos");

    bool roundTrip = true, automatable = true;
    for (auto* base : proc.getParameters())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (base);
        automatable = automatable && p->isAutomatable();
        for (float n : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            const float v = p->convertFrom0to1 (n);
            roundTrip = roundTrip && std::isfinite (v)
                        && std::abs (p->convertFrom0to1 (p->convertTo0to1 (v)) - v) < 1.0e-3f * juce::jmax (1.0f, std::abs (v));
        }
    }
    check (automatable, "todos automatizables");
    check (roundTrip, "normalización ida y vuelta");

    auto* freq = proc.getState().getParameter ("b4_freq");
    check (std::abs (freq->convertFrom0to1 (0.5f) - 632.46f) < 1.0f, "frecuencia en escala logarítmica");
    check (std::abs (freq->convertFrom0to1 (freq->getValueForText ("2.5 kHz")) - 2500.0f) < 1.0f, "texto \"2.5 kHz\" interpretado");
    check (presets::matches (proc.getState(), 0), "los valores por defecto son el preset Plano");

    bool presetsOk = true;
    for (int i = 0; i < presets::count(); ++i)
    {
        proc.selectPreset (i);
        presetsOk = presetsOk && presets::matches (proc.getState(), i);
    }
    check (presetsOk, "todos los presets se aplican completos");

    // Guardar y restaurar.
    proc.selectPreset (1);
    set (proc, "b3_gain", 7.5f);
    set (proc, "b8_type", float (int (FilterType::LowPass)));
    set (proc, "b2_on", 0.0f);
    set (proc, "bypass", 1.0f);
    juce::MemoryBlock saved;
    proc.getStateInformation (saved);
    {
        HeberixEqProcessor other;
        other.setStateInformation (saved.getData(), int (saved.getSize()));
        bool same = other.getPresetIndex() == 1;
        for (int i = 0; i < proc.getParameters().size(); ++i)
            same = same && std::abs (proc.getParameters()[i]->getValue() - other.getParameters()[i]->getValue()) < 1.0e-4f;
        check (same, "estado guardado y restaurado");

        const char junk[] = "datos corruptos";
        other.setStateInformation (junk, int (sizeof (junk)));
        check (std::abs (real (other, "b3_gain") - 7.5f) < 0.01f, "un estado dañado se ignora");
    }

    // Procesamiento a través del AudioProcessor, mono y estéreo, con cambios de frecuencia de muestreo.
    set (proc, "bypass", 0.0f);
    bool processed = true;
    for (double fs : { 44100.0, 96000.0, 48000.0 })
    {
        proc.prepareToPlay (fs, 256);
        for (int samples : { 1, 17, 256, 4096, 0 })
        {
            juce::AudioBuffer<float> buffer (2, samples);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < samples; ++i) buffer.setSample (ch, i, 0.25f * std::sin (0.05f * float (i)));
            juce::MidiBuffer midi;
            proc.processBlock (buffer, midi);
            for (int i = 0; i < samples; ++i) processed = processed && std::isfinite (buffer.getSample (1, i));
        }
        proc.releaseResources();
    }
    check (processed, "processBlock estable a 44.1/96/48 kHz y bloques de 0 a 4096");

    // Sincronización interfaz <-> parámetros.
    proc.selectPreset (1);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    auto& view = dynamic_cast<HeberixEqEditor&> (*editor).getView();
    view.refresh();

    set (proc, "b4_freq", 2500.0f);
    set (proc, "b4_gain", -6.0f);
    view.refresh();
    check (std::abs (view.modules[3]->frequencySlider().getValue() - 2500.0) < 1.0
           && std::abs (view.modules[3]->gainSlider().getValue() + 6.0) < 0.01, "automatización -> controles");

    const auto from = view.graph.nodePosition (3);
    const auto to = from + juce::Point<float> (150.0f, -60.0f);
    view.graph.mouseDown (mouse (view.graph, from, from, false));
    view.graph.mouseDrag (mouse (view.graph, to, from, true));
    view.graph.mouseUp (mouse (view.graph, to, from, true));
    view.refresh();
    check (real (proc, "b4_freq") > 2600.0f && real (proc, "b4_gain") > -5.0f, "arrastrar nodo -> parámetros");
    check (std::abs (view.modules[3]->frequencySlider().getValue() - real (proc, "b4_freq")) < 1.0
           && std::abs (view.modules[3]->gainSlider().getValue() - real (proc, "b4_gain")) < 0.01, "arrastrar nodo -> mandos");
    check (view.graph.nodePosition (3).getDistanceFrom (to) < 2.0f, "el nodo queda bajo el cursor");

    view.modules[3]->frequencySlider().setValue (800.0, juce::sendNotificationSync);
    check (std::abs (real (proc, "b4_freq") - 800.0f) < 1.0f
           && view.graph.nodePosition (3).x < from.x, "mando -> parámetro y nodo");

    if (argc > 1)
    {
        proc.selectPreset (1);
        proc.prepareToPlay (48000.0, 2048);
        juce::AudioBuffer<float> buffer (2, 2048);
        for (int i = 0; i < 2048; ++i)
        {
            buffer.setSample (0, i, 0.5f * std::sin (0.13f * float (i)));
            buffer.setSample (1, i, 0.35f * std::sin (0.13f * float (i)));
        }
        juce::MidiBuffer midi;
        proc.processBlock (buffer, midi);
        view.refresh();
        view.refresh();

        // Sin señal nueva el medidor cae solo una fracción: captura inmediata.
        editor->setSize (1672, 896);
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    }

    editor.reset();
    std::printf ("\n%d fallo(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
