// Runs the whole plug-in without a sound card: MIDI in, sound out, saving, and a picture of the screen.
#include <cstdio>
#include "../Source/PluginEditor.h"

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    int fails = 0;
    auto check = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (! ok) ++fails; };

    MadoromiProcessor proc;
    proc.setPlayConfigDetails(0, 2, 48000, 512);
    proc.prepareToPlay(48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    juce::AudioBuffer<float> buffer(2, 512);

    const int notes[] = { 55, 64, 71, 76, 81, 67 };
    float peak = 0; int next = 0;
    const int total = (int) (13.0 * 48000 / 512);
    for (int i = 0; i < total; ++i)
    {
        juce::MidiBuffer midi;
        if (next < 6 && i == next * 85)      midi.addEvent(juce::MidiMessage::noteOn(1, notes[next], 0.8f), 100);
        if (next < 6 && i == next * 85 + 40) { midi.addEvent(juce::MidiMessage::noteOff(1, notes[next]), 10); ++next; }
        proc.processBlock(buffer, midi);
        peak = std::max(peak, buffer.getMagnitude(0, 512));
        juce::Thread::sleep(10);
        juce::Timer::callPendingTimersSynchronously();
    }
    check(peak > 0.05f && peak <= 1.0f, "MIDI notes make sound");

    if (argc > 1)
    {
        juce::Timer::callPendingTimersSynchronously();
        const auto shot = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
        juce::File file(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
        file.deleteFile();
        juce::FileOutputStream out(file);
        check(juce::PNGImageFormat().writeImageToStream(shot, out), "screen picture written");
    }

    auto* depth = proc.apvts.getParameter("depth");
    depth->setValueNotifyingHost(0.2f);
    juce::MemoryBlock state; proc.getStateInformation(state);
    depth->setValueNotifyingHost(0.9f);
    proc.setStateInformation(state.getData(), (int) state.getSize());
    check(std::abs(depth->getValue() - 0.2f) < 0.001f, "settings are saved and restored");

    ed.reset();
    std::printf("%d failure(s)\n", fails);
    return fails;
}
