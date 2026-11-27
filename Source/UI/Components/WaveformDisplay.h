#pragma once

#include "Core/Clip.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace vv::ui
{
    // The screen of each section, set into the faceplate like a meter window:
    //   top lane     CAPTURE  - what was recorded (StutterVox: the words, clickable)
    //   bottom lane  RESULT   - the rendered swell / stutter, with the preview playhead
    // While recording it shows the elapsed time and the input level instead.
    class WaveformDisplay : public juce::Component
    {
    public:
        WaveformDisplay (juce::String resultCaption, bool wordsClickable);

        std::function<void (int)> onWordClicked;

        // Message thread, called by the editor when the processor's data changed.
        void setCapture (std::shared_ptr<const Clip> clip, std::shared_ptr<const std::vector<WordSegment>> words, int selectedWord);
        void setResult (std::shared_ptr<const Clip> clip);

        // Called at 30 Hz.
        void setLiveState (bool recording, double seconds, double maxSeconds, float inputLevel,
                           bool rendering, float previewProgress);

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;

    private:
        struct Peaks
        {
            std::vector<float> top, bottom; // per column, -1..1
        };

        static Peaks computePeaks (const Clip* clip, int columns);
        void rebuild();
        juce::Rectangle<float> captureLane() const;
        juce::Rectangle<float> resultLane() const;
        int wordAt (juce::Point<float> position) const;
        void drawPeaks (juce::Graphics&, const Peaks&, juce::Rectangle<float> lane, juce::Colour) const;

        juce::String resultLabel;
        bool clickable;

        std::shared_ptr<const Clip> capture, result;
        std::shared_ptr<const std::vector<WordSegment>> words;
        int selected = 0;
        int hovered = -1;
        Peaks capturePeaks, resultPeaks;

        bool isRecording = false, isRendering = false;
        double recordedSeconds = 0.0, maxRecordSeconds = 20.0;
        float level = 0.0f, progress = -1.0f;
    };
}
