#include "PluginProcessor.h"
#include "PluginEditor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& p : madoromi::paramInfo)
        l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { p.id, 1 }, p.name,
                                                          juce::NormalisableRange<float>(0.0f, 1.0f), p.def));
    return l;
}

MadoromiProcessor::MadoromiProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "MADOROMI", layout())
{
    for (int i = 0; i < madoromi::numParams; ++i)
        values[(size_t) i] = apvts.getRawParameterValue(madoromi::paramInfo[i].id);
}

void MadoromiProcessor::prepareToPlay(double sampleRate, int) { engine.prepare(sampleRate); }

void MadoromiProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (int i = 0; i < madoromi::numParams; ++i) engine.params[(size_t) i] = values[(size_t) i]->load();

    // when the DAW stops, the instrument wakes up and forgets (so it does not keep playing by itself)
    bool playing = false;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition()) playing = pos->getIsPlaying();
    if (wasPlaying && ! playing) { engine.releaseAll(); engine.forget(); }
    wasPlaying = playing;

    keys.processNextMidiBuffer(midi, 0, buffer.getNumSamples(), true);
    buffer.clear();
    auto* l = buffer.getWritePointer(0);
    auto* r = buffer.getWritePointer(1);

    int done = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit(done, buffer.getNumSamples(), meta.samplePosition);
        engine.process(l + done, r + done, at - done);
        done = at;
        const auto m = meta.getMessage();
        if (m.isNoteOn())                        engine.noteOn(m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff())                  engine.noteOff(m.getNoteNumber());
        else if (m.isSustainPedalOn())           engine.sustain(true);
        else if (m.isSustainPedalOff())          engine.sustain(false);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { engine.releaseAll(); engine.forget(); }
    }
    engine.process(l + done, r + done, buffer.getNumSamples() - done);
    midi.clear();
}

void MadoromiProcessor::getStateInformation(juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, data);
}

void MadoromiProcessor::setStateInformation(const void* data, int size)
{
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType())) apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* MadoromiProcessor::createEditor() { return new MadoromiEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MadoromiProcessor(); }
