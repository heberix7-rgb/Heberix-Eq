#pragma once
#include "PluginProcessor.h"
#include "UI/BandModule.h"
#include "UI/ResponseGraph.h"

namespace heberix::ui
{
/** Medidor de picos estéreo con retención y aviso por encima de 0 dBFS. */
class OutputMeter : public juce::Component
{
public:
    void push (float peakLeft, float peakRight);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    float level[2] { -100.0f, -100.0f };
    float held = -100.0f;
    int holdFrames = 0;
    bool clipped = false;
};

/** Lienzo de tamaño fijo con toda la interfaz; el editor lo escala. */
class MainView : public juce::Component
{
public:
    explicit MainView (HeberixEqProcessor&);
    void paint (juce::Graphics&) override;
    void refresh();

    ResponseGraph graph;
    std::array<std::unique_ptr<BandModule>, numBands> modules;

private:
    void stepPreset (int delta);

    HeberixEqProcessor& processor;
    juce::ComboBox presetBox;
    juce::TextButton previous { "<" }, next { ">" }, bypass { "BYPASS" };
    juce::Slider trim;
    OutputMeter meter;
    std::unique_ptr<juce::ButtonParameterAttachment> bypassAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> trimAttachment;
};
} // namespace heberix::ui

class HeberixEqEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HeberixEqEditor (HeberixEqProcessor&);
    ~HeberixEqEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    heberix::ui::MainView& getView() { return view; }

private:
    void timerCallback() override { view.refresh(); }

    HeberixEqProcessor& processor;
    heberix::ui::Theme theme;
    heberix::ui::MainView view;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeberixEqEditor)
};
