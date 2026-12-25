#pragma once
#include "Theme.h"
#include "../Parameters.h"

namespace heberix::ui
{
void drawFilterShape (juce::Graphics&, juce::Rectangle<float>, FilterType);

class PowerButton : public juce::Button
{
public:
    PowerButton() : juce::Button ("On") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/** Selector de forma: muestra el icono y despliega un menú. */
class TypeSelector : public juce::Button
{
public:
    explicit TypeSelector (juce::RangedAudioParameter&);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    using juce::Button::clicked;
    void clicked() override;
    FilterType getType() const { return type; }
    std::function<void()> onTypeChanged;

private:
    FilterType type = FilterType::Bell;
    juce::ParameterAttachment attachment;
};

class BandModule : public juce::Component
{
public:
    BandModule (juce::AudioProcessorValueTreeState&, int band);

    void paint (juce::Graphics&) override;
    void resized() override;

    juce::Slider& frequencySlider() { return knobs[0]; }
    juce::Slider& gainSlider() { return knobs[1]; }

private:
    void updateEnablement();

    const int band;
    PowerButton power;
    TypeSelector type;
    std::array<juce::Slider, 3> knobs;      // freq, gain, q
    std::array<juce::Label, 3> values;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>, 3> knobAttachments;
    std::unique_ptr<juce::ButtonParameterAttachment> powerAttachment;
};
} // namespace heberix::ui
