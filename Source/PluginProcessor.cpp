#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace
{
    const juce::Identifier presetProperty { "preset" }, widthProperty { "editorWidth" };
}

HeberixEqProcessor::HeberixEqProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "HEBERIX_EQ", heberix::params::createLayout()),
      reader (state)
{
}

void HeberixEqProcessor::prepareToPlay (double sampleRate, int)
{
    // El motor procesa en tramos fijos, así que no depende del tamaño de bloque.
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    engine.prepare (sampleRate, reader.read());

    for (auto& p : peaks) p = 0.0f;
}

void HeberixEqProcessor::releaseResources() { engine.reset(); }
void HeberixEqProcessor::reset() { engine.reset(); }

bool HeberixEqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo())
           && out == layouts.getMainInputChannelSet();
}

void HeberixEqProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    const int channels = juce::jmin (buffer.getNumChannels(), 2);
    const int samples = buffer.getNumSamples();
    if (channels == 0 || samples == 0) return;

    engine.process (buffer.getArrayOfWritePointers(), channels, samples, reader.read());

    for (int ch = 0; ch < 2; ++ch)
    {
        const float peak = buffer.getMagnitude (juce::jmin (ch, channels - 1), 0, samples);
        auto& slot = peaks[size_t (ch)];
        float previous = slot.load();

        while (peak > previous && ! slot.compare_exchange_weak (previous, peak)) {}
    }
}

juce::AudioProcessorParameter* HeberixEqProcessor::getBypassParameter() const
{
    return state.getParameter (heberix::params::bypass);
}

void HeberixEqProcessor::selectPreset (int index)
{
    index = juce::jlimit (0, heberix::presets::count() - 1, index);
    presetIndex = index;
    heberix::presets::apply (state, index);
}

void HeberixEqProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    auto tree = state.copyState();
    tree.setProperty (presetProperty, presetIndex.load(), nullptr);
    tree.setProperty (widthProperty, editorWidth.load(), nullptr);

    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destination);
}

void HeberixEqProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType().toString()))
        return;   // estado ajeno o dañado: se conserva el actual

    presetIndex = juce::jlimit (0, heberix::presets::count() - 1, xml->getIntAttribute (presetProperty.toString(), 0));
    editorWidth = juce::jlimit (836, 2508, xml->getIntAttribute (widthProperty.toString(), 1254));

    // Cada parámetro se aplica por separado: lo ausente o no numérico vuelve a su valor por defecto.
    for (auto* base : getParameters())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (base);
        if (p == nullptr) continue;

        float normalised = p->getDefaultValue();

        if (auto* child = xml->getChildByAttribute ("id", p->getParameterID()))
        {
            const double value = child->getDoubleAttribute ("value", std::numeric_limits<double>::quiet_NaN());
            if (std::isfinite (value))
                normalised = p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (float (value)));
        }

        p->setValueNotifyingHost (normalised);
    }
}

juce::AudioProcessorEditor* HeberixEqProcessor::createEditor() { return new HeberixEqEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HeberixEqProcessor(); }
