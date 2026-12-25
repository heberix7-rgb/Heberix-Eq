#pragma once
#include "Parameters.h"

class HeberixEqProcessor : public juce::AudioProcessor
{
public:
    HeberixEqProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "HEBERIX EQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    juce::AudioProcessorParameter* getBypassParameter() const override;

    // Los presets se gestionan dentro del plugin, no como "programas" del host.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState& getState() { return state; }

    void selectPreset (int index);                 // hilo de mensajes
    int getPresetIndex() const { return presetIndex.load(); }

    double getCurrentSampleRate() const { return currentSampleRate.load(); }
    /** Devuelve el pico acumulado desde la última lectura y lo pone a cero. */
    float readPeak (int channel) { return peaks[size_t (channel & 1)].exchange (0.0f); }

    std::atomic<int> editorWidth { 1254 };

private:
    juce::AudioProcessorValueTreeState state;
    heberix::params::Reader reader;
    heberix::EqEngine engine;

    std::atomic<int> presetIndex { 0 };
    std::atomic<double> currentSampleRate { 48000.0 };
    std::array<std::atomic<float>, 2> peaks {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeberixEqProcessor)
};
