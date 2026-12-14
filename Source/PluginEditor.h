#pragma once
#include "PluginProcessor.h"

// The screen: one page of a dream diary. No knobs - you change the words.
class MadoromiEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MadoromiEditor(MadoromiProcessor&);
    ~MadoromiEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyStateChanged(bool) override;

private:
    struct Blot { int note; float velocity; bool recalled; double born; int seed; };

    void timerCallback() override;
    juce::Point<float> toPage(juce::Point<float> p) const;
    int wordAt(juce::Point<float>) const;
    int keyAt(juce::Point<float>) const;
    void layoutSentence();
    void setValue(int index, float v);
    float value(int index) const;
    void playMouseKey(int note);
    void drawBlot(juce::Graphics&, const Blot&, double now) const;

    MadoromiProcessor& proc;
    juce::Image paper;
    juce::Array<Blot> blots;
    struct Piece { juce::String text; int param; juce::Rectangle<float> area; };
    juce::Array<Piece> pieces;
    float scale = 1.0f, dragStart = 0.0f;
    int dragging = -1, hover = -1, mouseKey = -1;
    std::array<int, 16> typing {};     // computer keyboard notes being held
};
