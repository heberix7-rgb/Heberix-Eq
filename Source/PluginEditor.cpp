#include "PluginEditor.h"
#include "Presets.h"

namespace heberix::ui
{
namespace
{
    constexpr float floorDb = -60.0f;
    constexpr int meterWidth = 176;
}

void OutputMeter::push (float left, float right)
{
    const float incoming[2] { juce::Decibels::gainToDecibels (left, -100.0f),
                              juce::Decibels::gainToDecibels (right, -100.0f) };

    for (int ch = 0; ch < 2; ++ch)
        level[ch] = juce::jmax (incoming[ch], level[ch] - 1.2f);   // caída ~36 dB/s a 30 Hz

    const float peak = juce::jmax (incoming[0], incoming[1]);
    clipped = clipped || peak > 0.0f;

    if (peak >= held || --holdFrames <= 0)
    {
        held = peak >= held ? peak : juce::jmax (level[0], level[1]);
        holdFrames = 30;
    }
    repaint();
}

void OutputMeter::paint (juce::Graphics& g)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (0.0f, 0.0f, float (meterWidth), float (getHeight()), 6.0f);

    constexpr int segments = 27;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < segments; ++i)
        {
            const float threshold = floorDb + (0.0f - floorDb) * float (i) / float (segments);
            auto on = i >= segments - 2 ? colours::warning : colours::accent;
            g.setColour (level[ch] > threshold ? on : colours::raised);
            g.fillRect (6 + i * 6, 6 + ch * 13, 5, 11);
        }

    g.setFont (font (19.0f));
    g.setColour (clipped ? colours::warning : colours::text);
    g.drawText (held <= floorDb ? juce::String ("-inf dB") : juce::String (held, 1) + " dB",
                juce::Rectangle<int> (meterWidth + 8, 0, getWidth() - meterWidth - 8, getHeight()),
                juce::Justification::centredLeft);
}

void OutputMeter::mouseDown (const juce::MouseEvent&)
{
    clipped = false;   // clic para borrar el aviso de saturación
    held = -100.0f;
    repaint();
}

MainView::MainView (HeberixEqProcessor& p) : graph (p.getState()), processor (p)
{
    auto& state = p.getState();

    for (int i = 0; i < presets::count(); ++i)
        presetBox.addItem (presets::name (i), i + 1);

    presetBox.setTitle ("Preset");
    presetBox.onChange = [this]
    {
        if (const int id = presetBox.getSelectedId(); id > 0)
            processor.selectPreset (id - 1);
    };
    previous.onClick = [this] { stepPreset (-1); };
    next.onClick = [this] { stepPreset (1); };

    bypass.setClickingTogglesState (true);
    bypassAttachment = std::make_unique<juce::ButtonParameterAttachment> (*state.getParameter (params::bypass), bypass);

    trim.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    trim.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    trim.setTitle ("Output trim");
    trim.setPopupDisplayEnabled (true, true, this);
    trimAttachment = std::make_unique<juce::SliderParameterAttachment> (*state.getParameter (params::output), trim);
    trim.setDoubleClickReturnValue (true, 0.0);

    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &previous, &next, &bypass, &trim, &meter, &graph })
        addAndMakeVisible (c);

    presetBox.setBounds (611, 16, 300, 46);
    previous.setBounds (929, 16, 45, 46);
    next.setBounds (981, 16, 45, 46);
    bypass.setBounds (1096, 16, 117, 46);
    trim.setBounds (1252, 12, 40, 40);
    meter.setBounds (1394, 22, 270, 36);
    graph.setBounds (4, 78, baseWidth - 8, 466);

    for (int i = 0; i < numBands; ++i)
    {
        modules[size_t (i)] = std::make_unique<BandModule> (state, i);
        modules[size_t (i)]->setBounds (10 + i * 207, 566, 204, 318);
        addAndMakeVisible (*modules[size_t (i)]);
    }

    setSize (baseWidth, baseHeight);
    refresh();
}

void MainView::stepPreset (int delta)
{
    const int n = presets::count();
    processor.selectPreset ((processor.getPresetIndex() + delta + n) % n);
    refresh();
}

void MainView::refresh()
{
    graph.refresh (processor.getCurrentSampleRate());
    meter.push (processor.readPeak (0), processor.readPeak (1));

    // El selector refleja el estado real: "*" indica que el preset se ha modificado.
    if (! presetBox.isPopupActive())
    {
        const int index = processor.getPresetIndex();
        const auto wanted = presets::name (index)
                          + (presets::matches (processor.getState(), index) ? "" : " *");

        if (presetBox.getText() != wanted)
        {
            if (wanted.endsWithChar ('*')) presetBox.setText (wanted, juce::dontSendNotification);
            else                           presetBox.setSelectedId (index + 1, juce::dontSendNotification);
        }
    }
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    g.setColour (colours::accent);
    g.setFont (font (40.0f, true));
    g.drawText ("HEBERIX", juce::Rectangle<int> (40, 12, 178, 52), juce::Justification::centredLeft);
    g.setColour (colours::dimText);
    g.setFont (font (32.0f));
    g.drawText ("/  EQ", juce::Rectangle<int> (228, 14, 130, 50), juce::Justification::centredLeft);

    g.setColour (colours::outline);
    for (int x : { 478, 1068, 1236, 1308 })
        g.fillRect (x, 16, 2, 46);

    g.setColour (colours::dimText);
    g.setFont (font (18.0f));
    g.drawText ("PRESET", juce::Rectangle<int> (500, 27, 100, 24), juce::Justification::centred);
    g.drawText ("TRIM", juce::Rectangle<int> (1242, 53, 60, 18), juce::Justification::centred);
    g.drawText ("OUTPUT", juce::Rectangle<int> (1314, 27, 76, 24), juce::Justification::centred);
}
} // namespace heberix::ui

HeberixEqEditor::HeberixEqEditor (HeberixEqProcessor& p)
    : AudioProcessorEditor (p), processor (p), view (p)
{
    using namespace heberix::ui;
    setLookAndFeel (&theme);
    addAndMakeVisible (view);

    const int width = processor.editorWidth.load();
    setResizable (true, true);
    setResizeLimits (836, 448, 2508, 1344);
    getConstrainer()->setFixedAspectRatio (double (baseWidth) / baseHeight);
    setSize (width, juce::roundToInt (width * double (baseHeight) / baseWidth));
    startTimerHz (30);
}

HeberixEqEditor::~HeberixEqEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void HeberixEqEditor::paint (juce::Graphics& g) { g.fillAll (heberix::ui::colours::background); }

void HeberixEqEditor::resized()
{
    using namespace heberix::ui;
    const float scale = juce::jmin (getWidth() / float (baseWidth), getHeight() / float (baseHeight));
    view.setTransform (juce::AffineTransform::scale (scale));
    processor.editorWidth = getWidth();
}
